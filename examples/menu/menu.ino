/**
 * @file menu.ino
 * @brief TIC-80 player with a Material Design chrome: AppBar + Open / About /
 * Exit menu, FileDialog for cart selection, full-screen TIC80View.
 * All UI logic lives in TIC80MenuApp (src/TIC80MenuApp.h).
 *
 * Board selection (ESP32): change TIC80_BOARD to your hardware. Desktop and
 * STM32 are auto-detected — no define needed.
 *
 * Filesystem: LittleFS on both platforms. Upload this example's data/demo.tic
 * via Tools > "ESP32 Sketch Data Upload" (or arduino-cli uploaddata) on a real
 * board; on the desktop the CMakeLists.txt `menu_desktop` target points
 * LITTLEFS_ROOT at this example's data/ folder.
 *
 * "Exit" in the menu calls device.shutdown() — deep sleep on ESP32 (stays
 * off until reset), std::exit(0) on the desktop.
 */
#include <Arduino.h>
// TIC80.h first: its include order matters for Arduino's library resolver.
#define TIC80_BOARD TINYGPU_BOARD_HOSYOND_ESP32S3_28  // change for your ESP32 board
#include "TIC80.h"
#include "TIC80Device.h"
#include "TIC80Input.h"
#include "TIC80GUI.h"
#include <LittleFS.h>

TIC80DefaultDevice device;
TIC80DefaultInput  in;
TIC80MenuApp       app(device, in, LittleFS);
TIC80TouchInput    touchIn(device.board());

void setup() {
  Serial.begin(115200);
  delay(1000);

  // Register menu items in the order they should appear.
  // addOpenMenuItem / addAboutMenuItem / addExitMenuItem are built-in helpers;
  // addMenuItem adds any custom item with a label and a callback.
  app.addOpenMenuItem();
  app.addAboutMenuItem();
  app.addExitMenuItem();
  // Swipe → d-pad; adds A / B / X / Y tap buttons on the right of the app bar.
  app.addFaceButtons(touchIn);

  device.begin();
  LittleFS.begin();
  app.begin();
}

void loop() { app.update(); }
