# TinyTIC80

[TIC-80](https://tic80.com) is a free, open-source fantasy console with a fixed
240×136 screen, Lua scripting, and thousands of free carts on
[tic80.com/play](https://tic80.com/play).

**TinyTIC80 ports TIC-80's own engine — not a reimplementation — to
microcontroller boards with an LCD display**, so a cart written for the desktop
app runs unmodified on real hardware. It wires that engine to three sibling
libraries so a sketch never has to touch the engine directly — video through
[TinyGPU](https://github.com/pschatzmann/TinyGPU), audio through
[arduino-audio-tools](https://github.com/pschatzmann/arduino-audio-tools),
input through [TinyHID](https://github.com/pschatzmann/TinyHID). The whole
engine also builds and runs on the desktop for fast iteration before flashing
a board (see [docs/DESKTOP.md](docs/DESKTOP.md)).

For the full menu-driven player (AppBar, FileDialog, soft gamepad) see
`examples/menu` and `examples/softpad`.

## Installation

```sh
cd ~/Arduino/libraries
git clone https://github.com/pschatzmann/TinyTIC80.git
git clone https://github.com/pschatzmann/TinyGPU.git
git clone https://github.com/pschatzmann/arduino-audio-tools.git
git clone https://github.com/pschatzmann/TinyHID.git
```

Optional — only when your board or sketch needs them:

| Library | When needed |
|---|---|
| [arduino-audio-driver](https://github.com/pschatzmann/arduino-audio-driver) | Boards with an audio codec (Hosyond, Guition P4) |
| [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) | BLE gamepad / keyboard via `BLEHIDInput` |
| [TinyMaterialDesign](https://github.com/pschatzmann/TinyMaterialDesign) | `examples/menu` and `examples/softpad` |
| [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI) | `TIC80DeviceTFTeSPI` |
| [stm32f723-disco](https://github.com/pschatzmann/stm32f723-disco) | STM32F723E-Discovery board |

**ESP32**: enable PSRAM (`OPI PSRAM` in board menu — engine needs ~2–3 MB) and
use a large partition scheme (`huge_app`) if you hit "Sketch too big".

## Docs

| | |
|---|---|
| [BOARDS.md](docs/BOARDS.md) | Supported hardware and device classes |
| [ARCHITECTURE.md](docs/ARCHITECTURE.md) | TinyGPU / audio-tools / TinyHID integration and how to replace each |
| [API.md](docs/API.md) | `TIC80` class API and usage |
| [FEATURES.md](docs/FEATURES.md) | What's supported, what's not |
| [DESKTOP.md](docs/DESKTOP.md) | Building and running on the desktop |
| [BUILDING.md](docs/BUILDING.md) | Regenerating the vendored TIC-80 engine |
