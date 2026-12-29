#pragma once
#include "../TIC80.h"

namespace audio_tools { class AudioStream; }

namespace tic80_arduino {

/**
 * @brief Common interface: board (display + touch), audio output, filesystem.
 * audio() / storage() return nullptr when not available or begin() has not
 * been called yet.
 */
class TIC80Device {
 public:
  virtual ~TIC80Device() = default;
  virtual tinygpu::LCDBoard& board() = 0;
  virtual audio_tools::AudioStream* audio() = 0;
  virtual fs::FS* storage() { return activeFS_; }
  virtual bool begin() = 0;
  virtual void shutdown() {}
 protected:
  fs::FS* activeFS_ = nullptr;
};

// ---- ESP32 base + storage helpers ------------------------------------------
#ifdef ESP32
#include <SD_MMC.h>
#include <LittleFS.h>
#include <SD.h>

enum class StorageKind { SDMMC, LittleFS, SD };

class TIC80DeviceESP32Base : public TIC80Device {
 public:
  void shutdown() override {
    Serial.flush();
    esp_deep_sleep_start();
  }
 protected:
  void beginStorageSDMMC(decltype(SD_MMC)& fs,
                         int clk=-1, int cmd=-1,
                         int d0=-1, int d1=-1, int d2=-1, int d3=-1) {
    if (clk >= 0) fs.setPins(clk, cmd, d0, d1, d2, d3);
    if (fs.begin()) activeFS_ = &fs;
    else Serial.println("TIC80Device: SD_MMC.begin() failed");
  }
  void beginStorageLittleFS(decltype(LittleFS)& fs, bool formatOnFail = true) {
    if (fs.begin(formatOnFail)) activeFS_ = &fs;
    else Serial.println("TIC80Device: LittleFS.begin() failed");
  }
  void beginStorageSD(decltype(SD)& fs) {
    if (fs.begin()) activeFS_ = &fs;
    else Serial.println("TIC80Device: SD.begin() failed");
  }
};
#endif  // ESP32

}  // namespace tic80_arduino
