#pragma once

#include "TIC80.h"
// For savePersistentData/loadPersistentData: access to tic_mem/tic_ram
// layout to reach pmem()'s backing store (tic80.h's public API has no
// accessor for it; a tic80* is safely castable to tic_mem*, see TIC80.cpp).
#include "tic80/api.h"

namespace tic80_arduino {

/**
 * @brief TIC80 subclass that adds filesystem methods, parameterised on the
 * filesystem type so it works with any <FS.h>-compatible filesystem (LittleFS,
 * SD, SD_MMC, SPIFFS, …) without hard-coding a type or pulling in a specific
 * filesystem header here.
 *
 * Usage (ESP32 example):
 * @code
 * #include <LittleFS.h>  // or <SD.h>, etc. - before TIC80FS.h
 * #include <TIC80FS.h>
 *
 * TIC80FS<fs::FS> console;  // fs::FS = fs::FS on ESP32, DirectoryFS on desktop
 *
 * void setup() {
 *   LittleFS.begin();
 *   board.begin();
 *   audioOut.begin(cfg);
 *   console.begin(board, audioOut);
 *   console.chooseAndLoadCart(LittleFS, "/carts");
 * }
 * void loop() { console.loop(); }
 * @endcode
 *
 * Or use the concrete type directly when the base class is not needed:
 * @code
 * TIC80FS<fs::LittleFSFS> console;
 * console.chooseAndLoadCart(LittleFS, "/");
 * @endcode
 */
template <typename FS_T>
class TIC80FS : public TIC80 {
 public:
  /// Reads an entire plain binary .tic cart file from `fs` and loads it,
  /// same as loadCart(). Returns false if the file can't be opened/read or
  /// begin() has not been called yet.
  bool loadCartFromFile(FS_T& fs, const char* path) {
    if (!console_) return false;
    File f = fs.open(path, "r");
    if (!f) return false;
    size_t size = f.size();
    // tic80_load() parses into the engine's own storage and keeps no
    // reference to this buffer afterwards, so it is safe to free immediately.
    uint8_t* buf = static_cast<uint8_t*>(malloc(size));
    if (!buf) { f.close(); return false; }
    size_t nread = f.read(buf, size);
    f.close();
    bool ok = (nread == size);
    if (ok) loadCart(buf, size);
    free(buf);
    return ok;
  }

  /// Writes TIC-80's 1 KB of cart-persistent storage (pmem()'s backing
  /// store) to `path` on `fs`. Call whenever you want the cart's saved
  /// state durable — it is never written automatically. Returns false if
  /// begin() has not been called yet or the file can't be written.
  bool savePersistentData(FS_T& fs, const char* path) {
    if (!console_) return false;
    const tic_mem* mem = reinterpret_cast<const tic_mem*>(console_);
    File f = fs.open(path, "w");
    if (!f) return false;
    size_t expected = sizeof(mem->ram->persistent.data);
    size_t written = f.write(reinterpret_cast<const uint8_t*>(mem->ram->persistent.data), expected);
    f.close();
    return written == expected;
  }

  /// Reads back persistent storage previously written by
  /// savePersistentData(). Call after begin(), typically right after
  /// loadCart(). A missing file is not an error (pmem() reads back zeros,
  /// as on first run); returns false only on an actual read/size error.
  bool loadPersistentData(FS_T& fs, const char* path) {
    if (!console_) return false;
    if (!fs.exists(path)) return true;  // first run — pmem() starts at zero
    tic_mem* mem = reinterpret_cast<tic_mem*>(console_);
    File f = fs.open(path, "r");
    if (!f) return false;
    size_t expected = sizeof(mem->ram->persistent.data);
    size_t nread = f.read(reinterpret_cast<uint8_t*>(mem->ram->persistent.data), expected);
    f.close();
    return nread == expected;
  }

  /// Scans `dir` on `fs` for plain binary .tic cart files (up to
  /// kMaxCartListEntries) and blocks, rendering a simple text menu into
  /// the board's display, until gamepad "first" (up/down to move, A to
  /// pick) or a tap on the board's touch panel (if any) selects one —
  /// then loads it via loadCartFromFile(). Call once from setup() after
  /// begin() instead of loadCart()/loadCartFromFile(). Returns false if
  /// the directory can't be opened, has no .tic files, or begin() was
  /// not called yet.
  bool chooseAndLoadCart(FS_T& fs, const char* dir = "/") {
    if (!console_ || !framebuffer_ || !board_) return false;

    String names[kMaxCartListEntries];
    int count = 0;
    {
      File root = fs.open(dir);
      if (!root || !root.isDirectory()) return false;
      for (File f = root.openNextFile(); f; f = root.openNextFile()) {
        if (!f.isDirectory()) {
          String lower = f.name();
          lower.toLowerCase();
          if (lower.endsWith(".tic") && count < kMaxCartListEntries)
            names[count++] = f.name();
        }
        f.close();
        if (count >= kMaxCartListEntries) break;
      }
      root.close();
    }
    if (count == 0) return false;

    int selected = 0;
    tic80_gamepad prevPad{};
    bool prevTouch = false;
    for (;;) {
      bridge_.loop();
      pollTouch();

      tic80_gamepad& pad = gamepads_.first;
      if (pad.down && !prevPad.down) selected = (selected + 1) % count;
      if (pad.up && !prevPad.up) selected = (selected - 1 + count) % count;
      bool pick = (pad.a && !prevPad.a) || (mouse_.left && !prevTouch);
      prevPad = pad;
      prevTouch = mouse_.left;

      framebuffer_->clear(tinygpu::RGB565(0, 0, 0));
      framebuffer_->drawText(offsetX_ + 4, offsetY_ + 4, "Select a cart:", tinygpu::RGB565(255, 255, 255));
      for (int i = 0; i < count; i++) {
        tinygpu::RGB565 color = (i == selected) ? tinygpu::RGB565(255, 255, 0) : tinygpu::RGB565(170, 170, 170);
        framebuffer_->drawText(offsetX_ + 4, offsetY_ + 16 + i * 10, names[i].c_str(), color);
      }
      board_->display().writeData(*framebuffer_);

      if (pick) break;
      paceFrame();
    }

    // Some filesystem backends (SD_MMC) return the full path from
    // openNextFile()'s name(); others (LittleFS) return just the leaf —
    // prepend dir only in the latter case.
    String path = names[selected];
    if (!path.startsWith("/")) {
      String prefix(dir);
      if (!prefix.endsWith("/")) prefix += "/";
      path = prefix + path;
    }
    return loadCartFromFile(fs, path.c_str());
  }
};

}  // namespace tic80_arduino
