#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
preset="${PRESET:-debug}"
validator="$root/tools/bin/clap-validator"

if [[ $# -ge 1 ]]; then
    plugin="$1"
else
    plugin="$(find "$root/build/$preset/MasteringWizard_artefacts" -maxdepth 3 -type d -name '*.clap' -path '*/CLAP/*' 2>/dev/null | head -n1)"
fi

if [[ $# -ge 1 && ! -d "$plugin" ]]; then
    echo "not a .clap bundle: $plugin" >&2
    exit 1
fi

if [[ -z "${plugin:-}" ]]; then
    echo "no built .clap found for preset '$preset'; build first or pass a path" >&2
    exit 1
fi

if [[ ! -x "$validator" ]]; then
    "$root/scripts/fetch-clap-validator.sh"
fi

log="$(mktemp)"
trap 'rm -f "$log"' EXIT

echo "validating $plugin"
status=0
"$validator" validate "$plugin" 2>&1 | tee "$log" || status=$?

summary="$(sed 's/\x1b\[[0-9;]*m//g' "$log" | grep -E '^[0-9]+ tests run' | tail -n1)"
if [[ -z "$summary" ]]; then
    echo "clap-validator produced no summary" >&2
    exit 1
fi

failed="$(echo "$summary" | sed -E 's/.* ([0-9]+) failed.*/\1/')"
if [[ $status -ne 0 || "$failed" != "0" ]]; then
    echo "clap-validator FAILED: $summary" >&2
    exit 1
fi

echo "clap-validator passed: $summary"
