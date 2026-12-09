#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
preset="${PRESET:-debug}"
build="$root/build/$preset"
audio="$root/tests/audio"
out="$build/render-out"

step() { printf '\n==> %s\n' "$*"; }

cd "$root"

step "configure ($preset)"
cmake --preset "$preset"

step "build ($preset)"
cmake --build --preset "$preset"

step "ctest"
ctest --preset "$preset"

step "clap-validator"
PRESET="$preset" "$root/scripts/validate.sh"

step "test audio"
if [[ ! -f "$audio/pink_noise.wav" ]]; then
    "$build/tools/gen/make_test_audio_artefacts/$(tr '[:lower:]' '[:upper:]' <<< "${preset:0:1}")${preset:1}/make_test_audio" "$audio/pink_noise.wav"
else
    echo "using existing $audio/pink_noise.wav"
fi

render="$build/tools/render/render"
mkdir -p "$out"

shopt -s nullglob nocaseglob
files=("$audio"/*.wav)
shopt -u nocaseglob
if [[ ${#files[@]} -eq 0 ]]; then
    echo "no WAV files in $audio" >&2
    exit 1
fi

for file in "${files[@]}"; do
    name="$(basename "${file%.*}")"

    step "render $name (pass-through, block 512)"
    "$render" "$file" "$out/$name.null.wav" --block-size 512 --expect-null

    step "render $name (pass-through, block 333)"
    "$render" "$file" "$out/$name.null333.wav" --block-size 333 --expect-null

    step "render $name (-6 dB gain, block 1024)"
    "$render" "$file" "$out/$name.gain.wav" --block-size 1024 --gain -6 --expect-gain -6

    step "render $name (compressor and limiter on, ceiling -1 dBTP)"
    "$render" "$file" "$out/$name.limited.wav" --block-size 512 \
        --param compBypass=0 --param compThreshold=-20 \
        --param limBypass=0 --param limDrive=12 --param limCeiling=-1 \
        --expect-ceiling -1

    for target in streaming loud podcast gentle; do
        step "render $name (wizard, $target)"
        "$render" "$file" "$out/$name.$target.wav" --wizard "$target" --expect-target
    done
done

step "all checks passed"
