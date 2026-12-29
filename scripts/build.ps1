# Builds and tests on Windows (Visual Studio 2022 with the C++ workload).
$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")
cmake -S . -B build -A x64 @args;                         if ($LASTEXITCODE) { exit $LASTEXITCODE }
cmake --build build --config Release --parallel;          if ($LASTEXITCODE) { exit $LASTEXITCODE }
ctest --test-dir build -C Release --output-on-failure;    if ($LASTEXITCODE) { exit $LASTEXITCODE }
Write-Host "Done: build\StrymonDualControl_artefacts\Release"
