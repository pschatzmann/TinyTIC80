#pragma once
/**
 * @file TIC80MenuApp.h
 * @brief Ready-made TinyMaterialDesign chrome for TinyTIC80. The sketch adds
 * menu items before begin() — built-in helpers or fully custom ones — and the
 * library builds the AppBar, Menu, FileDialog and About dialog automatically.
 *
 * Requires TinyMaterialDesign (https://github.com/pschatzmann/TinyMaterialDesign).
 * Defined only when that library is present.
 *
 * Usage:
 * @code
 *   #define TIC80_BOARD TINYGPU_BOARD_HOSYOND_ESP32S3_28
 *   #include "TIC80.h"
 *   #include "TIC80Device.h"
 *   #include "TIC80DefaultInput.h"
 *   #include "TIC80MenuApp.h"
 *   #include <LittleFS.h>
 *
 *   TIC80DefaultDevice device;
 *   TIC80DefaultInput  in;
 *   TIC80MenuApp       app(device, in, LittleFS);
 *
 *   void setup() {
 *     app.addOpenMenuItem();
 *     app.addMenuItem("Settings", []() { openSettings(); });
 *     app.addAboutMenuItem();
 *     app.addExitMenuItem();
 *
 *     device.begin();
 *     LittleFS.begin();
 *     app.begin();
 *   }
 *   void loop() { app.update(); }
 * @endcode
 *
 * addOpenMenuItem  — opens a FileDialog for .tic files in cartFS
 * addAboutMenuItem — shows a Dialog with configurable text
 * addExitMenuItem  — calls device.shutdown() (deep sleep / std::exit)
 * addMenuItem      — any label + std::function<void()> callback
 *
 * All items are added before begin(); the order in the menu matches the
 * order of the addXxx() calls.
 */

#include <TinyMaterialDesign.h>
#include "../TIC80FS.h"
#include "TIC80MaterialView.h"
#include "../TIC80Device.h"
#include "../tic80-input/TIC80TouchInput.h"
#include "TIC80GamepadPanel.h"

namespace tic80_arduino {

/**
 * @brief Material Design app shell for TinyTIC80. Add menu items in setup()
 * before begin(), then call update() from loop().
 */
class TIC80MenuApp {
 public:
  static constexpr int32_t kBarHeight  = 48;
  static constexpr int32_t kItemHeight = 44;

  /**
   * @param device  started hardware device (call device.begin() before begin())
   * @param input   HID input forwarded to the TIC-80 console
   * @param cartFS  filesystem the FileDialog browses for .tic files
   * @param title   app bar title shown in the AppBar (default "TinyTIC80")
   */
  TIC80MenuApp(TIC80Device& device, thid::HIDInput& input,
               fs::FS& cartFS, const char* title = "TinyTIC80")
      : device_(device), input_(input), cartFS_(cartFS), title_(title),
        app_(device.board()) {}

  ~TIC80MenuApp() {
    delete appBar_;
    delete menuBtn_;
    delete menu_;
    delete aboutDialog_;
    delete aboutOk_;
    delete hint_;
    delete gamepadPanel_;
    for (auto* li : listItems_) delete li;
    for (auto* btn : faceButtons_) delete btn;
  }

  // ---- menu item registration (call before begin()) -------------------------

  /// Add a fully custom menu item.
  void addMenuItem(const char* label, std::function<void()> action) {
    items_.push_back({label, std::move(action)});
  }

  /// Add the built-in "Open" item — opens a FileDialog to browse cartFS for
  /// .tic files. Selecting a file loads it into the console.
  void addOpenMenuItem(const char* label = "Open") {
    addMenuItem(label, [this]() { openFileDialog_(); });
  }

  /// Add the built-in "About" item — shows a dialog with @p text.
  void addAboutMenuItem(const char* label = "About",
                        const char* text = kDefaultAboutText_) {
    aboutText_ = text;
    addMenuItem(label, [this]() { app_.screen().presentDialog(*aboutDialog_); });
  }

  /// Add the built-in "Exit" item — dismisses the menu then calls
  /// device.shutdown() (deep sleep on ESP32, std::exit(0) on desktop).
  void addExitMenuItem(const char* label = "Exit") {
    addMenuItem(label, [this]() {
      app_.screen().dismissDialog();
      device_.shutdown();
    });
  }

  /// Register a TIC80TouchInput for swipe → d-pad and add A / B / X / Y
  /// tap buttons on the right side of the app bar.  Call before begin().
  /// The touchInput is registered with the console automatically when the
  /// first cart is loaded.
  void addFaceButtons(TIC80TouchInput& touchInput) {
    touchInput_ = &touchInput;
  }

  /// Reserve a software gamepad strip at the bottom of the screen and add
  /// a TIC80GamepadPanel (d-pad + A/B + START) wired to the console.
  /// Call before begin().  @p height is the strip height in pixels (default 80).
  void addGamepadPanel(int32_t height = 80) { gamepadHeight_ = height; }

  // ---- lifecycle ------------------------------------------------------------

  /// Builds the Material Design UI from the registered menu items and starts
  /// TinyMaterialDesign's render loop.  Call device.begin() and any filesystem
  /// begin() before this.
  bool begin() {
    app_.begin();

    const int32_t w = static_cast<int32_t>(app_.width());
    const int32_t h = static_cast<int32_t>(app_.height());
    const int32_t n = static_cast<int32_t>(items_.size());

    // AppBar + hamburger button
    appBar_  = new tinymd::AppBar<RGB565>(tinymd::Bounds(0, 0, w, kBarHeight), title_);
    menuBtn_ = new tinymd::IconButton<RGB565>(appBar_->leadingRect(),
                                              tinymd::drawMenu<RGB565>);
    appBar_->leading = menuBtn_;
    menuBtn_->onClick = [this]() { app_.screen().presentDialog(*menu_); };

    // TIC-80 view: everything below the app bar, leaving room for the gamepad.
    consoleView_.bounds = tinymd::Bounds(0, kBarHeight, w,
                                         h - kBarHeight - gamepadHeight_);

    // Menu sized for n items.
    menu_ = new tinymd::Menu<RGB565>(
        tinymd::Bounds(8, kBarHeight + 8, 160, n * kItemHeight));
    for (int32_t i = 0; i < n; ++i) {
      auto* li = new tinymd::ListItem<RGB565>(menu_->itemRect(i),
                                              items_[i].label.c_str());
      li->onClick = items_[i].action;
      menu_->addItem(*li);
      listItems_.push_back(li);
    }
    menu_->onOutsideTap = [this]() { app_.screen().dismissDialog(); };

    // FileDialog
    fileDialog_.listDirectory = [this](const std::string& dir) {
      return listDir_(dir);
    };
    fileDialog_.onSelect = [this](const std::string& path) { playCart_(path); };
    fileDialog_.onCancel = [this]() { app_.screen().dismissDialog(); };

    // About dialog (created only if addAboutMenuItem() was called)
    if (aboutText_) {
      aboutDialog_ = new tinymd::Dialog<RGB565>(
          tinymd::Bounds(20, (h - 180) / 2, w - 40, 180), title_, aboutText_);
      aboutOk_ = new tinymd::Button<RGB565>(aboutDialog_->actionRect(0, 1), "OK");
      aboutOk_->onClick = [this]() { app_.screen().dismissDialog(); };
      aboutDialog_->addAction(*aboutOk_);
    }

    // Hint label shown before any cart is loaded.
    hint_ = new tinymd::Label<RGB565>(consoleView_.bounds, "",
                                       tinymd::TypographyRole::kBody,
                                       tinymd::TextAlign::kCenter);
    hint_->setText("Use the menu to open a .tic cart");

    app_.screen().addWidget(*hint_);
    app_.screen().addFixedWidget(consoleView_);  // above hint once active

    if (gamepadHeight_ > 0) {
      gamepadPanel_ = new TIC80GamepadPanel<RGB565>(console_);
      gamepadPanel_->begin(tinymd::Bounds(0, h - gamepadHeight_, w, gamepadHeight_));
      gamepadPanel_->addTo(app_.screen());
    }

    app_.screen().addFixedWidget(*appBar_);       // always on top

    // Face buttons (A / B / X / Y) on the right side of the app bar.
    // Added AFTER the appBar so they are drawn on top of it.
    // Created only when addFaceButtons() was called before begin().
    if (touchInput_) {
      constexpr int32_t kBtnW = 40;
      constexpr int32_t kBtnH = 40;
      const int32_t kBtnY = (kBarHeight - kBtnH) / 2;
      struct { const char* label; uint32_t mask; } kFaceButtons[] = {
        {"A", 0x01}, {"B", 0x02}, {"X", 0x04}, {"Y", 0x08}
      };
      for (int i = 0; i < 4; ++i) {
        int32_t bx = w - (4 - i) * (kBtnW + 4);
        auto* btn = new tinymd::Button<RGB565>(
            tinymd::Bounds(bx, kBtnY, kBtnW, kBtnH), kFaceButtons[i].label);
        uint32_t mask = kFaceButtons[i].mask;
        btn->onClick = [this, mask]() { touchInput_->tapFaceButton(mask); };
        faceButtons_.push_back(btn);
        app_.screen().addFixedWidget(*btn);
      }
    }

    return true;
  }

  void update() { app_.update(); }

 private:
  // TIC-80 gamepad: btn(0)=Up btn(1)=Down btn(2)=Left btn(3)=Right
  //                 btn(4)=A  btn(5)=B  btn(6)=X  btn(7)=Y
  // Default keyboard mapping: arrows=d-pad  Z=A  X=B  A=X  S=Y
  static constexpr const char* kDefaultAboutText_ =
      "Touch: tap = left click  |  long-press = right click  |  drag = mouse.\n"
      "Keyboard: arrow keys = d-pad  |  Z / X / A / S = face buttons.\n"
      "Gamepad: d-pad + face buttons (most carts only use A and B).";

  struct Item { std::string label; std::function<void()> action; };

  TIC80Device&     device_;
  thid::HIDInput&  input_;
  fs::FS&          cartFS_;
  const char*      title_;
  const char*      aboutText_ = nullptr;  // set by addAboutMenuItem()

  tinymd::App<RGB565>         app_;
  TIC80FS<fs::FS>             console_;
  TIC80View                   consoleView_{console_};
  bool                        consoleStarted_ = false;

  TIC80TouchInput*             touchInput_   = nullptr;  // set by addFaceButtons()
  int32_t                      gamepadHeight_ = 0;       // set by addGamepadPanel()
  TIC80GamepadPanel<RGB565>*   gamepadPanel_  = nullptr; // heap, owned by this

  std::vector<Item>                        items_;
  std::vector<tinymd::ListItem<RGB565>*>   listItems_;   // heap, owned by this
  std::vector<tinymd::Button<RGB565>*>     faceButtons_; // A/B/X/Y bar buttons

  // Heap-allocated in begin() (bounds depend on runtime screen size / item count):
  tinymd::AppBar<RGB565>*      appBar_      = nullptr;
  tinymd::IconButton<RGB565>*  menuBtn_     = nullptr;
  tinymd::Menu<RGB565>*        menu_        = nullptr;
  tinymd::Dialog<RGB565>*      aboutDialog_ = nullptr;
  tinymd::Button<RGB565>*      aboutOk_     = nullptr;
  tinymd::Label<RGB565>*       hint_        = nullptr;

  // Default-constructible; configured in begin():
  tinymd::FileDialog<RGB565>   fileDialog_;

  // --- helpers ---------------------------------------------------------------

  std::vector<tinymd::FileEntry> listDir_(const std::string& dir) {
    std::vector<tinymd::FileEntry> entries;
    File root = cartFS_.open(dir.c_str());
    if (!root || !root.isDirectory()) return entries;
    for (File f = root.openNextFile(); f; f = root.openNextFile()) {
      const char* name = f.name();
      const char* slash = strrchr(name, '/');
      entries.push_back({slash ? slash + 1 : name, f.isDirectory()});
      f.close();
    }
    root.close();
    return entries;
  }

  void openFileDialog_() {
    fileDialog_.setTheme(app_.theme());
    fileDialog_.open(
        tinymd::Bounds(8, kBarHeight + 8,
                       static_cast<int32_t>(app_.width()) - 16,
                       static_cast<int32_t>(app_.height()) - kBarHeight - 16),
        "Open cart", "/", ".tic");
    app_.screen().presentDialog(fileDialog_.panel());
  }

  void playCart_(const std::string& path) {
    app_.screen().dismissDialog();
    File f = cartFS_.open(path.c_str(), "r");
    if (!f) { Serial.println(("Cannot open: " + path).c_str()); return; }
    std::vector<uint8_t> data(f.size());
    f.read(data.data(), data.size());
    f.close();

    if (!consoleStarted_) {
      consoleStarted_ = true;
      auto* out = device_.audio();
      if (!out || !console_.begin(device_.board(), *out)) {
        Serial.println("TIC80::begin() failed - enable PSRAM");
        consoleStarted_ = false;
        return;
      }
      console_.addHidInput(input_);
      if (touchInput_) console_.addHidInput(*touchInput_);
    }
    console_.loadCart(data.data(), data.size());
    consoleView_.active = true;
  }
};

}  // namespace tic80_arduino

#ifndef TIC80_NO_AUTO_NAMESPACE
using tic80_arduino::TIC80MenuApp;
#endif

