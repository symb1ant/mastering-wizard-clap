#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-or-later
set -euo pipefail

source_dir="$1"
clap_dir="$HOME/Library/Audio/Plug-Ins/CLAP"
app_dir="$HOME/Applications"

mkdir -p "$clap_dir" "$app_dir"
rm -rf "$clap_dir/Mastering Wizard.clap" "$app_dir/Mastering Wizard.app"
/usr/bin/ditto "$source_dir/Mastering Wizard.clap" "$clap_dir/Mastering Wizard.clap"
/usr/bin/ditto "$source_dir/Mastering Wizard.app" "$app_dir/Mastering Wizard.app"
