#!/usr/bin/env bash
# Builds and tests on macOS or Linux. Extra arguments go to CMake, e.g. -DSDC_JUCE_PATH=/path/to/JUCE
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "$@"
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
echo "Done: build/StrymonDualControl_artefacts/Release"
