# Desktop build

This ships as an Arduino library (the Arduino IDE/arduino-cli always build
it their own way and never read this), but the vendored engine itself
(`src/tic80/` - everything except the hand-written adapter at the top of
`src/`: `TIC80.h`/`.cpp`/`TIC80DesktopInput.h`) is plain, dependency-free C
with no Arduino/TinyGPU/arduino-audio-tools/TinyHID in it.
[`CMakeLists.txt`](../CMakeLists.txt) builds that engine, plus a small
smoke test (`tic80_create`/`tic80_tick`/`tic80_sound`/`tic80_delete`, the
host equivalent of `examples/test-core-compile`), with a regular desktop
toolchain (gcc/clang/MSVC) - no Arduino/ESP32 toolchain and no board
needed. Useful for a fast compile/link/run cycle (with a debugger,
sanitizers, etc.) while iterating on the engine itself or on
`tools/migrate_from_tic80.py`:

```sh
cmake -S . -B build
cmake --build build
./build/tic80_smoke_test
```

Re-run the configure step after re-running `migrate_from_tic80.py` (e.g.
with `--no-fennel`/`--no-moonscript`), since the file list under
`src/tic80/` can change.

## Running a real example on the desktop

Every example builds *and runs* right on the desktop - the same,
unmodified `.ino` files that also target real hardware:

- `test-core-compile.ino` only touches a small, portable slice of the
  Arduino API (`Serial`, `millis()`/`micros()`/`delay()`, and
  `ESP.getFreeHeap()`/`getFreePsram()` guarded behind `#if defined(ESP32)`)
  and none of TinyGPU/arduino-audio-tools/TinyHID.
- `demo.ino` and `menu.ino` drive real display/audio/BLE hardware, which
  has no desktop equivalent - so, under `#ifdef ESP32`/`#else`, each swaps
  in TinyGPU's SDL2 desktop board (`LCDBoardDesktopSDL` - opens a window;
  its mouse doubles as the touch panel), arduino-audio-tools'
  [MiniAudioStream](https://miniaud.io/) (instead of the board's ES8311
  codec), and a small keyboard-as-gamepad `thid::HIDInput` this library
  itself provides for exactly this
  ([`src/TIC80DesktopInput.h`](../src/TIC80DesktopInput.h) - arrow keys +
  Z/X) instead of the real BLE gamepad.

The same `cmake -S . -B build` step fetches
[Arduino-Emulator](https://github.com/pschatzmann/Arduino-Emulator) (the
same project [TinyGPU's](https://github.com/pschatzmann/TinyGPU) own
`CMakeLists.txt` uses for its examples) and, for `demo`/`menu`,
TinyGPU/arduino-audio-tools/TinyHID/TinyMaterialDesign themselves too
(reusing a sibling checkout of each if there is one next to this repo -
this library's own development layout - otherwise fetching fresh from
GitHub):

```sh
cmake --build build --target test-core-compile
./build/test-core-compile              # loops forever, same as on a real board - Ctrl+C to stop

cmake --build build --target demo_desktop
./build/demo_desktop                   # opens a window; arrow keys + Z/X play - Ctrl+C to stop

cmake --build build --target menu_desktop
./build/menu_desktop                   # opens a window with a Material Design menu (Open/About/Exit)
```

## Building the examples for a real board

`examples/*` are real Arduino sketches, so checking they build for their
*actual target board* needs the Arduino/ESP32 toolchain and board
packages, not a desktop compiler. If
[`arduino-cli`](https://arduino.github.io/arduino-cli) is on your `PATH`,
the same `cmake -S . -B build` configure step also defines targets that
just invoke it with each example's right board/FQBN, so one command
checks every example still compiles for real hardware:

```sh
cmake --build build --target examples
```

(or `example_test_core_compile` / `example_demo` / `example_menu` to build
just one). Equivalent to running these directly:

```sh
arduino-cli compile -b esp32:esp32:esp32s3:PSRAM=enabled \
    examples/test-core-compile
arduino-cli compile -b esp32:esp32:esp32s3:PSRAM=enabled,PartitionScheme=huge_app \
    examples/demo
arduino-cli compile -b esp32:esp32:esp32s3:PSRAM=enabled,PartitionScheme=huge_app \
    examples/menu
```

(`demo`/`menu` need the larger `huge_app` partition scheme - see the main
[README](../README.md#arduino-installation).) If `arduino-cli` isn't
found, these targets are silently skipped
(`TIC80_BUILD_ARDUINO_EXAMPLES=OFF` to skip them anyway).
