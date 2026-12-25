#!/bin/bash
# Installs @NAME@ on this Mac: the plugins and the app.
# Double-click (first time: right-click > Open).

cd "$(dirname "$0")" || exit 1

VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"
APP_DIR="/Applications"
[ -w "$APP_DIR" ] || APP_DIR="$HOME/Applications"
mkdir -p "$VST3_DIR" "$AU_DIR" "$APP_DIR"

rm -rf "$VST3_DIR/@NAME@.vst3" "$AU_DIR/@NAME@.component" "$APP_DIR/@NAME@.app"
cp -R "@NAME@.vst3" "$VST3_DIR/" && cp -R "@NAME@.component" "$AU_DIR/" && cp -R "@NAME@.app" "$APP_DIR/" || {
    echo "Something could not be copied. Please send a picture of this window."
    read -n 1 -s -r -p "Press any key to close"
    exit 1
}

# Files downloaded from the internet are quarantined by macOS; clear that so
# your DAW is allowed to load the plugin.
xattr -dr com.apple.quarantine "$VST3_DIR/@NAME@.vst3" "$AU_DIR/@NAME@.component" "$APP_DIR/@NAME@.app" 2>/dev/null
killall -9 AudioComponentRegistrar >/dev/null 2>&1

echo "@NAME@ is installed."
echo "  App: $APP_DIR/@NAME@.app"
echo "  In Logic, MainStage and other DAWs: restart them, then look under Elteko Sound Design."
read -n 1 -s -r -p "Press any key to close"
