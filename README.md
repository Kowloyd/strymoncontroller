# Strymon Dual Control

Independent MIDI controller for the **Strymon TimeLine** and **Strymon BigSky**: VST3, Audio Unit (macOS) and standalone.
It processes no audio. Uputstvo na našem jeziku: [docs/UPUTSTVO.md](docs/UPUTSTVO.md)

Not affiliated with or endorsed by Strymon. "Strymon", "TimeLine" and "BigSky" are their owner's trademarks. Before you publish or
sell this under the current name, get permission or rename it: `-DSDC_PRODUCT_NAME="..."` plus the title in `src/gui/PluginEditor.cpp`.

## Build

Needs CMake 3.24+, a C++20 compiler and, on first run, internet access (CMake downloads JUCE 8.0.14).

| System | Prerequisites | Command |
|---|---|---|
| macOS 11+ | Xcode, CMake | `./scripts/build.sh` (arm64 + x86_64) |
| Windows x64 | Visual Studio 2022 with C++, CMake | `.\scripts\build.ps1` |
| Linux x64 | see the `apt-get` line in `.github/workflows/all-platforms.yml` | `./scripts/build.sh` |

Results are in `build/StrymonDualControl_artefacts/Release`.

GitHub Actions builds, tests and packages **Windows x64** on every push to `main`; download the result from the run's Artifacts.
The `all-platforms` workflow (macOS with `auval`, Windows, Linux) runs only when started by hand.

Useful options: `-DSDC_JUCE_PATH=<checkout>`, `-DSDC_BUILD_PLUGIN=OFF` (core and its tests only, no JUCE), `-DSDC_UNIVERSAL=OFF`.

## Install by hand

| | macOS | Windows | Linux |
|---|---|---|---|
| VST3 | `~/Library/Audio/Plug-Ins/VST3` | `C:\Program Files\Common Files\VST3` | `~/.vst3` |
| AU | `~/Library/Audio/Plug-Ins/Components` | | |

## Licence notes

JUCE 8 is dual-licensed (AGPLv3 or a commercial JUCE licence). A closed-source release needs the commercial licence.

## Documentation

[Architecture](docs/ARCHITECTURE.md) · [Protocol and its open questions](docs/PROTOCOL.md) · [Phase report](docs/STATUS.md)
