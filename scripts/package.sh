#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
set -euo pipefail

# scripts/package.sh                   build, sign, notarise and write dist/MasteringWizard-macOS.zip
# scripts/package.sh --skip-notarize   sign only, for local testing
# scripts/package.sh --publish         run scripts/check.sh (every test), package, then tag v<version>, push the tag and create the GitHub
#                                      release with the zip (needs gh, signed in, a clean and pushed main,
#                                      and a version not yet tagged). Notes come from RELEASE_NOTES.md at the
#                                      top of the repository if it exists, or a short default.
# The zip's name carries no version, so
# https://github.com/symb1ant/mastering-wizard-clap/releases/latest/download/MasteringWizard-macOS.zip
# always fetches the newest release.

root="$(cd "$(dirname "$0")/.." && pwd)"
profile="${NOTARY_PROFILE:-mastering-wizard}"
repo="symb1ant/mastering-wizard-clap"
notarise=1
publish=0
for arg in "$@"; do
    case "$arg" in
        --skip-notarize) notarise=0 ;;
        --publish) publish=1 ;;
        *) echo "unknown option: $arg" >&2; exit 2 ;;
    esac
done
if [[ $publish -eq 1 && $notarise -eq 0 ]]; then
    echo "--publish needs a notarised build; drop --skip-notarize." >&2
    exit 2
fi

cd "$root"
version="$(sed -nE 's/^project\(MasteringWizard VERSION ([0-9.]+).*/\1/p' CMakeLists.txt)"
artefacts="$root/build/release/MasteringWizard_artefacts/Release"
stage="$root/dist/stage"
bundles="$stage/bundles"
apps="$stage/apps"
package_name="Mastering Wizard $version"
package="$stage/$package_name"
asset="MasteringWizard-macOS.zip"   # version-independent release asset name
output="$root/dist/$asset"
tag="v$version"

step() { printf '\n==> %s\n' "$*"; }

sign() {
    codesign --force --timestamp --options runtime --sign "$identity" "$@"
}

notarise_zip() {
    local zip="$1"
    local result="$stage/notary-$(basename "$zip" .zip).json"
    xcrun notarytool submit "$zip" --keychain-profile "$profile" --wait --output-format json > "$result"
    local status id
    status="$(plutil -extract status raw -o - "$result")"
    id="$(plutil -extract id raw -o - "$result")"
    echo "notarisation $id: $status"
    if [[ "$status" != "Accepted" ]]; then
        xcrun notarytool log "$id" --keychain-profile "$profile" || true
        exit 1
    fi
}

build_applet() {
    local name="$1" script="$2" bundle_id="$3"
    local app="$apps/$name.app"
    sed "s/@VERSION@/$version/g" "$script" > "$stage/$name.applescript"
    osacompile -o "$app" "$stage/$name.applescript"
    /usr/libexec/PlistBuddy -c "Add :CFBundleIdentifier string $bundle_id" "$app/Contents/Info.plist" 2>/dev/null \
        || /usr/libexec/PlistBuddy -c "Set :CFBundleIdentifier $bundle_id" "$app/Contents/Info.plist"
    /usr/libexec/PlistBuddy -c "Add :CFBundleShortVersionString string $version" "$app/Contents/Info.plist" 2>/dev/null \
        || /usr/libexec/PlistBuddy -c "Set :CFBundleShortVersionString $version" "$app/Contents/Info.plist"
    /usr/libexec/PlistBuddy -c "Add :CFBundleVersion string $version" "$app/Contents/Info.plist" 2>/dev/null \
        || /usr/libexec/PlistBuddy -c "Set :CFBundleVersion $version" "$app/Contents/Info.plist"
}

cached_path() {
    local value
    value="$(sed -n "s/^$1:[A-Z]*=//p" "$root/build/release/CMakeCache.txt" | head -n1)"
    if [[ -z "$value" || ! -d "$value" ]]; then
        echo "could not find $1 in build/release/CMakeCache.txt" >&2
        return 1
    fi
    echo "$value"
}

copy_licences() {
    local dest="$1" juce extensions modules
    juce="$(cached_path CPM_PACKAGE_JUCE_SOURCE_DIR)"
    extensions="$(cached_path CPM_PACKAGE_clap-juce-extensions_SOURCE_DIR)"
    modules="$juce/modules"
    mkdir -p "$dest"
    cp -X "$root/resources/fonts/OFL-Inter.txt" "$dest/OFL-Inter.txt"
    cp -X "$root/resources/fonts/OFL-JetBrainsMono.txt" "$dest/OFL-JetBrainsMono.txt"
    cp -X "$root/resources/fonts/OFL-SpaceGrotesk.txt" "$dest/OFL-SpaceGrotesk.txt"
    cp -X "$juce/LICENSE.md" "$dest/JUCE-LICENSE.md"
    cp -X "$modules/juce_core/zip/zlib/LICENSE" "$dest/zlib-LICENSE.txt"
    cp -X "$modules/juce_graphics/image_formats/pnglib/LICENSE" "$dest/libpng-LICENSE.txt"
    cp -X "$modules/juce_graphics/image_formats/jpglib/README" "$dest/jpeglib-README.txt"
    cp -X "$modules/juce_graphics/fonts/harfbuzz/COPYING" "$dest/HarfBuzz-COPYING.txt"
    cp -X "$modules/juce_graphics/unicode/sheenbidi/LICENSE" "$dest/SheenBidi-LICENSE.txt"
    cp -X "$extensions/clap-libs/clap/LICENSE" "$dest/clap-LICENSE.txt"
    cp -X "$extensions/clap-libs/clap-helpers/LICENSE" "$dest/clap-helpers-LICENSE.txt"
    cp -X "$extensions/LICENSE.md" "$dest/clap-juce-extensions-LICENSE.md"
}

if [[ $publish -eq 1 ]]; then
    # Check everything a release needs before spending time on a build and notarisation.
    step "check release $tag can be published"
    command -v gh > /dev/null || { echo "--publish needs the GitHub CLI (brew install gh)." >&2; exit 1; }
    gh auth status > /dev/null 2>&1 || { echo "sign in to GitHub first: gh auth login" >&2; exit 1; }
    [[ "$(git branch --show-current)" == main ]] || { echo "publish from main." >&2; exit 1; }
    [[ -z "$(git status --porcelain)" ]] || { echo "the working tree has uncommitted changes; commit or stash them first." >&2; exit 1; }
    git fetch -q origin main
    [[ "$(git rev-parse HEAD)" == "$(git rev-parse origin/main)" ]] || { echo "main is not the same as origin/main; push (or pull) first." >&2; exit 1; }
    if git rev-parse -q --verify "refs/tags/$tag" > /dev/null || git ls-remote --exit-code --tags origin "refs/tags/$tag" > /dev/null 2>&1; then
        echo "tag $tag already exists; raise the version in CMakeLists.txt first." >&2
        exit 1
    fi
    echo "will publish $tag to $repo; running the full check first"
    "$root/scripts/check.sh" || { echo "not publishing: the check failed." >&2; exit 1; }
fi

step "check signing identity and notary profile"
identity="${SIGN_IDENTITY:-$(security find-identity -v -p codesigning | sed -n 's/.*"\(Developer ID Application:[^"]*\)".*/\1/p' | head -n1)}"
if [[ -z "$identity" ]]; then
    echo "no \"Developer ID Application\" certificate found in your keychain." >&2
    echo "Create one in Xcode (Settings > Accounts > Manage Certificates), or set SIGN_IDENTITY." >&2
    exit 1
fi
if ! security find-identity -v -p codesigning | grep -qF "\"$identity\""; then
    echo "signing identity not found in keychain: $identity" >&2
    exit 1
fi
echo "signing as: $identity"
if [[ $notarise -eq 1 ]] && ! xcrun notarytool history --keychain-profile "$profile" > /dev/null 2>&1; then
    echo "no notarytool credentials stored as '$profile'. Store them with:" >&2
    echo "  xcrun notarytool store-credentials $profile --apple-id <your Apple ID> --team-id <your team ID>" >&2
    echo "or set NOTARY_PROFILE to the name of an existing profile." >&2
    exit 1
fi

step "build and test release $version"
cmake --preset release
cmake --build --preset release
ctest --preset release

step "sign plugin and standalone"
rm -rf "$stage"
mkdir -p "$bundles" "$apps" "$package"
ditto "$artefacts/CLAP/Mastering Wizard.clap" "$bundles/Mastering Wizard.clap"
ditto "$artefacts/Standalone/Mastering Wizard.app" "$bundles/Mastering Wizard.app"
sign "$bundles/Mastering Wizard.clap"
sign --entitlements "$root/installer/standalone.entitlements" "$bundles/Mastering Wizard.app"
codesign --verify --deep --strict "$bundles/Mastering Wizard.clap"
codesign --verify --deep --strict "$bundles/Mastering Wizard.app"

if [[ $notarise -eq 1 ]]; then
    step "notarise plugin and standalone"
    ditto -c -k --keepParent "$bundles" "$stage/bundles.zip"
    notarise_zip "$stage/bundles.zip"
    xcrun stapler staple "$bundles/Mastering Wizard.clap"
    xcrun stapler staple "$bundles/Mastering Wizard.app"
fi

step "build installer and uninstaller"
build_applet "Install Mastering Wizard" "$root/installer/Install.applescript" "com.symbiantmusic.masteringwizard.installer"
build_applet "Uninstall Mastering Wizard" "$root/installer/Uninstall.applescript" "com.symbiantmusic.masteringwizard.uninstaller"
installer_resources="$apps/Install Mastering Wizard.app/Contents/Resources"
ditto "$bundles/Mastering Wizard.clap" "$installer_resources/Mastering Wizard.clap"
ditto "$bundles/Mastering Wizard.app" "$installer_resources/Mastering Wizard.app"
cp "$root/installer/install.sh" "$installer_resources/install.sh"
cp "$root/installer/uninstall.sh" "$apps/Uninstall Mastering Wizard.app/Contents/Resources/uninstall.sh"
sign "$apps/Install Mastering Wizard.app"
sign "$apps/Uninstall Mastering Wizard.app"
codesign --verify --deep --strict "$apps/Install Mastering Wizard.app"
codesign --verify --deep --strict "$apps/Uninstall Mastering Wizard.app"

if [[ $notarise -eq 1 ]]; then
    step "notarise installer and uninstaller"
    ditto -c -k --keepParent "$apps" "$stage/apps.zip"
    notarise_zip "$stage/apps.zip"
    xcrun stapler staple "$apps/Install Mastering Wizard.app"
    xcrun stapler staple "$apps/Uninstall Mastering Wizard.app"
fi

step "package"
ditto "$apps/Install Mastering Wizard.app" "$package/Install Mastering Wizard.app"
ditto "$apps/Uninstall Mastering Wizard.app" "$package/Uninstall Mastering Wizard.app"
sed "s/@VERSION@/$version/g" "$root/installer/Read Me.txt" > "$package/Read Me.txt"
cp -X "$root/installer/LICENSE.txt" "$package/LICENSE.txt"
cp -X "$root/LICENSE" "$package/AGPL-3.0.txt"
cp -X "$root/installer/Third-party notices.txt" "$package/Third-party notices.txt"
copy_licences "$package/Licences"
rm -f "$output"
ditto -c -k --keepParent "$package" "$output"

step "gatekeeper assessment"
for app in "$package/Install Mastering Wizard.app" "$package/Uninstall Mastering Wizard.app" "$bundles/Mastering Wizard.app"; do
    spctl --assess --type execute -vv "$app" 2>&1 || true
done

if [[ $publish -eq 1 ]]; then
    step "publish $tag"
    notes="$root/dist/release-notes.md"
    if [[ -f "$root/RELEASE_NOTES.md" ]]; then
        cp "$root/RELEASE_NOTES.md" "$notes"
    else
        cat > "$notes" <<NOTES
Mastering Wizard $version for macOS: a free mastering plugin in CLAP format, with a standalone app.

**Requirements:** macOS 12 or newer on Apple Silicon, and a CLAP host such as Bitwig Studio (or use the standalone app).

**To install:** download \`$asset\`, unzip it and double-click "Install Mastering Wizard". The plugin goes in \`~/Library/Audio/Plug-Ins/CLAP\` and the app in \`~/Applications\`; then rescan plugins in your host. "Uninstall Mastering Wizard" removes both. Everything is signed and notarised by Apple.

Licensed under AGPL-3.0-or-later. Provided as is, with no warranty and no support; issues and pull requests aren't monitored.
NOTES
    fi
    git tag -a "$tag" -m "Mastering Wizard $version"
    git push origin "refs/tags/$tag"
    gh release create "$tag" "$output" --repo "$repo" --title "$version" --notes-file "$notes" --verify-tag
    echo "published: https://github.com/$repo/releases/tag/$tag"
    echo "latest download: https://github.com/$repo/releases/latest/download/$asset"
fi

step "done"
echo "$output"
if [[ $notarise -eq 0 ]]; then
    echo "NOTE: built with --skip-notarize; this zip is signed but NOT notarised and will warn on other Macs."
fi
