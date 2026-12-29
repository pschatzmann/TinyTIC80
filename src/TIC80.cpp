#include "TIC80.h"

// Only for tic_mem/tic_ram/tic_persistent's layout, so
// savePersistentData()/loadPersistentData() can reach pmem()'s backing
// store directly - tic80.h (the engine's public API, included via TIC80.h)
// has no accessor for it. tic80_create() actually returns the address of
// tic_mem::product (see tic.c), and product is tic_mem's first member (see
// api.h), so a tic80* is always safely castable to tic_mem*.
#include "tic80/api.h"

// Only needed for setFFT()'s fft_->write() call below - AudioFFTBase
// itself (the abstract base every concrete FFT driver derives from) is
// lightweight, pulling in no particular backend.
#include "AudioTools/FFT/AudioFFT.h"

#include "tic80/fft.h"

using namespace thid;
using namespace tinygpu;

namespace tic80_arduino {

namespace {

// Standard USB HID (usage page 0x07) keycodes for the arrow keys and Z/X -
// TIC-80's own documented keyboard-as-gamepad fallback scheme (see
// https://github.com/nesbox/TIC-80/wiki/Input), used here so a plain USB/BLE
// keyboard works out of the box with no cart-side input remapping needed.
constexpr uint8_t kKeyRight = 0x4F;
constexpr uint8_t kKeyLeft = 0x50;
constexpr uint8_t kKeyDown = 0x51;
constexpr uint8_t kKeyUp = 0x52;
constexpr uint8_t kKeyZ = 0x1D;
constexpr uint8_t kKeyX = 0x1B;

bool keyHeld(const KeyboardData& kb, uint8_t usage) {
  for (uint8_t k : kb.keys) {
    if (k == usage) return true;
  }
  return false;
}

uint64_t counterCallback(void*) { return (uint64_t)micros(); }
uint64_t freqCallback(void*) { return 1000000ULL; }

// Forwarded from tic80.h's callback.trace/error/exit (see tic.c's onTrace/
// onError/onExit) - without these, a cart's trace()/print() calls and Lua
// runtime errors are silently dropped.
void traceCallback(const char* text, uint8_t /*color*/) { Serial.printf("[TIC-80] %s\n", text ? text : ""); }
void errorCallback(const char* info) { Serial.printf("[TIC-80 error] %s\n", info ? info : ""); }
void exitCallback() { Serial.println("[TIC-80] cart called exit()"); }

}  // namespace

TIC80::~TIC80() {
  if (console_) tic80_delete(console_);
  delete framebuffer_;
}

bool TIC80::begin(LCDBoard& board, audio_tools::AudioStream& audioOut) {
  board_ = &board;
  audioOut_ = &audioOut;

  framebuffer_ = new tinygpu::FrameBuffer<tinygpu::RGB565>(board.width(), board.height(),
                                                            tinygpu::FontRGB565);
  if (!framebuffer_ || !framebuffer_->begin()) {
    delete framebuffer_;
    framebuffer_ = nullptr;
    return false;
  }
  framebuffer_->clear(tinygpu::RGB565(0, 0, 0));
  // setScaleToFit(): stretches TIC-80's fixed 240x136 output to exactly
  // fill the board's panel on both axes (independently - see its doc
  // comment), so there is no border left to center. Otherwise, 1:1 and
  // centered, same as ever. If the panel is smaller than 240x136 in
  // either dimension the offset floors at 0 (cropped, not negative).
  scaledWidth_ = scaleToFit_ ? (int)board.width() : TIC80_WIDTH;
  scaledHeight_ = scaleToFit_ ? (int)board.height() : TIC80_HEIGHT;
  offsetX_ = ((int)board.width() - scaledWidth_) / 2;
  if (offsetX_ < 0) offsetX_ = 0;
  offsetY_ = ((int)board.height() - scaledHeight_) / 2;
  if (offsetY_ < 0) offsetY_ = 0;

  // ARGB8888: the format blit() reads (see the class doc comment on blit()
  // for the exact byte layout tools.c's tic_tool_palette_blit() produces).
  console_ = tic80_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_ARGB8888);
  if (!console_) return false;
  console_->callback.trace = traceCallback;
  console_->callback.error = errorCallback;
  console_->callback.exit = exitCallback;

  hidOutput_.setCallback(&TIC80::hidTrampoline, this);
  bridge_.addOutput(hidOutput_);
  return bridge_.begin();
}

int TIC80::addHidInput(HIDInput& input) { return bridge_.addInput(input); }

bool TIC80::loadCart(const uint8_t* cartData, size_t cartSize) {
  if (!console_) return false;
  tic80_load(console_, const_cast<uint8_t*>(cartData), (int32_t)cartSize);
  return true;
}

void TIC80::loop() {
  bridge_.loop();
  if (!console_ || !framebuffer_ || !board_) return;
  pollTouch();
  tick();
  blitTo(*framebuffer_, offsetX_, offsetY_, scaledWidth_, scaledHeight_);
  board_->display().writeData(*framebuffer_);
  paceFrame();
}

void TIC80::tick() { tickAndRender(); }

void TIC80::setButton(uint8_t btn, bool pressed) {
  auto& pad = gamepads_.first;
  // Named fields handle endianness — no processor-specific bit manipulation.
  switch (btn) {
    case 0: pad.up    = pressed; break;
    case 1: pad.down  = pressed; break;
    case 2: pad.left  = pressed; break;
    case 3: pad.right = pressed; break;
    case 4: pad.a     = pressed; break;
    case 5: pad.b     = pressed; break;
    case 6: pad.x     = pressed; break;
    case 7: pad.y     = pressed; break;
  }
}

void TIC80::setPointerFromView(int32_t viewX, int32_t viewY, int32_t viewW, int32_t viewH, bool pressed,
                                TIC80MouseButton button) {
  mouse_.absolute = true;
  switch (button) {
    case TIC80MouseButton::kLeft:
      mouse_.left = pressed;
      break;
    case TIC80MouseButton::kMiddle:
      mouse_.middle = pressed;
      break;
    case TIC80MouseButton::kRight:
      mouse_.right = pressed;
      break;
  }
  mouse_.x = constrain((viewX * TIC80_WIDTH) / (viewW > 0 ? viewW : 1), 0, TIC80_WIDTH - 1);
  mouse_.y = constrain((viewY * TIC80_HEIGHT) / (viewH > 0 ? viewH : 1), 0, TIC80_HEIGHT - 1);
}

void TIC80::setScroll(int32_t notches) { mouse_.wheelAccum += notches; }

void TIC80::pollTouch() {
  tinygpu::TouchDriver* touch = board_->touch();
  if (!touch) return;
  tinygpu::Point p;
  if (touch->isTouched() && touch->getPoint(p)) {
    // Touch coordinates are in the board's own panel space; map into
    // TIC-80's 240x136 screen space the same way blitTo() does the
    // reverse (subtract the offset, then let setPointerFromView() undo
    // each axis's own scale).
    setPointerFromView((int32_t)p.x - offsetX_, (int32_t)p.y - offsetY_, scaledWidth_, scaledHeight_, true);
  } else {
    mouse_.left = false;
  }
}

void TIC80::paceFrame() {
  // TIC-80 assumes each tic80_tick() call is exactly one 60 Hz frame (see
  // tic_core_create() sizing samples.count off TIC80_FRAMERATE) - nothing
  // in the engine itself paces to real time. In practice the blocking
  // AudioStream::write() above often does that incidentally, but only
  // while audio is actually flowing; this makes it explicit and correct
  // even with no audio, so cart animation/music timing doesn't drift.
  constexpr uint32_t kFrameIntervalUs = 1000000UL / TIC80_FRAMERATE;
  uint32_t now = micros();
  if (lastFrameMicros_ != 0) {
    uint32_t elapsed = now - lastFrameMicros_;  // wraps correctly (unsigned)
    if (elapsed < kFrameIntervalUs) {
      delayMicroseconds(kFrameIntervalUs - elapsed);
      now = micros();
    }
  }
  lastFrameMicros_ = now;
}

void TIC80::tickAndRender() {
  tic80_input input = {0};
  input.gamepads = gamepads_;

  input.mouse.left = mouse_.left;
  input.mouse.middle = mouse_.middle;
  input.mouse.right = mouse_.right;
  // s16:6 bitfields (see tic80.h's tic80_mouse) - one wheel notch per unit.
  input.mouse.scrolly = (int16_t)constrain(mouse_.wheelAccum, -32, 31);
  mouse_.wheelAccum = 0;
  if (mouse_.absolute) {
    input.mouse.relative = 0;
    input.mouse.x = (uint8_t)constrain(mouse_.x, 0, TIC80_WIDTH - 1);
    input.mouse.y = (uint8_t)constrain(mouse_.y, 0, TIC80_HEIGHT - 1);
  } else {
    input.mouse.relative = 1;
    input.mouse.rx = (int8_t)constrain(mouse_.dxAccum, -127, 127);
    input.mouse.ry = (int8_t)constrain(mouse_.dyAccum, -127, 127);
    mouse_.dxAccum = 0;
    mouse_.dyAccum = 0;
  }

  tic80_tick(console_, input, counterCallback, freqCallback);
  tic80_sound(console_);

  if (console_->samples.buffer && console_->samples.count > 0) {
    const size_t bytes = (size_t)console_->samples.count * sizeof(TIC80_SAMPLETYPE);
    if (audioOut_) {
      audioOut_->write(reinterpret_cast<const uint8_t*>(console_->samples.buffer), bytes);
    }
    if (fft_) {
      fft_->write(reinterpret_cast<const uint8_t*>(console_->samples.buffer), bytes);
    }
    if (cartFFTEnabled_) {
      const int frames = (int)(console_->samples.count / TIC80_SAMPLE_CHANNELS);
      const int n = frames > 2048 ? 2048 : frames;
      static float monoBuf[2048];
      const TIC80_SAMPLETYPE* pcm = console_->samples.buffer;
      for (int i = 0; i < n; i++) {
        monoBuf[i] = ((float)pcm[i * TIC80_SAMPLE_CHANNELS] + (float)pcm[i * TIC80_SAMPLE_CHANNELS + 1]) /
                     2.0f / 32768.0f;
      }
      FFT_PushSamples(monoBuf, n);
    }
  }
}

void TIC80::enableCartFFT(bool enable) {
  if (enable == cartFFTEnabled_) return;
  if (enable) {
    FFT_Open(false, nullptr);
  } else {
    FFT_Close();
  }
  cartFFTEnabled_ = enable;
}

void TIC80::blitTo(tinygpu::ISurface<tinygpu::RGB565>& target, int32_t x, int32_t y, int32_t w, int32_t h) {
  if (!console_->screen || w <= 0 || h <= 0) return;
  // console_->screen is TIC80_WIDTH x TIC80_HEIGHT, ARGB8888 (see
  // tools.c's tic_tool_palette_blit): each pixel is 4 bytes in memory, in
  // [A, R, G, B] order - reading them as individual bytes (rather than one
  // 32-bit word with shifts) sidesteps any host-endianness question.
  const uint8_t* px = reinterpret_cast<const uint8_t*>(console_->screen);
  // Destination-driven (not source-driven): each of the w x h output
  // pixels samples its own nearest source pixel, so this also handles a
  // non-integer w:TIC80_WIDTH or h:TIC80_HEIGHT ratio (e.g. a 320-wide
  // target showing 240 source columns is a 4:3 ratio, not a whole number)
  // without the uneven block sizes naive integer rounding would
  // otherwise leave as gaps or overlaps.
  for (int32_t dy = 0; dy < h; dy++) {
    const int sy = (int)((dy * TIC80_HEIGHT) / h);
    for (int32_t dx = 0; dx < w; dx++) {
      const int sx = (int)((dx * TIC80_WIDTH) / w);
      const uint8_t* p = px + (static_cast<size_t>(sy) * TIC80_WIDTH + sx) * 4;
      target.setPixel(x + dx, y + dy, RGB565::fromRGB(p[1], p[2], p[3]));
    }
  }
}

void TIC80::hidTrampoline(const HIDEvent& event, void* ctx) {
  static_cast<TIC80*>(ctx)->onHidEvent(event);
}

tic80_gamepad& TIC80::gamepadForSource(uint8_t source) {
  switch (source < kMaxGamepads ? source : kMaxGamepads - 1) {
    case 1: return gamepads_.second;
    case 2: return gamepads_.third;
    case 3: return gamepads_.fourth;
    default: return gamepads_.first;
  }
}

void TIC80::onHidEvent(const HIDEvent& event) {
  // event.source is the index addHidInput() returned for this device - each
  // device drives its own TIC-80 gamepad slot (first/second/third/fourth).
  tic80_gamepad& pad = gamepadForSource(event.source);

  switch (event.type) {
    case EventType::Gamepad: {
      const GamepadData& g = event.gamepad;
      pad.up = (g.hat == 7 || g.hat == 0 || g.hat == 1) || g.axes[1] < -16000;
      pad.down = (g.hat == 3 || g.hat == 4 || g.hat == 5) || g.axes[1] > 16000;
      pad.left = (g.hat == 5 || g.hat == 6 || g.hat == 7) || g.axes[0] < -16000;
      pad.right = (g.hat == 1 || g.hat == 2 || g.hat == 3) || g.axes[0] > 16000;
      pad.a = (g.buttons & 0x01) != 0;
      pad.b = (g.buttons & 0x02) != 0;
      pad.x = (g.buttons & 0x04) != 0;
      pad.y = (g.buttons & 0x08) != 0;
      break;
    }
    case EventType::Keyboard: {
      const KeyboardData& kb = event.keyboard;
      pad.up = keyHeld(kb, kKeyUp);
      pad.down = keyHeld(kb, kKeyDown);
      pad.left = keyHeld(kb, kKeyLeft);
      pad.right = keyHeld(kb, kKeyRight);
      pad.a = keyHeld(kb, kKeyZ);
      pad.b = keyHeld(kb, kKeyX);
      break;
    }
    case EventType::Mouse: {
      // TIC-80 only has one mouse, shared by every device that reports one.
      const MouseData& m = event.mouse;
      mouse_.left = (m.buttons & MouseButton::ButtonLeft) != 0;
      mouse_.right = (m.buttons & MouseButton::ButtonRight) != 0;
      mouse_.middle = (m.buttons & MouseButton::ButtonMiddle) != 0;
      mouse_.wheelAccum += m.wheel;
      if (m.absolute) {
        // HID absolute pointers (e.g. a touchscreen digitizer) report
        // 0..32767 over the device's own surface - map that onto TIC-80's
        // fixed 240x136 screen space.
        mouse_.absolute = true;
        mouse_.x = (int32_t)((int32_t)m.x * TIC80_WIDTH / 32768);
        mouse_.y = (int32_t)((int32_t)m.y * TIC80_HEIGHT / 32768);
      } else {
        mouse_.absolute = false;
        mouse_.dxAccum += m.x;
        mouse_.dyAccum += m.y;
      }
      break;
    }
    case EventType::DeviceRemoved:
    case EventType::ReleaseAll:
      // Only this device's own gamepad slot - mouse_ is shared across every
      // device, so there's no single source to attribute it to here.
      pad = {};
      break;
    default:
      break;
  }
}

}  // namespace tic80_arduino
