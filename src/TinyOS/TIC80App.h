#pragma once
/**
 * @file TIC80App.h
 * @brief TinyTIC80 as a TinyOS app: runs TIC-80 carts from the Files browser
 * or from the home screen (last cart). Include after <TinyOS.h>:
 *
 *   \#include \<TinyOS.h\>
 *   \#include \<TinyOS/TIC80App.h\>
 *
 *   TIC80App::install(os, audioOut);    // once, in setup()
 *
 * Files opens .tic carts directly; the home-screen tile re-opens the last
 * one. The cart runs immersive (no status/nav bars) so TIC-80's fixed
 * 240x136 output uses the full screen; swipe up from the bottom edge goes
 * home and swipe right from the left edge goes back (TinyOS edge gestures).
 * Needs TinyOS, TinyTIC80 and arduino-audio-tools.
 */
#include <memory>
#include <string>
#include <vector>

#include "TIC80.h"
#include "TIC80MaterialView.h"
#include "TinyOS/Core/Application.h"
#include "TinyOS/Core/TinyOS.h"
#include "TinyOS/UI/Icons.h"

namespace tinyos {

/**
 * @brief TinyOS app that runs a TIC-80 cart in the app's viewport.
 *
 * TIC80View is added as a fixed widget covering the full app area, so the
 * OS's own gesture pipeline drives TIC-80's pointer/touch input (left click,
 * drag, long-press = right click). The cart is loaded from the path in the
 * opening Intent (kActionView) or from the last-opened path remembered in
 * Settings (kActionMain).
 */
class TIC80App : public Application {
 public:
  static constexpr const char* kName = "TIC-80";
  static constexpr const char* kExtensions = ".tic";

  /// Registers the app. `out` must already be begin()'d for 44100 Hz,
  /// 2 channels, 16-bit (see TIC80.h). Call once per TinyOS in setup().
  static AppInfo& install(TinyOS& os, audio_tools::AudioStream& out,
                          const char* name = kName) {
    audioOut_ = &out;
    return os.registerApp(name, icons::play, []() -> Application* { return new TIC80App(); })
        .setFileTypes(kExtensions)
        .setImmersive();
  }

  bool begin(AppContext& context, const Intent& intent) override {
    context_ = &context;
    if (!audioOut_) return false;

    // Which cart to load?
    if (intent.isView() && !intent.path.empty()) {
      cartPath_ = intent.path;
    } else {
      cartPath_ = context.lastDocument();
    }

    // Init the engine against the viewport board.
    console_.setScaleToFit(true);
    if (!console_.begin(context.board(), *audioOut_)) return false;

    // Build the TinyMaterialDesign app that owns the framebuffer and display
    // write, with TIC80View as the sole fixed widget.
    app_.reset(new tinymd::App<RGB>(context.board(), context.theme()));
    app_->begin();
    view_ = std::make_unique<TIC80View>(console_);
    view_->bounds = tinymd::Bounds(0, 0,
                                    static_cast<int32_t>(context.board().width()),
                                    static_cast<int32_t>(context.board().height()));
    app_->screen().addFixedWidget(*view_);

    // Load the cart.
    if (!cartPath_.empty()) {
      if (!loadCart(cartPath_)) cartPath_.clear();
    }
    view_->active = !cartPath_.empty();
    app_->screen().invalidate();
    return true;
  }

  void update() override {
    if (app_) app_->update();
  }

  bool onBack() override {
    // Let TinyOS close the app (saves state via saveState() first).
    return false;
  }

  void saveState(Intent& intent) override {
    if (!cartPath_.empty()) {
      intent.path = cartPath_;
      context_->rememberDocument(cartPath_);
    }
  }

  void end() override {
    view_.reset();
    app_.reset();
  }

 private:
  static audio_tools::AudioStream* audioOut_;

  AppContext* context_ = nullptr;
  TIC80 console_;
  std::unique_ptr<tinymd::App<RGB>> app_;
  std::unique_ptr<TIC80View> view_;
  std::string cartPath_;

  bool loadCart(const std::string& path) {
    if (!context_->fileSystem()) return false;
    auto fh = context_->fileSystem()->open(path);
    if (!fh) return false;
    const uint32_t size = fh->size();
    if (size == 0 || size > 512 * 1024) return false;  // TIC-80 carts are small
    std::vector<uint8_t> buf(size);
    fh->read(buf.data(), size);
    return console_.loadCart(buf.data(), buf.size());
  }
};

inline audio_tools::AudioStream* TIC80App::audioOut_ = nullptr;

}  // namespace tinyos
