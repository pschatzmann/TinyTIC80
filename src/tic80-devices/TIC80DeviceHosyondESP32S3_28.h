#pragma once
#if defined(ESP32) && defined(TIC80_USE_AUDIO_DRIVER)
#include "TIC80DeviceBase.h"
#include "AudioTools/AudioLibs/AudioBoardStream.h"

namespace tic80_arduino {

/**
 * @brief Hosyond "2.8" ESP32-S3 Display" (ILI9341 240×320, FT6336G touch).
 * Audio: ES8311 codec + FM8002E amp. Storage default: SD_MMC.
 */
class TIC80DeviceHosyondESP32S3_28 : public TIC80DeviceESP32Base {
 public:
  TIC80DeviceHosyondESP32S3_28()                               : kind_(StorageKind::SDMMC),    fs_(&SD_MMC)  {}
  explicit TIC80DeviceHosyondESP32S3_28(decltype(SD_MMC)& fs)  : kind_(StorageKind::SDMMC),    fs_(&fs)      {}
  explicit TIC80DeviceHosyondESP32S3_28(decltype(LittleFS)& fs): kind_(StorageKind::LittleFS), fs_(&fs)      {}
  explicit TIC80DeviceHosyondESP32S3_28(decltype(SD)& fs)      : kind_(StorageKind::SD),       fs_(&fs)      {}

  tinygpu::LCDBoard& board() override { return board_; }
  audio_tools::AudioStream* audio() override { return audioStarted_ ? &audio_ : nullptr; }

  bool begin() override {
    if (!board_.begin()) return false;
    auto cfg = audio_.defaultConfig(audio_tools::TX_MODE);
    cfg.sample_rate = TIC80_SAMPLERATE; cfg.channels = TIC80_SAMPLE_CHANNELS;
    cfg.bits_per_sample = 16; cfg.sd_active = false; cfg.sdmmc_active = false;
    audioStarted_ = audio_.begin(cfg);
    if (audioStarted_) audio_.setVolume(0.5f);
    beginStorage();
    return true;
  }

 private:
  StorageKind kind_; fs::FS* fs_;
  tinygpu::LCDBoardESP32S3_2_8Display board_;
  audio_tools::AudioBoardStream audio_{audio_driver::ESP32S3HosyondDisplay};
  bool audioStarted_ = false;

  void beginStorage() {
    switch (kind_) {
      case StorageKind::SDMMC:   beginStorageSDMMC(*static_cast<decltype(SD_MMC)*>(fs_), 38,40,39,41,48,47); break;
      case StorageKind::LittleFS: beginStorageLittleFS(*static_cast<decltype(LittleFS)*>(fs_)); break;
      case StorageKind::SD:       beginStorageSD(*static_cast<decltype(SD)*>(fs_)); break;
    }
  }
};

using ESP32S3HosyondLCD = TIC80DeviceHosyondESP32S3_28;

}  // namespace tic80_arduino
#endif
