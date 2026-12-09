#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
dest="$root/tools/bin/clap-validator"
api="https://api.github.com/repos/free-audio/clap-validator/releases/latest"

# In CI, GITHUB_TOKEN avoids the API's anonymous rate limit.
auth=()
if [[ -n "${GITHUB_TOKEN:-}" ]]; then
    auth=(-H "Authorization: Bearer $GITHUB_TOKEN")
fi

url="$(curl -fsSL "${auth[@]+"${auth[@]}"}" "$api" | grep -o '"browser_download_url": *"[^"]*macos[^"]*aarch64[^"]*\.zip"' | head -n1 | sed 's/.*"\(https[^"]*\)"/\1/')"
if [[ -z "$url" ]]; then
    echo "could not find a macOS aarch64 clap-validator release" >&2
    exit 1
fi

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

echo "downloading $url"
curl -fsSL -o "$work/release.zip" "$url"
mkdir -p "$work/zip" "$work/tar"
unzip -q "$work/release.zip" -d "$work/zip"

archive="$(find "$work/zip" -name '*.tar.gz' | head -n1)"
if [[ -n "$archive" ]]; then
    tar -xzf "$archive" -C "$work/tar"
    search="$work/tar"
else
    search="$work/zip"
fi

binary="$(find "$search" -type f -name clap-validator | head -n1)"
if [[ -z "$binary" ]]; then
    echo "clap-validator binary not found in release archive" >&2
    exit 1
fi

mkdir -p "$(dirname "$dest")"
cp "$binary" "$dest"
chmod +x "$dest"
xattr -d com.apple.quarantine "$dest" 2>/dev/null || true
"$dest" --version
