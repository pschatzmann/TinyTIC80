#pragma once
/**
 * @file TIC80DefaultInput.h
 * @brief Platform-selected HID input so sketches need no #ifdef blocks.
 *
 * Include after TIC80Device.h and declare:
 *   TIC80DefaultInput in;
 *
 * Platform mapping:
 *   Desktop / SDL   → DesktopKeyboardHIDInput  (arrow keys + Z/X)
 *   ESP32           → thid::BLEHIDInput         (BLE gamepad / keyboard)
 *   STM32           → no input (TIC80DefaultInput is not defined)
 *
 * For wired USB on ESP32-S3: replace with thid::USBHIDInput directly.
 */

#if defined(__linux__) || defined(__APPLE__) || defined(_WIN32)
#include "TIC80DesktopInput.h"
using TIC80DefaultInput = DesktopKeyboardHIDInput;

#elif defined(ESP32)
// Define TIC80_NO_BLE to opt out of the BLE gamepad default.
#ifndef TIC80_NO_BLE
#include "TinyHID/BLEHIDInput.h"
using TIC80DefaultInput = thid::BLEHIDInput;
#endif

#endif
// STM32 / TFT_eSPI: TIC80DefaultInput is not defined — declare a custom input.
