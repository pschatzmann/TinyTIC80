#pragma once
/**
 * @file TIC80GamepadPanel.h
 * @brief On-screen gamepad panel: d-pad + face buttons + START, wired to TIC80.
 */
#include "../TIC80.h"
#include "TIC80GamepadButton.h"

namespace tic80_arduino {

/**
 * @brief Composite gamepad panel: d-pad (↑ ← ↓ →) + A / B face buttons +
 * START, all wired directly into a TIC80 instance via setButton().
 *
 * Usage:
 * ```cpp
 * TIC80GamepadPanel<tinygpu::RGB565> gamepad(console);
 * // in setup():
 * gamepad.begin(tinymd::Bounds(0, padY, screenW, 80));
 * gamepad.addTo(app.screen());
 * ```
 *
 * Button mapping: 0=up 1=down 2=left 3=right 4=A 5=B 6=X(START).
 *
 * @tparam RGB  Pixel colour type (e.g. tinygpu::RGB565).
 */
template <typename RGB>
class TIC80GamepadPanel {
 public:
  explicit TIC80GamepadPanel(TIC80& console) : console_(console) {}

  /**
   * @brief Lay out all buttons within the given strip bounds.
   *
   * The strip should span the full screen width; buttons are placed relative
   * to its top-left corner.  Call once in setup() before addTo().
   */
  void begin(tinymd::Bounds strip) {
    const int32_t x = strip.x;
    const int32_t y = strip.y;
    const int32_t w = strip.w;
    const int32_t h = strip.h;

    // Button size derived from height so a true plus-cross fits in 3 rows.
    // gap=2 → kBtnSz = (h - 2*gap) / 3
    constexpr int32_t kGap  = 2;
    const int32_t kBtnSz = (h - 2 * kGap) / 3;
    const int32_t vOff   = (h - 3 * kBtnSz - 2 * kGap) / 2;

    // D-pad: true plus/cross — ↑ row0·col1, ← →  row1·col0·col2, ↓ row2·col1
    const int32_t dc0 = x + 4;
    const int32_t dc1 = dc0 + kBtnSz + kGap;
    const int32_t dc2 = dc1 + kBtnSz + kGap;
    const int32_t dr0 = y + vOff;
    const int32_t dr1 = dr0 + kBtnSz + kGap;
    const int32_t dr2 = dr1 + kBtnSz + kGap;

    btnUp_    = TIC80GamepadButton<RGB>({dc1, dr0, kBtnSz, kBtnSz}, "^");
    btnLeft_  = TIC80GamepadButton<RGB>({dc0, dr1, kBtnSz, kBtnSz}, "<");
    btnRight_ = TIC80GamepadButton<RGB>({dc2, dr1, kBtnSz, kBtnSz}, ">");
    btnDown_  = TIC80GamepadButton<RGB>({dc1, dr2, kBtnSz, kBtnSz}, "v");

    btnUp_.onPress    = [this](bool p) { console_.setButton(0, p); };
    btnDown_.onPress  = [this](bool p) { console_.setButton(1, p); };
    btnLeft_.onPress  = [this](bool p) { console_.setButton(2, p); };
    btnRight_.onPress = [this](bool p) { console_.setButton(3, p); };

    // START — horizontally centred, vertically centred in middle row
    constexpr int32_t kStartW = 60;
    btnStart_ = TIC80GamepadButton<RGB>(
        {x + (w - kStartW) / 2, dr1, kStartW, kBtnSz}, "START");
    btnStart_.onPress = [this](bool p) { console_.setButton(6, p); };

    // A / B — stacked on the right: B top (row0), A bottom (row2)
    const int32_t ac = x + w - kBtnSz - 4;
    btnB_ = TIC80GamepadButton<RGB>({ac, dr0, kBtnSz, kBtnSz}, "B");
    btnA_ = TIC80GamepadButton<RGB>({ac, dr2, kBtnSz, kBtnSz}, "A");
    btnA_.onPress = [this](bool p) { console_.setButton(4, p); };
    btnB_.onPress = [this](bool p) { console_.setButton(5, p); };
  }

  /// Add all gamepad buttons to a screen as fixed (non-scrolling) widgets.
  void addTo(tinymd::Screen<RGB>& screen) {
    screen.addFixedWidget(btnUp_);
    screen.addFixedWidget(btnDown_);
    screen.addFixedWidget(btnLeft_);
    screen.addFixedWidget(btnRight_);
    screen.addFixedWidget(btnStart_);
    screen.addFixedWidget(btnA_);
    screen.addFixedWidget(btnB_);
  }

 private:
  TIC80& console_;
  TIC80GamepadButton<RGB> btnUp_, btnDown_, btnLeft_, btnRight_;
  TIC80GamepadButton<RGB> btnA_, btnB_, btnStart_;
};

}  // namespace tic80_arduino
