#pragma once
#ifdef ESP32
#include "TIC80DeviceBase.h"
#include "AudioTools/CoreAudio/AudioI2S/I2SStream.h"

namespace tic80_arduino {

/**
 * @brief Guition "ESP32-S3 4.3" 480×272" (NV3041A QSPI, GT911 touch).
 * Audio: NS4168 plain I2S amp. Storage default: LittleFS.
 */
class TIC80DeviceGuitionESP32S3_43 : public TIC80DeviceESP32Base {
 public:
  TIC80DeviceGuitionESP32S3_43()                               : kind_(StorageKind::LittleFS), fs_(&LittleFS) {}
  explicit TIC80DeviceGuitionESP32S3_43(decltype(LittleFS)& fs): kind_(StorageKind::LittleFS), fs_(&fs)       {}
  explicit TIC80DeviceGuitionESP32S3_43(decltype(SD_MMC)& fs)  : kind_(StorageKind::SDMMC),    fs_(&fs)       {}
  explicit TIC80DeviceGuitionESP32S3_43(decltype(SD)& fs)      : kind_(StorageKind::SD),        fs_(&fs)       {}

  tinygpu::LCDBoard& board() override { return board_; }
  audio_tools::AudioStream* audio() override { return audioStarted_ ? &audio_ : nullptr; }

  bool begin() override {
    if (!board_.begin()) return false;
    auto cfg = audio_.defaultConfig(audio_tools::TX_MODE);
    cfg.sample_rate = TIC80_SAMPLERATE; cfg.channels = TIC80_SAMPLE_CHANNELS; cfg.bits_per_sample = 16;
    board_.setI2SPins(cfg);
    audioStarted_ = audio_.begin(cfg);
    beginStorage();
    return true;
  }

 private:
  StorageKind kind_; fs::FS* fs_;
  tinygpu::LCDBoardGuitionESP32S3_4_3Display board_;
  audio_tools::I2SStream audio_;
  bool audioStarted_ = false;

  void beginStorage() {
    switch (kind_) {
      case StorageKind::LittleFS: beginStorageLittleFS(*static_cast<decltype(LittleFS)*>(fs_)); break;
      case StorageKind::SDMMC:    beginStorageSDMMC(*static_cast<decltype(SD_MMC)*>(fs_)); break;
      case StorageKind::SD:       beginStorageSD(*static_cast<decltype(SD)*>(fs_)); break;
    }
  }
};

using JC4827W543C = TIC80DeviceGuitionESP32S3_43;

}  // namespace tic80_arduino
#endif  // ESP32
