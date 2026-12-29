#pragma once
/// @file TIC80MaterialView.h
/// TinyMaterialDesign widget for embedding TIC-80 inside a layout — see TIC80View.
#include "../TIC80.h"
#include "TinyMaterialDesign/Core/Widget.h"

namespace tic80_arduino {

/**
 * @brief TinyMaterialDesign widget that hosts a running TIC-80 console,
 * sized and positioned by a layout like any other control.
 *
 * Use this instead of TIC80::loop() when embedding the console inside a
 * TinyMaterialDesign App (e.g. alongside an app bar or menu). Include after
 * \<TinyMaterialDesign.h\> and drive everything through App::update() —
 * never call TIC80::loop() alongside it (they write to separate framebuffers).
 *
 * Usage (see examples/menu):
 * @code
 * TIC80 console;
 * TIC80View view(console);
 * // add view to a layout, then:
 * view.active = true;   // once a cart is loaded
 * @endcode
 *
 * Touch input is wired automatically: drag → left mouse, long-press →
 * right mouse. Scroll wheel and gamepad/keyboard still reach TIC-80 through
 * TIC80::addHidInput() / a real HID mouse, independent of this widget.
 */
class TIC80View : public tinymd::Widget<tinygpu::RGB565> {
 public:
  explicit TIC80View(TIC80& console) : console_(console) {}

  /// Whether this view currently owns the console's input/rendering.
  /// Starts false (draws/ticks nothing); set true once a cart is loaded.
  bool active = false;

  bool update(uint32_t /*nowMs*/) override {
    if (!active) return false;
    if (pendingRelease_) {
      setPointer(lastPoint_, false, pendingButton_);
      pendingRelease_ = false;
    }
    console_.tick();
    return true;  // a running cart redraws every frame, not just on change
  }

  void draw(tinygpu::ISurface<tinygpu::RGB565>& target) override {
    if (!active) return;
    console_.blitTo(target, bounds.x, bounds.y, bounds.w, bounds.h);
  }

  // Left click/drag tracks the finger; long-press (no real right mouse
  // button on a touch panel) stands in for a right click. A discrete tap
  // has no held-down phase, so it is one frame of "pressed" followed by
  // an automatic release on the next update(). A scroll wheel and
  // gamepad/keyboard input are unrelated to this widget - the former
  // reaches TIC80 only via a real HID mouse (see TIC80.cpp's
  // onHidEvent()), the latter via TIC80::addHidInput().
  bool onGesture(const tinygpu::GestureEvent& event) override {
    using tinygpu::GestureType;
    using tinygpu::GesturePhase;
    if (!active) return false;
    switch (event.type) {
      case GestureType::kDrag: {
        const bool pressed = event.phase != GesturePhase::kEnded;
        setPointer(event.point, pressed, TIC80MouseButton::kLeft);
        return true;
      }
      case GestureType::kTap:
      case GestureType::kDoubleTap:
        setPointer(event.point, true, TIC80MouseButton::kLeft);
        pendingRelease_ = true;
        pendingButton_ = TIC80MouseButton::kLeft;
        return true;
      case GestureType::kLongPress:
        setPointer(event.point, true, TIC80MouseButton::kRight);
        pendingRelease_ = true;
        pendingButton_ = TIC80MouseButton::kRight;
        return true;
      default:
        return false;
    }
  }

  // Any continuous move here should steer TIC-80's pointer, not scroll.
  bool isDraggable() const override { return true; }

 private:
  void setPointer(const tinygpu::Point& p, bool pressed, TIC80MouseButton button) {
    lastPoint_ = p;
    console_.setPointerFromView(static_cast<int32_t>(p.x) - bounds.x, static_cast<int32_t>(p.y) - bounds.y,
                                 bounds.w, bounds.h, pressed, button);
  }

  TIC80& console_;
  bool pendingRelease_ = false;
  TIC80MouseButton pendingButton_ = TIC80MouseButton::kLeft;
  tinygpu::Point lastPoint_;
};

}  // namespace tic80_arduino

// TIC80.h (included above) already brings tic80_arduino into the global
// namespace unless TIC80_NO_AUTO_NAMESPACE is defined - TIC80View comes
// along with it.
