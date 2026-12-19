#!/bin/bash
# Runs the LadderDrive unit tests (DSP model + output levels). Takes about a minute the first time.
# Run with: bash run_tests.sh
set -e
cd "$(dirname "$0")"
if ! command -v cmake >/dev/null && [ -x "/Applications/CMake.app/Contents/bin/cmake" ]; then export PATH="/Applications/CMake.app/Contents/bin:$PATH"; fi
cmake -S . -B build-tests -DLD_TESTS_ONLY=ON -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build-tests -j "$(sysctl -n hw.ncpu 2>/dev/null || nproc)"
ctest --test-dir build-tests --output-on-failure
