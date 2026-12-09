#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-or-later
set -euo pipefail

removed=0
for target in "$HOME/Library/Audio/Plug-Ins/CLAP/Mastering Wizard.clap" "$HOME/Applications/Mastering Wizard.app"; do
    if [[ -e "$target" ]]; then
        rm -rf "$target"
        removed=$((removed + 1))
    fi
done
echo "$removed"
