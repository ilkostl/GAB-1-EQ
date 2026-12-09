#!/bin/bash
# Installs a ready-made GAB-2 EQ Beta download (from the GitHub build) on this Mac.
# Double-click (first time: right-click > Open).

cd "$(dirname "$0")" || exit 1

VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST3_DIR" "$AU_DIR"

rm -rf "$VST3_DIR/GAB-2 EQ Beta.vst3" "$AU_DIR/GAB-2 EQ Beta.component"
cp -R "GAB-2 EQ Beta.vst3" "$VST3_DIR/"
cp -R "GAB-2 EQ Beta.component" "$AU_DIR/"

# Files downloaded from the internet are quarantined by macOS; clear that so
# your DAW is allowed to load the plugin.
xattr -dr com.apple.quarantine "$VST3_DIR/GAB-2 EQ Beta.vst3" "$AU_DIR/GAB-2 EQ Beta.component" 2>/dev/null
[ -d "GAB-2 EQ Beta.app" ] && xattr -dr com.apple.quarantine "GAB-2 EQ Beta.app" 2>/dev/null
killall -9 AudioComponentRegistrar >/dev/null 2>&1

echo "GAB-2 EQ Beta installed. Restart your DAW (or rescan plugins)."
read -n 1 -s -r -p "Press any key to close"
