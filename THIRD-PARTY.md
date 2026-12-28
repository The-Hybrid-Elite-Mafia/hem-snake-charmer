# What HEM Snake Charmer and HEM Snake Charmer 3D use

HEM Snake Charmer is free software under the GNU GPL version 3 (see LICENSE).
Source code: https://github.com/The-Hybrid-Elite-Mafia/hem-snake-charmer

## Inside the program
| What | License | How |
|---|---|---|
| The Hybrid Core, commit 162a09d6480c9a5a8f1649366981bdba9a62f9cc | GPLv3 | windows, drawing, ASIO and Windows output. Fetched during the build, not changed |
| Steinberg VST3 SDK v3.8.1 build 84 | MIT | the VST3 plugin. Fetched during the build |
| Steinberg ASIO SDK 2.3.4 | GPLv3 (Steinberg offers GPLv3 or its own license; this project uses GPLv3) | the standalone. Fetched during the build with its SHA-512 checked, never stored here |
| stb (truetype, image) | MIT or public domain | comes with The Hybrid Core |
| HEM panel art: frame with badge and light bars, circuit board, knobs, buttons, power button, LED columns | Hybrid Elite Mafia's own art, from The Hybrid Core (GPLv3) | cut and arranged for this panel by `tools/art/make_sheet.py` |
| Crown and snake | made for this project, GPLv3 | rendered by `tools/art/make_art.py` |
| Poppins fonts | SIL Open Font License 1.1 | comes with The Hybrid Core |

VST is a trademark of Steinberg Media Technologies GmbH. ASIO is a trademark and software of Steinberg Media Technologies GmbH.

## Only on the build robots, never shipped
Mesa software OpenGL (MIT), Inno Setup (its own free license), Windows' own speaking voice for test recordings, Steinberg's VST3 validator (part of the VST3 SDK).

## Open source projects read while writing this
- The Hybrid Core (GPLv3): read in full where used. The plugin glue, the window sizing and the build scripts follow its patterns; two of its build scripts (fetch-asio-sdk, fetch-mesa) are reused.
- Steinberg VST3 SDK and ASIO SDK (above): their interfaces.

No other project's code was read or copied. The detector, the engine, the meters, the spectrum, the 3D screen and the panels are written for this project.
