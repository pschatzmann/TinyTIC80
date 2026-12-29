#pragma once
/**
 * @file TIC80.h
 * @brief Arduino adapter around the vendored TIC-80 fantasy console engine
 * (the flat set of files in this same src/ directory, regenerated from
 * upstream by tools/migrate_from_tic80.py).
 *
 * This file - and TIC80.cpp - is the only hand-written part of this
 * library; everything else in src/ is generated and gets overwritten each
 * time the migration script runs. TIC80 wires the engine's plain C API
 * (tic80_create/tic80_load/tic80_tick/tic80_sound, declared in tic80.h) to:
 *  - TinyGPU, by owning a tinygpu::LCDBoard (any board - this works with
 *    every board LCDBoards.h provides, not just the Hosyond one) and the
 *    240x136 framebuffer rendered into it, and pushing every frame to the
 *    board's display itself
 *  - arduino-audio-tools, by writing each tick's 16-bit stereo PCM samples
 *    straight into an already-begin()'d AudioStream (I2SStream,
 *    AudioBoardStream, ...)
 *  - TinyHID, by owning a thid::HIDBridge: add your input device(s) with
 *    addHidInput() and TIC80 maps each one's gamepad buttons/d-pad (or a
 *    few keyboard keys) onto its own TIC-80 gamepad slot (up to 4), and
 *    any device's mouse reports onto TIC-80's single shared mouse - which
 *    loop() also drives from the board's own touch panel, if it has one
 *
 * begin() also wires the cart's trace()/print() output and Lua runtime
 * errors to Serial (tic80.h's callback.trace/error/exit), so cart bugs
 * show up there instead of silently doing nothing.
 *
 * This means the sketch itself only needs to construct its board, audio
 * stream and input device(s), and call begin()/loadCart()/loop() - see
 * examples/demo.
 *
 * Known limitations of this port (see tools/migrate_from_tic80.py for why):
 *  - Only the Lua scripting engine is built in - a cart written in Moonscript,
 *    JS, Wren, etc. will fail to run.
 *  - Only plain binary .tic carts are supported - PNG-wrapped carts and the
 *    legacy CHUNK_CODE_ZIP cart format are not (png.c/zip.c are
 *    dependency-free stubs here, see migrate_from_tic80.py).
 *  - A cart's own fft()/vqt() Lua calls need enableCartFFT() first (off by
 *    default) - see that method's doc comment. setFFT() is separate: a way
 *    to get spectrum data to the sketch itself, not the cart.
 */
// Desktop filesystem compatibility shim: inject namespace fs { using FS = ... }
// and the File class so TIC80FS.h (and any sketch) can use fs::FS and File
// identically on ESP32 and desktop.  Must come before any template that uses
// those names, hence here rather than in TIC80Device.h.
#if defined(ESP32)
#  include <FS.h>
#elif defined(__linux__) || defined(__APPLE__) || defined(_WIN32)
#  include <DirectoryFS.h>
#  ifndef TIC80_DESKTOP_FS_SHIM
#    define TIC80_DESKTOP_FS_SHIM
     namespace fs { using FS = DirectoryFS; }
#  endif
#endif

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>

#include "AudioTools.h"
#include "TinyGPU.h"
#include "TinyGPU/Boards/LCDBoards.h"
// TinyHID.h must precede the core/HIDEvent.h subpath include below:
// Arduino only adds a library's src/ root to the include path once some
// header directly in that root (as opposed to one of its subfolders) has
// actually been resolved. TinyHID also auto-detects a plain Arduino-less
// desktop Linux build and pulls in a Linux evdev backend that would collide
// with the Arduino-Emulator's bit(b) macro, so -DARDUINO/-DIS_DESKTOP on the
// CMake target is required for desktop builds (see README).
#include "TinyHID.h"
#include "TinyHID/core/CallbackOutput.h"
#include "TinyHID/core/HIDBridge.h"
#include "TinyHID/core/HIDEvent.h"
#include "TinyHID/core/HIDInput.h"

#include "tic80/tic80.h"

namespace audio_tools {
class AudioFFTBase;  // optional - see TIC80::setFFT()
}

namespace tic80_arduino {

/// Which of TIC-80's three shared mouse buttons (mouse()'s own left/
/// middle/right fields) setPointerFromView() reports - see its doc
/// comment.
enum class TIC80MouseButton { kLeft, kMiddle, kRight };

/**
 * @brief Runs one TIC-80 cart on a TinyGPU board: owns the engine instance,
 * the on-screen framebuffer, and a TinyHID input bridge; feeds the cart
 * input, drains its video/audio output, and pushes the result to the
 * display - all from one loop() call.
 *
 * Usage (see examples/demo):
 * @code
 * LCDBoardESP32S3_2_8Display board;
 * audio_tools::AudioBoardStream audioOut(...);
 * BLEHIDInput bleIn;
 * TIC80 console;
 *
 * void setup() {
 *   board.begin();
 *   audioOut.begin(cfg);              // see begin()'s doc comment
 *   console.begin(board, audioOut);
 *   console.addHidInput(bleIn);
 *   console.loadCart(kDemoCart, kDemoCart_len);
 * }
 * void loop() { console.loop(); }
 * @endcode
 */
class TIC80 {
 public:
  TIC80() = default;
  ~TIC80();
  TIC80(const TIC80&) = delete;
  TIC80& operator=(const TIC80&) = delete;

  /// Creates the TIC-80 engine instance and the framebuffer rendered into
  /// `board` (sized to it; TIC-80's own 240x136 output fills it exactly
  /// per setScaleToFit() if that was called beforehand - 1:1 and centered
  /// otherwise). `board.begin()` must already have been called. `audioOut`
  /// must already be begin()'d for TIC80_SAMPLERATE (44100 Hz), 2 channels,
  /// 16 bits - e.g. `auto cfg = audioOut.defaultConfig(TX_MODE); cfg.sample_rate
  /// = TIC80_SAMPLERATE; cfg.channels = 2; cfg.bits_per_sample = 16;
  /// audioOut.begin(cfg);` before calling this. Returns false if either the
  /// engine or the framebuffer failed to allocate (the engine needs roughly
  /// 2-3 MB, so a board with PSRAM - selected as "PSRAM: Enabled/OPI" in the
  /// Arduino board menu for ESP32-S3 - is required; this is not optional,
  /// see README).
  bool begin(tinygpu::LCDBoard& board, audio_tools::AudioStream& audioOut);

  /// Call before begin() to make it stretch TIC-80's fixed 240x136 output
  /// to fill the board's panel exactly - no border on either axis, and
  /// each axis scaled independently (not uniformly), since the panel's
  /// aspect ratio is essentially never TIC-80's own 240:136; pixels are
  /// no longer square as a result. Without this, begin() instead renders
  /// 1:1 and centers the result, real borders and all. Has no effect once
  /// begin() has already run.
  void setScaleToFit(bool enable = true) { scaleToFit_ = enable; }

  /// Loads a plain binary .tic cart already in RAM (e.g. read from
  /// LittleFS/SD, or an embedded PROGMEM array copied to RAM first). See
  /// the class doc comment for format limitations. Returns false if
  /// begin() has not been called yet.
  bool loadCart(const uint8_t* cartData, size_t cartSize);

  // Filesystem methods (loadCartFromFile, savePersistentData,
  // loadPersistentData, chooseAndLoadCart) are in TIC80FS<FS_T> (see
  // TIC80FS.h) — a template subclass parameterised on the filesystem type,
  // so no <FS.h> dependency is needed here.

  /// Optional: every tick's synthesized audio (the same PCM sent to
  /// begin()'s audioOut) is also written into `fft` - an already begin()'d
  /// audio_tools::AudioFFTBase (AudioRealFFT, AudioKissFFT, ...; \#include
  /// its header yourself, this one does not). Read results the usual
  /// arduino-audio-tools way (fft->magnitude(bin), its AudioFFTConfig's
  /// callback, ...). Configure it for TIC80_SAMPLERATE, 2 channels, 16
  /// bits, same as audioOut. Does not feed the cart's own fft()/vqt() Lua
  /// API (see the class doc comment's known limitations) - this is a
  /// second, independent tap on the same audio, for the sketch itself to
  /// read. Pass nullptr to stop.
  void setFFT(audio_tools::AudioFFTBase* fft) { fft_ = fft; }

  /// Optional, off by default: makes a cart's own fft()/vqt() Lua calls
  /// (tic_api_fft/tic_api_vqt) return real data, computed from every
  /// tick's synthesized audio - independent of setFFT(), which is a
  /// separate tap for the sketch itself. Call once after begin(), before
  /// loadCart(); pass false to turn it back off.
  void enableCartFFT(bool enable = true);

  /// Sets a software gamepad button on player 1's pad — useful for on-screen
  /// gamepad widgets (see TIC80GamepadPanel in TIC80GamepadPanel.h).
  /// btn: 0=up 1=down 2=left 3=right 4=A 5=B 6=X 7=Y. Has no effect before
  /// begin(). The state persists until called again with pressed=false.
  void setButton(uint8_t btn, bool pressed);

  /// Registers an input device (BLEHIDInput, USBHIDInput, ...) with the
  /// TinyHID bridge TIC80 owns - call any time, before or after begin();
  /// internally just a thin wrapper over HIDBridge::addInput(). The
  /// returned index (0-3) is which TIC-80 gamepad slot
  /// (first/second/third/fourth, i.e. btn()/btnp() ids 0-7, 8-15, ...)
  /// this device's Gamepad/Keyboard events drive - a 5th+ device keeps
  /// driving the fourth slot alongside the 4th device. A gamepad maps its
  /// d-pad/hat and first 4 buttons; a keyboard maps its arrow keys + Z/X
  /// (TIC-80's own documented keyboard-as-gamepad scheme). Mouse events
  /// from any added device drive TIC-80's single shared mouse
  /// (mouse()/pmouse()).
  int addHidInput(thid::HIDInput& input);

  /// Runs exactly one TIC-80 frame: pumps the HID bridge, polls the
  /// board's touch panel (if any) as an additional mouse source,
  /// advances the cart's TIC()/BOOT() Lua callback with the resulting
  /// gamepad/mouse state, renders the resulting screen into the
  /// framebuffer begin() created, writes it to the board's display, and
  /// writes this frame's audio synchronously to the AudioStream passed
  /// to begin(). Paces itself to TIC-80's fixed 60 Hz tick rate (sleeping
  /// off whatever time this call didn't use) so cart timing (animation,
  /// music) stays correct regardless of how fast the rest of this is.
  /// Call this once per loop() iteration.
  void loop();

  /// Runs one TIC-80 engine/audio step - everything loop() does except
  /// polling the board's touch panel and rendering/pacing. For embedding
  /// this console in something that draws and paces frames itself (e.g.
  /// TIC80View, a TinyMaterialDesign widget - see TIC80MaterialView.h -
  /// sized and driven by Screen/App's own update loop instead of
  /// loop()'s board-sized framebuffer). Call setPointerFromView() first
  /// if mouse input matters to the cart - this does not poll anything on
  /// its own.
  void tick();

  /// Draws the current frame (see tick()) into `target`, stretched to
  /// exactly fill the w x h rectangle at (x, y) within it - independent
  /// per-axis, nearest-neighbor scaling, same as setScaleToFit() (see its
  /// doc comment) but regardless of that setting, which only affects
  /// loop()'s own board-sized framebuffer. Meant for a custom widget's
  /// own draw(), such as TIC80View's.
  void blitTo(tinygpu::ISurface<tinygpu::RGB565>& target, int32_t x, int32_t y, int32_t w, int32_t h);

  /// Feeds one absolute pointer sample already expressed in some other
  /// surface's own local pixel space (e.g. a widget's own gesture point
  /// minus its bounds' origin), scaled into TIC-80's 240x136 mouse space
  /// by `viewW` x `viewH` (that surface's/widget's own size - not
  /// necessarily the board's). `pressed` is `button`'s state for this and
  /// every subsequent tick() until called again for that same button -
  /// the other two buttons are left exactly as they were. A discrete tap
  /// (no held-down phase reported) should call this true then false on
  /// the very next frame, not leave it stuck down. Unlike pollTouch()
  /// (which loop() calls automatically, left button only, against the
  /// whole board), nothing calls this on its own - a widget's own
  /// onGesture() must.
  void setPointerFromView(int32_t viewX, int32_t viewY, int32_t viewW, int32_t viewH, bool pressed,
                           TIC80MouseButton button = TIC80MouseButton::kLeft);

  /// Adds `notches` (positive or negative) to the mouse wheel TIC-80 sees
  /// on its next tick() - e.g. from a widget's own scroll/pan gesture.
  /// Same accumulate-until-consumed behavior as the wheel delta a raw HID
  /// mouse reports (see onHidEvent()); tickAndRender() zeroes it again
  /// once read.
  void setScroll(int32_t notches);

  /// The underlying engine handle (tic80.h), for anything this wrapper
  /// does not expose directly. Null before begin().
  tic80* handle() { return console_; }

  /// The framebuffer begin() created (sized to the board, with TIC-80's
  /// screen centered in it at the offsets loop() uses). Null before
  /// begin().
  tinygpu::FrameBuffer<tinygpu::RGB565>* framebuffer() { return framebuffer_; }

  /// How many of TIC-80's four gamepad slots addHidInput() routes devices
  /// across (first/second/third/fourth); a 5th+ device shares the last one.
  static constexpr int kMaxGamepads = 4;

  /// Most .tic files chooseAndLoadCart() will list from one directory.
  static constexpr int kMaxCartListEntries = 24;

 protected:
  /// Relative-mouse deltas accumulate between ticks (consumed and zeroed
  /// each tickAndRender()); absolute position/buttons/wheel are held as
  /// last-known state, same as the gamepad bits.
  struct MouseState {
    bool absolute = false;
    int32_t x = 0;
    int32_t y = 0;
    int32_t dxAccum = 0;
    int32_t dyAccum = 0;
    int32_t wheelAccum = 0;
    bool left = false;
    bool middle = false;
    bool right = false;
  };

  void pollTouch();
  void paceFrame();

  tic80* console_ = nullptr;
  tinygpu::LCDBoard* board_ = nullptr;
  tinygpu::FrameBuffer<tinygpu::RGB565>* framebuffer_ = nullptr;
  int offsetX_ = 0;
  int offsetY_ = 0;
  int scaledWidth_ = TIC80_WIDTH;
  int scaledHeight_ = TIC80_HEIGHT;
  bool scaleToFit_ = false;
  audio_tools::AudioStream* audioOut_ = nullptr;
  audio_tools::AudioFFTBase* fft_ = nullptr;
  bool cartFFTEnabled_ = false;
  thid::HIDBridge bridge_;
  thid::CallbackOutput hidOutput_;
  tic80_gamepads gamepads_{};
  MouseState mouse_;
  uint32_t lastFrameMicros_ = 0;

 private:
  static void hidTrampoline(const thid::HIDEvent& event, void* ctx);
  void onHidEvent(const thid::HIDEvent& event);
  tic80_gamepad& gamepadForSource(uint8_t source);
  void tickAndRender();
};

}  // namespace tic80_arduino

// Every sketch that includes this header wants its TIC80/DesktopKeyboardHIDInput
// etc. unqualified - same convention TinyGPU.h/TinyMaterialDesign.h use for
// their own namespaces - so this is automatic; define TIC80_NO_AUTO_NAMESPACE
// before including this header to opt out (e.g. if tic80_arduino's names
// collide with something else already in scope).
#ifndef TIC80_NO_AUTO_NAMESPACE
using namespace tic80_arduino;
#endif
