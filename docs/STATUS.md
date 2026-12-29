# Phase report, version 1.0.0

Development environment: Linux x64 container and GitHub Actions (Windows Server 2022, MSVC). No pedals, no macOS machine.

| Phase | Implemented | Verified here |
|---|---|---|
| 1 Foundation | CMake, JUCE 8.0.14, VST3, Standalone, AU target | VST3 and Standalone built on Linux and Windows; VST3 loaded in a test host on both |
| 2 MIDI infrastructure | ports, hot-plug, queue, priorities, rate limit, thru, monitor | logic by tests; **real ports not exercised** |
| 3 TimeLine | 48 parameters, 13 commands, 200 slots, looper | tables and simulator |
| 4 BigSky | 56 parameters, 6 commands, 300 slots, Freeze / Infinite | tables and simulator |
| 5 Bidirectional | sync states, echo and loop protection | tests including daisy-chain loopback |
| 6 Presets | plugin presets, slot library, dumps, backup | tests; dumps with synthetic data only |
| 7 Control | 128 scenes, morph, 8 macros, automation, clock | tests |
| 8 GUI | 8 pages, resizable from 1100 x 760 | rendered at two sizes and inspected |
| 9 Testing | core (12,817 checks), processor/GUI, VST3 host | all pass; core also under address, UB and thread sanitizers |
| 10 Release | CI for three systems, packaging, installers | Windows workflow and installer build run; **installer not executed, macOS/Linux jobs not run** |

## Remaining limitations

1. **No test with real TimeLine or BigSky hardware.** Hardware communication must not be called finished until the checklist below passes.
2. AU, macOS, Logic Pro and other DAWs have not been tested, and the macOS code has not been compiled. Windows is compiled and tested automatically, without MIDI devices.
3. The local Linux build had no ALSA, Xrandr, Xinerama or Xcursor headers, so it was compiled without direct MIDI ports.
4. Settling times (120 ms after a preset, 40 ms after a machine change) are cautious guesses, not measured values.
5. A second instance of the plugin cannot open the same MIDI port on some systems, notably Windows.
6. Installers are not signed or notarised.
7. A dump can be attributed only when each pedal has its own MIDI input; with a shared input it is not recorded.
8. The interface is in English only.

## Hardware checklist

1. Set channels, outputs and inputs. On TimeLine turn MIDI CC, MIDI PA and MIDIST on.
2. Move every main knob in the app and on the pedal. Watch the monitor.
3. Calibrate CC19: click a machine, compare with the pedal, adjust "CC19 = 0 means".
4. Select 00A, 63B, 64A, 99B on TimeLine and 00A, 42B, 42C, 85A, 85B, 99C on BigSky.
5. Go through every list parameter and compare the names.
6. Test looper, footswitches, taps, Infinite, Freeze, expression and bypass.
7. Recall scenes that change presets; raise the settling time if parameters are lost.
8. Record a dump. Replay it only after the pedal has been backed up with Strymon's own software.
9. Unplug and re-plug the interface while running.
