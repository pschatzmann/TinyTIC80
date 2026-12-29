#pragma once
/**
 * @file TIC80GamepadButton.h
 * @brief Press-and-hold widget for on-screen gamepad buttons.
 */
#include <TinyMaterialDesign.h>
#include <functional>

namespace tic80_arduino {

/**
 * @brief A minimal Widget for press-and-hold gamepad use.
 *
 * Fires onPress(true) when the finger touches the button (kDrag kBegan or
 * kTap) and onPress(false) when it lifts (kDrag kEnded, or on the next
 * update() after a kTap so TIC-80 sees at least one tick with the button
 * held). Drawn as a filled rounded rectangle with a centred text label.
 *
 * @tparam RGB  Pixel colour type (e.g. tinygpu::RGB565).
 */
template <typename RGB>
class TIC80GamepadButton : public tinymd::Widget<RGB> {
 public:
  TIC80GamepadButton() = default;
  TIC80GamepadButton(tinymd::Bounds b, const char* label) : label_(label) {
    this->bounds = b;
  }

  std::function<void(bool)> onPress;

  bool onGesture(const tinygpu::GestureEvent& event) override {
    using tinygpu::GestureType;
    using tinygpu::GesturePhase;
    bool changed = false;
    switch (event.type) {
      case GestureType::kDrag:
        if (event.phase == GesturePhase::kBegan) { pressed_ = true;  changed = true; }
        if (event.phase == GesturePhase::kEnded) { pressed_ = false; changed = true; }
        break;
      case GestureType::kTap:
        pressed_ = true;
        pendingRelease_ = true;
        changed = true;
        break;
      default:
        return false;
    }
    if (changed && onPress) onPress(pressed_);
    return true;
  }

  bool update(uint32_t /*nowMs*/) override {
    if (pendingRelease_) {
      pendingRelease_ = false;
      pressed_ = false;
      if (onPress) onPress(false);
    }
    return false;
  }

  void draw(tinygpu::ISurface<RGB>& target) override {
    RGB bg  = pressed_ ? RGB(80, 120, 200) : RGB(50, 50, 70);
    RGB txt = RGB(255, 255, 255);
    RGB bdr = RGB(130, 150, 220);
    auto& b = this->bounds;
    target.fillRect(b.x, b.y, b.w, b.h, bg);
    target.drawRect(b.x, b.y, b.w, b.h, bdr);
    int16_t tx = b.x + (b.w - static_cast<int16_t>(strlen(label_)) * 6) / 2;
    int16_t ty = b.y + (b.h - 8) / 2;
    target.drawText(tx, ty, label_, txt);
  }

  bool isDraggable() const override { return true; }

 private:
  const char* label_   = "";
  bool pressed_        = false;
  bool pendingRelease_ = false;
};

}  // namespace tic80_arduino
