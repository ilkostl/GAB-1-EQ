#!/bin/bash
# GAB-2 EQ - one-click build and install for macOS.
# Double-click this file (first time: right-click > Open).

cd "$(dirname "$0")" || exit 1

pause_and_exit() {
    echo
    read -n 1 -s -r -p "Press any key to close this window"
    exit "$1"
}

echo "=================================================="
echo "  GAB-2 EQ - building for your Mac"
echo "=================================================="
echo

# 1. Apple's free command line tools (compiler + git)
if ! xcode-select -p >/dev/null 2>&1; then
    echo "Apple's free developer tools are needed first."
    echo "A window will pop up: click Install and wait until it finishes"
    echo "(5-15 minutes). Then double-click this file again."
    xcode-select --install
    pause_and_exit 0
fi

# 2. CMake (the build tool)
CMAKE="$(command -v cmake || true)"
for candidate in /opt/homebrew/bin/cmake /usr/local/bin/cmake /Applications/CMake.app/Contents/bin/cmake \
                 "$(python3 -m site --user-base 2>/dev/null)/bin/cmake"; do
    if [ -z "$CMAKE" ] && [ -x "$candidate" ]; then CMAKE="$candidate"; fi
done

if [ -z "$CMAKE" ]; then
    echo "Installing CMake (build tool) into your user folder..."
    python3 -m pip install --user --quiet cmake || {
        echo "Could not install CMake automatically."
        echo "Download it from https://cmake.org/download/ (macOS .dmg), drag it to"
        echo "Applications, then double-click this file again."
        pause_and_exit 1
    }
    CMAKE="$(python3 -m site --user-base)/bin/cmake"
fi

echo "Using CMake: $CMAKE"
echo
echo "Building... the first time this downloads JUCE and takes 5-10 minutes."
echo

"$CMAKE" -B build -DCMAKE_BUILD_TYPE=Release || pause_and_exit 1
"$CMAKE" --build build --config Release --parallel || pause_and_exit 1

# 3. Install (the build already copied the plugins; make sure, and refresh AU cache)
VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST3_DIR" "$AU_DIR"
# "GAB-2 EQ Beta" is the same plugin under its old name: remove it so the two don't clash
rm -rf "$VST3_DIR/GAB-2 EQ Beta.vst3" "$AU_DIR/GAB-2 EQ Beta.component"
rm -rf "$VST3_DIR/GAB-2 EQ.vst3" "$AU_DIR/GAB-2 EQ.component"
cp -R "build/GAB2EQ_artefacts/Release/VST3/GAB-2 EQ.vst3" "$VST3_DIR/"
cp -R "build/GAB2EQ_artefacts/Release/AU/GAB-2 EQ.component" "$AU_DIR/"
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true

echo
echo "=================================================="
echo "  Done! GAB-2 EQ is installed:"
echo "    VST3: $VST3_DIR/GAB-2 EQ.vst3"
echo "    AU:   $AU_DIR/GAB-2 EQ.component"
echo "  Also built a standalone app you can try right away:"
echo "    $(pwd)/build/GAB2EQ_artefacts/Release/Standalone/GAB-2 EQ.app"
echo "  Restart your DAW (or rescan plugins) to see GAB-2 EQ."
echo "=================================================="
pause_and_exit 0
