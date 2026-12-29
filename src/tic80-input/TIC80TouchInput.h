#pragma once
/**
 * @file TIC80TouchInput.h
 * @brief Touch-panel HID input for TIC-80: swipe gestures map to the d-pad
 * and face-button taps (from on-screen buttons added by TIC80MenuApp) are
 * forwarded as single-frame gamepad events.
 *
 * Swipe mapping:
 *   swipe right → d-pad Right (btn 3)
 *   swipe left  → d-pad Left  (btn 2)
 *   swipe down  → d-pad Down  (btn 1)
 *   swipe up    → d-pad Up    (btn 0)
 *
 * Short taps (displacement < swipeThreshold) emit no d-pad — TIC-80's own
 * touch polling still sees them as mouse left-click events.
 *
 * Usage: add to the console after console.begin(), normally via
 * TIC80MenuApp::addFaceButtons() which wires up everything automatically.
 *
 * @code
 *   TIC80TouchInput touchIn(device.board());
 *   app.addFaceButtons(touchIn);   // adds A/B/X/Y bar buttons + registers swipe
 *   console.addHidInput(touchIn);  // adds swipe d-pad to the console
 * @endcode
 */
#include "TinyHID.h"
#include <TinyGPU.h>

namespace tic80_arduino {

/**
 * @brief HIDInput that translates touch gestures into TIC-80 gamepad events.
 *
 * Swipe direction (held) → continuous d-pad signal (hat).
 * Face-button taps come in via tapFaceButton(), called by on-screen buttons
 * in TIC80MenuApp; they emit a one-frame press followed by a release.
 */
class TIC80TouchInput : public thid::HIDInput {
 public:
  static constexpr int16_t kDefaultSwipeThreshold = 20;  // pixels

  /**
   * @param board           board whose touch panel to read
   * @param swipeThreshold  minimum displacement (pixels) before a touch is
   *                        treated as a swipe rather than a tap
   */
  explicit TIC80TouchInput(tinygpu::LCDBoard& board,
                           int16_t swipeThreshold = kDefaultSwipeThreshold)
      : board_(board), threshold_(swipeThreshold) {}

  bool begin() override { return true; }
  const char* name() const override { return "touch-gamepad"; }

  /// Polled by the HID bridge on every TIC-80 engine tick.
  void loop() override {
    auto* td = board_.touch();
    if (!td) return;

    // Drain a pending one-frame face-button release first so it lands on
    // the tick after the press.
    if (pendingRelease_) {
      pendingRelease_ = false;
      emitGamepad(thid::kHatCentered, 0);
    }

    bool touched = td->isTouched();
    if (touched) {
      tinygpu::Point p;
      if (!td->getPoint(p)) { prevTouched_ = false; return; }

      if (!prevTouched_) {
        startX_ = p.x;
        startY_ = p.y;
      }

      const int16_t dx = p.x - startX_;
      const int16_t dy = p.y - startY_;
      uint8_t hat = thid::kHatCentered;

      if (abs(dx) > threshold_ || abs(dy) > threshold_) {
        if (abs(dx) >= abs(dy))
          hat = (dx > 0) ? 2 : 6;  // East / West
        else
          hat = (dy > 0) ? 4 : 0;  // South / North (y increases downward)
      }

      emitGamepad(hat, 0);
      prevTouched_ = true;
    } else if (prevTouched_) {
      prevTouched_ = false;
      emitGamepad(thid::kHatCentered, 0);
    }
  }

  /// Called by on-screen face buttons: emits a press this tick and queues a
  /// release for the next tick.  Mask: 0x01=A  0x02=B  0x04=X  0x08=Y.
  void tapFaceButton(uint32_t btnMask) {
    emitGamepad(thid::kHatCentered, btnMask);
    pendingRelease_ = true;
  }

 private:
  tinygpu::LCDBoard& board_;
  int16_t            threshold_;
  bool               prevTouched_   = false;
  int16_t            startX_        = 0;
  int16_t            startY_        = 0;
  bool               pendingRelease_ = false;

  void emitGamepad(uint8_t hat, uint32_t buttons) {
    static const int16_t axes[6] = {};
    emit(thid::HIDEvent::makeGamepad(axes, hat, buttons));
  }
};

}  // namespace tic80_arduino

#ifndef TIC80_NO_AUTO_NAMESPACE
using tic80_arduino::TIC80TouchInput;
#endif
