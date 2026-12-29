/**
 * @file tinyos.ino
 * @brief TinyTIC80 as a TinyOS app: TIC-80 runs as one of the apps on the
 * TinyOS home screen. The Files browser opens .tic carts; the home-screen
 * tile re-opens the last cart. The cart runs immersive (full screen, no
 * bars), with TinyOS edge swipes for home and back.
 *
 * Put .tic carts in the root of the LittleFS or SD card, then browse to
 * them with the Files app to play one. TIC-80's controls:
 *   tap         left click / A button
 *   drag        move pointer
 *   long-press  right click
 *
 * Board: Hosyond ESP32-S3 2.8" (the default; change TINYOS_BOARD to yours).
 */
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>

#include "TinyOS.h"           // first: Arduino library discovery needs this
#include "TinyOS/Device.h"
#include "TinyOS/TIC80App.h"  // TinyTIC80 integration

using namespace tinyos;

Device device;
TinyOS os(device.board());

void setup() {
  Serial.begin(115200);
  device.begin();

  if (FileSystem* storage = device.storage()) {
    os.setFileSystem(*storage);
  }

  FileBrowserApp::install(os);
  SettingsApp::install(os);

  if (auto* out = device.audioOutput()) {
    TIC80App::install(os, *out);
  }

  os.begin();
}

void loop() {
  os.update();
  delay(1);
}
