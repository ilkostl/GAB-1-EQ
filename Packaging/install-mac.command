#!/bin/bash
# Installs @NAME@ on this Mac: the plugins and the app.
# Double-click (first time: right-click > Open).

cd "$(dirname "$0")" || exit 1

VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"
APP_DIR="/Applications"
[ -w "$APP_DIR" ] || APP_DIR="$HOME/Applications"
mkdir -p "$VST3_DIR" "$AU_DIR" "$APP_DIR"

# An app of another version stays beside the new one, with its number in the name, to go back to.
OLD=$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$APP_DIR/@NAME@.app/Contents/Info.plist" 2>/dev/null)
NEW=$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "@NAME@.app/Contents/Info.plist" 2>/dev/null)
KEPT=""
if [ -n "$OLD" ] && [ "$OLD" != "$NEW" ]; then
    KEPT="$APP_DIR/@NAME@ $OLD.app"
    rm -rf "$KEPT"
    mv "$APP_DIR/@NAME@.app" "$KEPT" || KEPT=""
fi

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
touch "$APP_DIR/@NAME@.app" # Finder shows the new icon

echo "@NAME@ is installed."
echo "  App: $APP_DIR/@NAME@.app"
[ -n "$KEPT" ] && echo "  The app you had before is still there: $KEPT"
echo "  In Logic, MainStage and other DAWs: restart them, then look under Elteko Sound Design."
read -n 1 -s -r -p "Press any key to close"
