# HEM Snake Charmer

A free de-esser plugin by Hybrid Elite Mafia. VST3 and standalone (ASIO), Windows 10/11 64-bit.

It listens to the highs above **Cutoff**, compares them with the whole vocal, and turns the vocal down for a moment when an "s" takes over. No delay is added (0 samples).

**Status:** in testing. No public release yet.

| Control | Range | Starts at |
|---|---|---|
| Cutoff | 800 Hz to 8 kHz | 2.5 kHz |
| Threshold | -20 to 0 dB | 0 dB (does nothing until you lower it) |
| Listen | on / off | off |
| Mix | 0 to 100 % | 100 % |
| Input, Output | -60 to +10 dB | 0 dB |
| Width | -100 (mono) to +100 | 0 |
| Pan | 100 L to 100 R | C |
| Bypass, Match | on / off | off |

The round power button is lit while the plugin works and dark while it is bypassed. Clicking it does the same as Bypass.

Drag a knob up or down, hold Shift for fine moves, use the wheel, double-click a knob to put it back. Double-click a number to type one.

## In this repository
- `engine/` the sound. Every number that had to be chosen is in `engine/Tuning.hpp`, marked OUR CHOICE
- `ui/` the panel: HEM's 3D metal art (`assets/`), with every value, number and meter drawn live on top
- `tools/art/` makes the panel pictures from the HEM art
- `plugin/` the VST3, `app/` the standalone, `installer/` the Setup.exe
- `tests/` every test; they run on GitHub for each change

Built on [The Hybrid Core](https://github.com/The-Hybrid-Elite-Mafia/HybridCore). License: GPLv3. Everything used is listed in `THIRD-PARTY.md`.
