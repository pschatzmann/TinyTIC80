# API

See [`src/TIC80.h`](../src/TIC80.h) and [`src/TIC80FS.h`](../src/TIC80FS.h).
`TIC80::begin(board, audioOut)`, `loadCart()`, `addHidInput()`,
`setScaleToFit()`, `setFFT()`, `enableCartFFT()` and `loop()` are the core
surface. Filesystem methods (`loadCartFromFile()`, `chooseAndLoadCart()`,
`savePersistentData()`, `loadPersistentData()`) live in `TIC80FS<FS_T>` — a
template subclass parameterised on the filesystem type, so there is no hard
dependency on `<FS.h>` in the base class:

```cpp
#include <SD_MMC.h>          // or <LittleFS.h> etc. — before TIC80FS.h
#include <TIC80FS.h>

LCDBoardESP32S3_2_8Display board;
audio_tools::AudioBoardStream audioOut(...);
BLEHIDInput bleIn;       // player 1
USBHIDInput usbIn;       // player 2, if you add a second input device
TIC80FS<fs::FS> console; // fs::FS is the common base; LittleFS/SD satisfy it

void setup() {
  board.begin();
  audioOut.begin(cfg);              // see TIC80::begin()'s doc comment
  console.setScaleToFit();          // optional - stretch to fill the panel
  console.begin(board, audioOut);
  console.addHidInput(bleIn);       // -> TIC-80 gamepad "first"
  console.addHidInput(usbIn);       // -> TIC-80 gamepad "second"

  // Any one of:
  console.loadCartFromFile(SD_MMC, "/game.tic");      // one fixed cart, or
  console.chooseAndLoadCart(SD_MMC, "/carts");         // pick from a folder

  console.loadPersistentData(SD_MMC, "/game.save");  // optional pmem()
}
void loop() {
  console.loop();
  // Optional: persist pmem() periodically, or on your own save trigger.
  // console.savePersistentData(SD_MMC, "/game.save");
}
```

## Examples

- [`examples/demo`](../examples/demo) - the above pattern on the ESP32-S3
  Hosyond 2.8" board, playing a tiny bundled cart (`demo.lua`, packed into
  `demo_cart.h` by [`tools/make_demo_cart.py`](../tools/make_demo_cart.py))
  through that board's display and ES8311 codec.
- [`examples/menu`](../examples/menu) - the same board/cart player
  embedded as a widget (`TIC80View`, below) inside a
  [TinyMaterialDesign](https://github.com/pschatzmann/TinyMaterialDesign)
  app bar + menu (Open via a touch-driven file dialog, About, Exit)
  instead of one cart fixed at boot - the menu stays up and tappable the
  entire time a cart is running.

To load your own cart instead of the bundled demo, either:

- pack your own `.lua` file the same way (`make_demo_cart.py your.lua
  your_cart.h`) and embed it, or
- read a real binary `.tic` file's bytes (from LittleFS/SD) and pass them
  to `TIC80::loadCart()` - which is what `examples/menu`'s `FileDialog`
  does.

## Embedding TIC80 as a TinyMaterialDesign widget

`loop()` owns the whole board - its own framebuffer, display writes and
frame pacing. To instead place the running cart inside a layout alongside
other widgets (an app bar that stays visible, say), include
[`src/TIC80MaterialView.h`](../src/TIC80MaterialView.h) after
`<TinyMaterialDesign.h>` and add a `TIC80View` to the `Screen` like any
other widget - see `examples/menu`'s `setup()`/`loop()` for the full
pattern (a `tinymd::LinearLayout` gives it whatever space is left below
the app bar). It is a thin wrapper around three lower-level `TIC80`
methods also usable directly: `tick()` (engine/audio step, no
rendering), `blitTo(target, x, y, w, h)` (draws the current frame
stretched into any rectangle of any surface) and `setPointerFromView()`
(feeds a pointer sample expressed in some other surface's own local pixel
space). Never call `loop()` on a console also driven this way - they are
two competing render paths.

## Running as a TinyOS app

[TinyOS](https://github.com/pschatzmann/TinyOS) is a small Android-like
app system built on TinyMaterialDesign. Include
[`src/TinyOS/TIC80App.h`](../src/TinyOS/TIC80App.h) after `<TinyOS.h>` to
get a `TIC80App` that integrates as a first-class TinyOS app:

```cpp
#include <TinyOS.h>
#include <TinyOS/TIC80App.h>

tinyos::Device device;
tinyos::TinyOS os(device.board());

void setup() {
  device.begin();
  if (tinyos::FileSystem* fs = device.storage()) os.setFileSystem(*fs);
  tinyos::FileBrowserApp::install(os);
  if (auto* out = device.audioOutput()) TIC80App::install(os, *out);
  os.begin();
}
void loop() { os.update(); }
```

The Files browser opens `.tic` carts; the home-screen tile re-opens the
last one. The cart runs immersive (full screen, no bars); TinyOS edge
swipes handle home and back. Touch is routed through TinyOS's gesture
pipeline — tap, drag, long-press for right-click (see `TIC80View`'s doc).
See `examples/tinyos` for the complete sketch.

## Audio spectrum (FFT)

Two independent ways to get spectrum data, both fed from the same
synthesized audio every tick:

- `setFFT(fft)` forwards it into an already-`begin()`'d
  `arduino-audio-tools` `AudioFFTBase` (`AudioRealFFT`, `AudioKissFFT`,
  ...) you construct and configure yourself (matching `audioOut`'s sample
  rate/channels/bit depth) - read results the usual arduino-audio-tools
  way (`fft.magnitude(bin)`, its `AudioFFTConfig` callback, ...). This is
  for the *sketch* itself to use (e.g. a visualizer of its own); it does
  not feed the cart's own `fft()`/`vqt()` Lua API.
- `enableCartFFT()` makes a cart's own `fft()`/`vqt()` Lua calls
  (`tic_api_fft`/`tic_api_fftr`/`tic_api_vqt*`, used by some carts for
  spectrum-analyzer visual effects) return real data, computed the same
  way TIC-80 itself does (`kiss_fftr`), just fed from this port's own PCM
  instead of upstream's system-audio-device capture. Call it once after
  `begin()`.
