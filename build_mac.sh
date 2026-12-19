#!/bin/bash
# Builds LadderDrive (AU + VST3 + AAX + Standalone app). AU and VST3 are installed for your user.
# The AAX is built unsigned: it loads in Pro Tools Developer. Official releases are signed separately;
# if ~/.jowsie/sign_aax.sh exists (a private signing hook, not part of this repo), it is run with the AAX path.
# Needs: Apple Command Line Tools (xcode-select --install) and CMake. No full Xcode required.
set -e
cd "$(dirname "$0")"

if ! command -v cmake >/dev/null; then
  if [ -x "/Applications/CMake.app/Contents/bin/cmake" ]; then
    export PATH="/Applications/CMake.app/Contents/bin:$PATH"
  else
    echo "CMake not found. Install it from https://cmake.org/download/ and run this again."; exit 1
  fi
fi

cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j "$(sysctl -n hw.ncpu)"

echo
echo "Done. Installed to ~/Library/Audio/Plug-Ins/Components (AU) and ~/Library/Audio/Plug-Ins/VST3."
echo "Standalone app: $(pwd)/build/LadderDrive_artefacts/Release/Standalone"
echo "Checking the AU with Apple's validator (only LadderDrive; never run 'auval -a')..."
killall -9 AudioComponentRegistrar 2>/dev/null || true   # refresh macOS's AU list so the new build is found
auval -v aufx Ldrv Jows 2>/dev/null | tail -n 3 || true

AAX="$(pwd)/build/LadderDrive_artefacts/Release/AAX/LadderDrive.aaxplugin"
if [ -d "$AAX" ]; then
  echo
  echo "AAX built: $AAX"
  if [ -f "$HOME/.jowsie/sign_aax.sh" ]; then
    bash "$HOME/.jowsie/sign_aax.sh" "$AAX" || echo "Signing failed (see above). The unsigned AAX still works in Pro Tools Developer."
  else
    echo "This AAX is unsigned: it loads in Pro Tools Developer (Avid's free developer build)."
  fi
fi
