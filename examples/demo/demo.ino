/**
 * @file demo.ino
 * @brief Runs a TIC-80 cart — loads from SD_MMC if a card is present (shows
 * a file chooser), falls back to the embedded demo cart otherwise.
 * Status and error text is rendered on-screen with TinyFonts.
 *
 * On ESP32: define TIC80_BOARD (once, before the includes) to pick your board:
 *   #define TIC80_BOARD TINYGPU_BOARD_HOSYOND_ESP32S3_28   ← this file's default
 *   #define TIC80_BOARD TINYGPU_BOARD_GUITION_ESP32S3_43
 *   #define TIC80_BOARD TINYGPU_BOARD_ESP32_CYD_24
 *   #define TIC80_BOARD TINYGPU_BOARD_GUITION_ESP32P4_43
 *
 * On desktop (CMakeLists.txt `demo_desktop` target) or STM32: no define needed.
 *
 * Board settings (Tools menu, ESP32 boards): select "PSRAM: Enabled" (quad or
 * OPI) — TIC-80's engine and the TinyFonts framebuffer each need PSRAM.
 *
 * Input default: BLE gamepad / keyboard on ESP32, arrow keys + Z/X on desktop.
 */
#include <Arduino.h>
// TIC80.h first: its include order matters for Arduino's library resolver.
#define TIC80_BOARD TINYGPU_BOARD_HOSYOND_ESP32S3_28  // change for your ESP32 board
#include "TIC80.h"
#include "TIC80FS.h"
#include "TIC80Device.h"
#include "TIC80Input.h"
// TinyFonts: after TinyGPU (pulled in by TIC80.h) so TinyGPUFont compiles.
#include <TinyFontsGPU.h>

#include "demo_cart.h"

TIC80DefaultDevice     device;
TIC80DefaultInput      in;
TIC80FS<fs::FS>        console;

// Font for the status / error screen (Lato12 is readable at typical scales).
TinyGPUFont<RGB565>    uiFont(Lato12);

// ---------------------------------------------------------------------------
// Draws a single line of TinyFonts text centred vertically in the top quarter
// of the screen, then pushes the buffer to the display.  Used for status and
// error messages before the TIC-80 engine takes over rendering.
// ---------------------------------------------------------------------------
static void drawStatus(const char* msg, RGB565 color = RGB565(255, 255, 255)) {
  tinygpu::FrameBuffer<RGB565> fb(device.board().width(), device.board().height(),
                         FontRGB565);
  fb.setFont(uiFont);
  fb.clear(RGB565(0, 0, 0));
  fb.drawText(8, static_cast<int>(device.board().height()) / 4, msg, color);
  device.board().display().writeData(fb);
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  if (!device.begin()) {
    Serial.println("device.begin() failed");
    while (true) delay(1000);
  }

  auto* audioOut = device.audio();
  console.setScaleToFit(true);
  if (!audioOut || !console.begin(device.board(), *audioOut)) {
    drawStatus("begin() failed: enable PSRAM", RGB565(255, 80, 80));
    Serial.println("TIC80::begin() failed - enable PSRAM (Tools > PSRAM)");
    while (true) delay(1000);
  }
  console.addHidInput(in);

  // Load from SD_MMC when a card is present and has .tic files; the chooser
  // blocks until the user picks one.  Fall back to the embedded cart if no
  // storage is mounted, the card is empty, or storage is not supported on
  // this board.
  if (device.storage()) {
    drawStatus("Loading from SD card...");
    if (!console.chooseAndLoadCart(*device.storage(), "/")) {
      // No .tic files on the card — load the built-in demo.
      console.loadCart(kDemoCart, kDemoCart_len);
    }
  } else {
    console.loadCart(kDemoCart, kDemoCart_len);
  }
}

void loop() { console.loop(); }
