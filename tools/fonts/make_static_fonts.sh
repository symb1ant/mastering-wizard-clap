#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
if [[ $# -ne 1 || ! -d "$1" ]]; then
    echo "usage: $0 <folder with Inter.ttf, SpaceGrotesk.ttf, JetBrainsMono.ttf and their OFL-*.txt>" >&2
    exit 1
fi
src="$(cd "$1" && pwd)"
dest="$root/resources/fonts"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

python3 -m venv "$work/venv"
"$work/venv/bin/pip" install --quiet --disable-pip-version-check "fonttools==4.55.3"

cat > "$work/rename.py" <<'PY'
import sys
from fontTools.ttLib import TTFont

path, family, style = sys.argv[1], sys.argv[2], sys.argv[3]
font = TTFont(path)
names = font["name"]
postscript = f"{family}-{style}".replace(" ", "")
for record in list(names.names):
    if record.nameID in (1, 2, 3, 4, 6, 16, 17, 25):
        names.removeNames(nameID=record.nameID)
for platform, encoding, language in ((3, 1, 0x409), (1, 0, 0)):
    names.setName(family, 1, platform, encoding, language)
    names.setName(style, 2, platform, encoding, language)
    names.setName(f"{postscript};static", 3, platform, encoding, language)
    names.setName(f"{family} {style}", 4, platform, encoding, language)
    names.setName(postscript, 6, platform, encoding, language)
font.save(path)
PY

make_instance() {
    local input="$1" weight="$2" family="$3" style="$4" output="$5"
    "$work/venv/bin/fonttools" varLib.instancer "$src/$input" "wght=$weight" --quiet -o "$dest/$output"
    "$work/venv/bin/python" "$work/rename.py" "$dest/$output" "$family" "$style"
    echo "wrote $output"
}

mkdir -p "$dest"
make_instance Inter.ttf 400 "MW Inter" Regular Inter-Regular.ttf
make_instance Inter.ttf 500 "MW Inter" Medium Inter-Medium.ttf
make_instance Inter.ttf 600 "MW Inter" SemiBold Inter-SemiBold.ttf
make_instance SpaceGrotesk.ttf 600 "MW Space Grotesk" SemiBold SpaceGrotesk-SemiBold.ttf
make_instance SpaceGrotesk.ttf 700 "MW Space Grotesk" Bold SpaceGrotesk-Bold.ttf
make_instance JetBrainsMono.ttf 400 "MW JetBrains Mono" Regular JetBrainsMono-Regular.ttf
make_instance JetBrainsMono.ttf 600 "MW JetBrains Mono" SemiBold JetBrainsMono-SemiBold.ttf

cp "$src"/OFL-*.txt "$dest/"
