#pragma once
/**
 * @file TIC80DesktopInput.h
 * @brief Desktop-only (`#ifndef ESP32`) input helper: a `thid::HIDInput`
 * that polls SDL2's keyboard state and reports it as a gamepad - the
 * usual desktop stand-in for a real BLE/USB gamepad, for any example that
 * also builds and runs on the desktop (see examples/demo and
 * README's "Running a real example on the desktop"). Not included by
 * TIC80.h itself - only sketches that need it include it directly, same
 * as TinyHID's own input backends.
 *
 * Includes TIC80.h (rather than TinyHID.h directly) purely to reuse its
 * existing TinyHID.h include - needs `-DARDUINO`/`-DIS_DESKTOP` on the
 * desktop target either way (see ../CMakeLists.txt and TIC80.h's own
 * comment above its TinyHID.h include) to keep TinyHID's Linux-only
 * evdev/uinput backend, irrelevant on desktop, from being pulled in.
 */
#ifndef ESP32

#include <SDL.h>

#include "TIC80.h"

namespace tic80_arduino {

/**
 * @brief Desktop stand-in for a BLE/USB gamepad: polls SDL2's keyboard
 * state each loop() and reports it as a TinyHID keyboard event (arrow
 * keys + Z/X, the same mapping TIC-80's own keyboard-as-gamepad fallback
 * documents - see TIC80.cpp). SDL_Scancode values for these keys are
 * themselves USB HID usage-page-0x07 codes (SDL deliberately mirrors that
 * page for the standard keyboard range), so they're used directly here -
 * no translation table needed.
 */
class DesktopKeyboardHIDInput : public thid::HIDInput {
 public:
  bool begin() override { return true; }
  const char* name() const override { return "sdl-keyboard"; }

  void loop() override {
    const Uint8* state = SDL_GetKeyboardState(nullptr);
    uint8_t keys[6] = {0};
    uint8_t n = 0;
    auto addKey = [&](SDL_Scancode sc) {
      if (n < 6 && state[sc]) keys[n++] = static_cast<uint8_t>(sc);
    };
    addKey(SDL_SCANCODE_RIGHT);
    addKey(SDL_SCANCODE_LEFT);
    addKey(SDL_SCANCODE_DOWN);
    addKey(SDL_SCANCODE_UP);
    addKey(SDL_SCANCODE_Z);
    addKey(SDL_SCANCODE_X);
    emit(thid::HIDEvent::makeKeyboard(0, keys));
  }
};

}  // namespace tic80_arduino

#endif  // !ESP32
