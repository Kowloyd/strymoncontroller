# Architecture

```
protocol/*.json ──build time──► ParameterRegistry
                                      │
 host / GUI ─ atomics ─► AutomationEngine ─► ApplicationCore ─► MidiTransport ─► MidiDeviceManager ─► ports
                              ▲               │ Morph, Macro, Scene, Clock,        or lock-free queue ─► host MIDI out
                              └── updates ◄───┘ Feedback, SysEx, Library     ◄─── MidiRouter ◄─ input
```

`src/core` is plain C++20 and knows nothing about JUCE, windows or ports. `src/plugin` adapts it to hosts and MIDI devices. `src/gui`
talks only to `ApplicationCore` and the host parameters. No CC number exists outside `protocol/`.

| Module | File |
|---|---|
| ApplicationCore | `core/ApplicationCore` |
| PluginProcessor, PluginEditor | `plugin/PluginProcessor`, `gui/PluginEditor` |
| MidiDeviceManager, MidiTransport, MidiRouter | `plugin/MidiDeviceManager`, `core/MidiTransport`, `core/MidiRouter` |
| TimeLineDriver, BigSkyDriver | `core/DeviceDriver` |
| ParameterRegistry | `core/ParameterRegistry` |
| PresetManager, PresetLibrarian | `core/PresetLibrary` |
| SceneManager, MorphEngine, MacroEngine, AutomationEngine | same names in `core/` |
| MidiClockEngine, FeedbackEngine, SysExManager, StateManager | same names in `core/` |
| DiagnosticsEngine | `core/Diagnostics.h` |

## Threads

| Thread | Does | Never does |
|---|---|---|
| Audio | atomics, two bounded lock-free queues, sample-accurate clock | locks, allocation, device I/O |
| Engine (about 1 ms) | all logic, MIDI output | GUI |
| System MIDI input | hands messages to the core | |
| Message | GUI, host parameter notifications, opening ports, library file | wait for MIDI |

`ApplicationCore` has one mutex, held only for short in-memory work. Messages are collected under it and sent after it is released.

## Synchronisation rules

* Sending makes a value PENDING, never SYNCED.
* A pedal message equal to something sent within the echo window is treated as MIDI-through echo and proves nothing.
* Any other valid pedal message makes the value SYNCED, updates the host parameter and is not sent back.
* A preset change makes everything UNKNOWN. Values outside the documented range are ignored and logged.
* Losing the port turns SYNCED into UNKNOWN. Opening a project sends nothing unless the user enables it.

## Preset transition

Bank Select → Program Change → settling pause → machine type → parameters. Parameters still queued for the old preset are discarded.

## Adding a pedal

Add a JSON file and a `DeviceDriver`, then extend `DeviceId`, `numDevices` and the fixed two-element arrays. Host ids are
`<prefix>_<parameter id>`: never rename them after a release, because saved sessions refer to them.
