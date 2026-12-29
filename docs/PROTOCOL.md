# Protocol sources and open questions

Sources: TimeLine User Manual Rev F and Mobile Rev H, BigSky User Manual Rev D (strymon.net/manuals). All CC numbers and ranges were
read from the MIDI Specification pages, then compared automatically with the independent pencilresearch/midi database: no conflicts.
The core tests contain a second, hand-written copy of both tables.

## Not settled by the manuals

| Topic | What the software does |
|---|---|
| Order of machines on CC19 (0-11) | Not documented. Panel order clockwise from the lower left is assumed; set "CC19 = 0 means" in MIDI SETTINGS to match your pedal |
| TimeLine Trem/Filter Speed, 0-34 | 35 steps, but only 34 ratios are printed. Shows the step number instead of guessing |
| Value of each list option | Assumed to follow the menu order in the manual (e.g. dTape Tape Speed: 0 = Fast) |
| BigSky Value Encoder, CC20, 0-1 | Direction not described. Offered as two raw buttons |
| Tap footswitch, CC81 on TimeLine | The manual says off=0/on=127, Strymon's MIDI article says 0 when pressed. Sent as 0, then 127 |
| MIDI Start/Stop | Not mentioned. Off by default |

## Differences from the original brief

* **CC70 on BigSky does not start Freeze/Infinite.** It selects which of the two the hold function uses. CC97 (Press/Hold) activates it,
  and was missing from the brief. Both are implemented.
* CC97 Infinite Repeats on TimeLine was also missing and has been added.
* Smear applies to Digital, Pattern, Reverse, Ice and Swell only. High Pass applies to all machines except dTape and dBucket.

## What the pedals report

* TimeLine: with GLOBLS > MIDIST on, it sends the CC values of a preset when it loads. That is how values become SYNCED.
* BigSky: no such option is documented in Rev D. A value becomes SYNCED only when the pedal itself transmits it.
* Preset names cannot be read over documented MIDI.

## SysEx

Both manuals document that a dump started on the pedal (GLOBLS > PR DMP) can be recorded by a MIDI recorder. They publish no message
format and no request command. The software therefore records and replays exact bytes, and never decodes, edits or requests anything.
