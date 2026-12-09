# Mastering Wizard

A free mastering plugin for macOS, in CLAP format with a standalone app. It listens to the loudest part of a mix, measures loudness (EBU R128 / ITU-R BS.1770), true peak and tonal balance, then suggests EQ, glue compression and true-peak limiter settings for a chosen target. You can accept or adjust each suggestion and compare the result with the original at matched loudness.

**Download and screenshots:** [symbiant.studio/mastering-wizard](https://symbiant.studio/mastering-wizard/)

![The Review step: a tonal balance chart beside four suggested changes, each with a one-line reason](docs/screenshot.jpg)

Targets:

| Target | Loudness | Ceiling | For |
| --- | --- | --- | --- |
| Streaming | -14 LUFS | -1.0 dBTP | Spotify, Apple Music, YouTube |
| Loud / Club | -9 LUFS | -0.3 dBTP | DJ sets and club systems |
| Podcast | -16 LUFS | -1.0 dBTP | Speech and spoken word |
| Gentle | -16 LUFS | -1.0 dBTP | Ambient and acoustic, light compression |

The suggestions are a starting point, not a guarantee: check the result by ear.

## Requirements

- macOS 12 or newer on Apple Silicon (arm64 only).
- Xcode with its command line tools (Xcode 26 or newer for `actool` to compile the app icon), CMake 3.25 or newer and Ninja (`brew install cmake ninja`).
- A CLAP host, such as Bitwig Studio, or the standalone app.

## Building

Dependencies (JUCE 8, clap-juce-extensions, Catch2) are fetched by CPM on the first configure and cached in `.cpm-cache/`.

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Use the `release` preset for an optimised build. Each build copies `Mastering Wizard.clap` into `~/Library/Audio/Plug-Ins/CLAP`; the standalone app is in `build/<preset>/MasteringWizard_artefacts/<config>/Standalone/`.

`scripts/check.sh` runs the full check: configure, build, unit tests, [clap-validator](https://github.com/free-audio/clap-validator) (downloaded into `tools/bin/` on first use) and the offline render harness, which processes every WAV in `tests/audio/` and checks null tests, gain, ceiling and wizard targets. Set `PRESET=release` to check the release build.

### Layout

- `src/dsp` - DSP classes (loudness meter, true-peak detector and limiter, EQ, glue compressor, spectrum and tonal balance), with no GUI dependencies.
- `src/wizard` - targets and the suggestion logic.
- `src/ui`, `src/PluginEditor.*`, `src/PluginProcessor.*` - the JUCE plugin and its interface.
- `tests` - Catch2 unit tests.
- `tools/render` - offline render harness; `tools/gen` - test audio generator; `tools/snapshot` - renders the interface to PNGs; `tools/fonts` - makes the embedded static fonts from the variable font releases.
- `installer` - installer and uninstaller applets and the texts shipped in the download.

### Packaging

`scripts/package.sh` builds the release preset, signs the plugin, app and installer applets with your Developer ID, notarises them and writes `dist/MasteringWizard-macOS.zip`. It uses the first "Developer ID Application" certificate in your keychain (or `SIGN_IDENTITY`) and a notarytool keychain profile named `mastering-wizard` (or `NOTARY_PROFILE`), created once with:

```sh
xcrun notarytool store-credentials mastering-wizard --apple-id <your Apple ID> --team-id <your team ID>
```

`scripts/package.sh --skip-notarize` signs without notarising, for local testing. `scripts/package.sh --publish` first runs `scripts/check.sh` and stops if it fails (there is no CI, so this is the check), then packages as above, tags `v<version>` (the version in `CMakeLists.txt`), pushes the tag and creates the GitHub release with the zip; it needs `gh`, signed in, a clean and pushed `main`, and a version not yet tagged. Release notes come from `RELEASE_NOTES.md` if it exists, or a short default. The zip's name has no version, so [this link](https://github.com/symb1ant/mastering-wizard-clap/releases/latest/download/MasteringWizard-macOS.zip) always downloads the newest release. If you distribute a fork, change the bundle and CLAP identifiers in `CMakeLists.txt` and `scripts/package.sh` as well as the name.

## Licence and naming

- Copyright (c) 2026 symb1ant. Licensed under the GNU Affero General Public License, version 3 or (at your option) any later version (AGPL-3.0-or-later). See [LICENSE](LICENSE). Source: https://github.com/symb1ant/mastering-wizard-clap.
- JUCE is used under the AGPLv3. Other third-party components and the embedded fonts (SIL Open Font License) are listed in [installer/Third-party notices.txt](installer/Third-party%20notices.txt).
- Forks are welcome, but a fork must use a different name and must not use "Symbiant Music", "symb1ant" or "Mastering Wizard".
- CLAP is an open standard by the free-audio project. Bitwig is a trademark of Bitwig GmbH; Apple, Mac and macOS are trademarks of Apple Inc.; other trademarks belong to their owners. This project is not affiliated with or endorsed by any of them.
- Provided as is, with no warranty and no support. Issues and pull requests aren't monitored: if you want changes, fork it.
