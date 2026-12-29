#pragma once
#ifdef ESP32
#include "TIC80DeviceBase.h"
#include "AudioTools/CoreAudio/AudioAnalog/AnalogAudioStream.h"

namespace tic80_arduino {

/**
 * @brief ESP32 Cheap Yellow Display (ILI9341 240×320, CST816S touch).
 * Audio: ESP32 built-in DAC (mono). Storage default: LittleFS.
 * Note: no PSRAM — TIC-80's ~2–3 MB engine will not fit in internal RAM alone.
 */
class TIC80DeviceCheapYellowDisplay : public TIC80DeviceESP32Base {
 public:
  TIC80DeviceCheapYellowDisplay()                               : kind_(StorageKind::LittleFS), fs_(&LittleFS) {}
  explicit TIC80DeviceCheapYellowDisplay(decltype(LittleFS)& fs): kind_(StorageKind::LittleFS), fs_(&fs)       {}
  explicit TIC80DeviceCheapYellowDisplay(decltype(SD)& fs)      : kind_(StorageKind::SD),        fs_(&fs)       {}

  tinygpu::LCDBoard& board() override { return board_; }
  audio_tools::AudioStream* audio() override { return audioStarted_ ? &audio_ : nullptr; }

  bool begin() override {
    if (!board_.begin()) return false;
    auto cfg = audio_.defaultConfig(audio_tools::TX_MODE);
    cfg.sample_rate = TIC80_SAMPLERATE; cfg.channels = 1; cfg.bits_per_sample = 16;
    audioStarted_ = audio_.begin(cfg);
    beginStorage();
    return true;
  }

 private:
  StorageKind kind_; fs::FS* fs_;
  tinygpu::LCDBoardGuitionESP32_LVGL_2_4Display board_;
  audio_tools::AnalogAudioStream audio_;
  bool audioStarted_ = false;

  void beginStorage() {
    switch (kind_) {
      case StorageKind::LittleFS: beginStorageLittleFS(*static_cast<decltype(LittleFS)*>(fs_)); break;
      case StorageKind::SD:       beginStorageSD(*static_cast<decltype(SD)*>(fs_)); break;
      case StorageKind::SDMMC:    beginStorageSDMMC(*static_cast<decltype(SD_MMC)*>(fs_)); break;
    }
  }
};

using ESP32CheapYellowDisplay = TIC80DeviceCheapYellowDisplay;
using ESP32_2432S028R         = TIC80DeviceCheapYellowDisplay;

}  // namespace tic80_arduino
#endif  // ESP32
