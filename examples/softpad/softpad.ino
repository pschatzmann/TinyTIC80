/**
 * @file softpad.ino
 * @brief TIC-80 player with an on-screen software gamepad rendered via
 * [TinyMaterialDesign](https://github.com/pschatzmann/TinyMaterialDesign).
 *
 * Layout (landscape 320×240):
 *
 *   ┌─────────────────────────────┐
 *   │  AppBar  (48 px)            │   ← menu → Open / About / Exit
 *   ├─────────────────────────────┤
 *   │                             │
 *   │      TIC80View  (112 px)    │   ← running cart (or hint text)
 *   │                             │
 *   ├──────┬──────────────┬───────┤
 *   │ D-pad│    START     │  A B  │   ← TIC80GamepadPanel (80 px)
 *   └──────┴──────────────┴───────┘
 *
 * All UI logic lives in TIC80MenuApp (src/TIC80MenuApp.h).
 * The gamepad panel is added with a single addGamepadPanel() call.
 *
 * Filesystem: LittleFS on both platforms. Upload this example's data/demo.tic
 * via Tools > "ESP32 Sketch Data Upload" (or arduino-cli uploaddata) on a real
 * board; on the desktop the CMakeLists.txt target points LITTLEFS_ROOT at this
 * example's data/ folder.
 */
#include <Arduino.h>
#define TIC80_BOARD TINYGPU_BOARD_HOSYOND_ESP32S3_28  // change for your ESP32 board
#include "TIC80.h"
#include "TIC80Device.h"
#include "TIC80Input.h"
#include "TIC80GUI.h"
#include <LittleFS.h>

TIC80DefaultDevice device;
TIC80DefaultInput  in;
TIC80MenuApp       app(device, in, LittleFS);

void setup() {
  Serial.begin(115200);
  delay(1000);

  app.addOpenMenuItem();
  app.addAboutMenuItem();
  app.addExitMenuItem();
  app.addGamepadPanel();  // reserves 80 px at the bottom for the soft gamepad

  device.begin();
  LittleFS.begin();
  app.begin();
}

void loop() { app.update(); }
