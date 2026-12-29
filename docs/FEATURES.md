# Features

## What's supported

- Lua carts (TIC-80's default and most widely used scripting language),
  plus **Fennel** and **MoonScript** carts - both compile to/run on the
  same vendored Lua VM, so upstream ships each as a pre-baked Lua-source
  compiler (`fennel.c`/`moonscript.c`, plus LPeg for MoonScript's parser)
  loaded into the cart's `lua_State` at boot; no new VM or bindings
  needed. Enabled by default; drop either with
  `--no-fennel`/`--no-moonscript` on `migrate_from_tic80.py` if you need
  the flash back (see [BUILDING.md](BUILDING.md) and the main
  [README](../README.md#arduino-installation)). JS/Wren/Squirrel/... carts
  are still **not** supported - vendoring another engine that needs its
  own VM means adding its file list to `migrate_from_tic80.py` (follow the
  `LUA_API_SOURCES`/`LUA_VENDOR_SOURCES` pattern).
- Plain binary `.tic` cart files (what `tic80.com`'s own export and most
  tools produce) - from RAM (`TIC80::loadCart()`) or straight from a
  LittleFS/SD/SD_MMC file (`TIC80FS<fs::FS>::loadCartFromFile()` — see
  [`src/TIC80FS.h`](../src/TIC80FS.h)).
- **PNG-wrapped carts** (a cart saved inside a screenshot PNG, `tic80.com`'s
  own export default and what most cart-sharing sites use) - the common
  case, where the cart's compressed bytes sit verbatim in a "caRt" PNG
  chunk, decoded via a from-scratch, dependency-free inflate
  (`tic_inflate.c`). The older steganography fallback (cart bytes hidden
  in the image's pixels, used when a cart doesn't fit in a chunk) is
  **not** supported - that would need real PNG image decoding, not just a
  chunk scan; such a PNG loads as an empty cart (no crash).
- The legacy `CHUNK_CODE_ZIP` cart chunk format (same inflate as above).
- TIC-80's `btn()`/`btnp()` gamepad API, driven from up to 4 BLE/USB
  gamepads or keyboards (arrow keys + Z/X, TIC-80's own documented
  keyboard-as-gamepad scheme) via TinyHID, one per `TIC80::addHidInput()`
  call - see its doc comment.
- TIC-80's `mouse()` API, from any added device's HID mouse reports
  (relative or absolute/touchscreen), and the board's own touch panel (if
  `tinygpu::LCDBoard::touch()` returns one) - fed into the same shared
  mouse, no extra wiring needed.
- `pmem()` (a cart's small persistent save-data store) - not durable on
  its own; call `TIC80FS::savePersistentData()`/`loadPersistentData()`
  against a file to keep it across reboots (see `TIC80FS.h`).
- Audio (`sfx()`/music), written synchronously each frame to any
  already-`begin()`'d `arduino-audio-tools` `AudioStream`.
- A cart's `trace()`/`print()` output and Lua runtime errors - forwarded
  to `Serial`, so cart bugs are visible instead of silently doing nothing.
- A simple on-device cart picker, `TIC80FS::chooseAndLoadCart()`: lists
  `.tic` files in a directory and blocks (rendering a text menu) until a
  gamepad press or a touch panel tap picks one - use instead of
  `loadCart()`/`loadCartFromFile()` for a multi-cart SD card (see
  `TIC80FS.h`). For a touch-driven Material Design equivalent instead of
  that text menu, see `examples/menu` (TinyMaterialDesign's `FileDialog`).
- `loop()` paces itself to TIC-80's fixed 60 Hz tick rate on its own
  (`micros()`-based), so cart animation/music timing stays correct even
  with no audio device driving it incidentally.
- `setScaleToFit()`: stretches TIC-80's fixed 240x136 output to fill the
  board's panel exactly, independently on each axis (not uniformly, since
  the panel's own aspect ratio is essentially never 240:136) - instead of
  `begin()`'s default 1:1, centered rendering. See its doc comment.
- Embedding the console as a widget inside a
  [TinyMaterialDesign](https://github.com/pschatzmann/TinyMaterialDesign)
  layout (`TIC80View`, [`src/TIC80MaterialView.h`](../src/TIC80MaterialView.h))
  instead of `loop()` owning the whole board - see `examples/menu` and
  [API.md](API.md#embedding-tic80-as-a-tinymaterialdesign-widget). Touch/
  mouse input inside the view drives TIC-80's shared mouse (left click,
  drag, and long-press as a touch panel's stand-in for a right click).
- Running as a [TinyOS](https://github.com/pschatzmann/TinyOS) app
  (`TIC80App`, [`src/TinyOS/TIC80App.h`](../src/TinyOS/TIC80App.h)):
  appears on the TinyOS home screen, registers `.tic` as its file type
  (Files browser opens carts directly), re-opens the last cart from the
  home-screen tile, and runs immersive (full screen, TinyOS edge-gesture
  navigation). See `examples/tinyos` and
  [API.md](API.md#running-as-a-tinyos-app).
- A sketch-level tap into the synthesized audio for real spectrum data
  (`TIC80::setFFT()`, any `arduino-audio-tools` `AudioFFTBase` driver),
  and `TIC80::enableCartFFT()` to make a cart's own `fft()`/`vqt()` Lua
  calls return real data too - see [API.md](API.md#audio-spectrum-fft).

## What's not

- **Steganography-encoded PNG carts** and scripting engines other than
  Lua/Fennel/MoonScript - see above.
- Upstream's `miniaudio.h`-based system-audio-device capture for
  `tic_api_fft()`/`tic_api_vqt()` - not applicable on a microcontroller
  (and not vendored here at all); `fft.c` is patched (see
  `migrate_from_tic80.py`'s `FFT_C_FIXUPS`) to feed those calls from
  TIC-80's own synthesized audio instead - see `enableCartFFT()` above.
