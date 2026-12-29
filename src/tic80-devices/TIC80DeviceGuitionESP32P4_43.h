#pragma once
#if defined(ESP32) && defined(TIC80_USE_AUDIO_DRIVER)
#include "TIC80DeviceBase.h"
#include "AudioTools/AudioLibs/AudioBoardStream.h"

namespace tic80_arduino {

/**
 * @brief Guition "ESP32-P4 4.3" 480×800" (ST7701 MIPI-DSI, GT911 touch).
 * Audio: ES8311 codec + NS4150 amp. Storage default: SD_MMC.
 */
class TIC80DeviceGuitionESP32P4_43 : public TIC80DeviceESP32Base {
 public:
  TIC80DeviceGuitionESP32P4_43()                               : kind_(StorageKind::SDMMC),    fs_(&SD_MMC)  {}
  explicit TIC80DeviceGuitionESP32P4_43(decltype(SD_MMC)& fs)  : kind_(StorageKind::SDMMC),    fs_(&fs)      {}
  explicit TIC80DeviceGuitionESP32P4_43(decltype(LittleFS)& fs): kind_(StorageKind::LittleFS), fs_(&fs)      {}
  explicit TIC80DeviceGuitionESP32P4_43(decltype(SD)& fs)      : kind_(StorageKind::SD),       fs_(&fs)      {}

  tinygpu::LCDBoard& board() override { return board_; }
  audio_tools::AudioStream* audio() override { return audioStarted_ ? &audio_ : nullptr; }

  bool begin() override {
    if (!board_.begin()) return false;
    auto cfg = audio_.defaultConfig(audio_tools::TX_MODE);
    cfg.sample_rate = TIC80_SAMPLERATE; cfg.channels = TIC80_SAMPLE_CHANNELS;
    cfg.bits_per_sample = 16; cfg.sd_active = false; cfg.sdmmc_active = false;
    board_.setI2SPins(cfg);
    audioStarted_ = audio_.begin(cfg);
    if (audioStarted_) { audio_.setVolume(0.5f); board_.setAmplifierActive(true); }
    beginStorage();
    return true;
  }

 private:
  StorageKind kind_; fs::FS* fs_;
  tinygpu::LCDBoardGuitionESP32H4_4_3Display board_;
  audio_tools::AudioBoardStream audio_{audio_driver::GenericES8311};
  bool audioStarted_ = false;

  void beginStorage() {
    switch (kind_) {
      case StorageKind::SDMMC:    beginStorageSDMMC(*static_cast<decltype(SD_MMC)*>(fs_)); break;
      case StorageKind::LittleFS: beginStorageLittleFS(*static_cast<decltype(LittleFS)*>(fs_)); break;
      case StorageKind::SD:       beginStorageSD(*static_cast<decltype(SD)*>(fs_)); break;
    }
  }
};

using JC4880P443C = TIC80DeviceGuitionESP32P4_43;

}  // namespace tic80_arduino
#endif
