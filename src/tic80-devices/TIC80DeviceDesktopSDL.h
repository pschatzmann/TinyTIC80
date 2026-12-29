#pragma once
#if defined(__linux__) || defined(__APPLE__) || defined(_WIN32)
#include "TIC80DeviceBase.h"
#include "AudioTools/AudioLibs/MiniAudioStream.h"
#include <SD_MMC.h>

namespace tic80_arduino {

/**
 * @brief Desktop: SDL2 window + MiniAudioStream + SD_MMC mock.
 * setTitle() / setScale() must be called before begin().
 */
class TIC80DeviceDesktopSDL : public TIC80Device {
 public:
  TIC80DeviceDesktopSDL(size_t w = TIC80_WIDTH * 2, size_t h = TIC80_HEIGHT * 2)
      : board_(w, h) {}

  void setTitle(const char* t) { board_.setTitle(t); }
  void setScale(float s)       { board_.setScale(s); }

  tinygpu::LCDBoard& board() override { return board_; }
  audio_tools::AudioStream* audio() override { return audioStarted_ ? &audio_ : nullptr; }

  bool begin() override {
    if (!board_.begin()) return false;
    auto cfg = audio_.defaultConfig(audio_tools::TX_MODE);
    cfg.sample_rate     = TIC80_SAMPLERATE;
    cfg.channels        = TIC80_SAMPLE_CHANNELS;
    cfg.bits_per_sample = 16;
    audioStarted_ = audio_.begin(cfg);
    if (SD_MMC.begin()) activeFS_ = &SD_MMC;
    return true;
  }

  void shutdown() override { std::exit(0); }

 private:
  tinygpu::LCDBoardDesktopSDL board_;
  audio_tools::MiniAudioStream audio_;
  bool audioStarted_ = false;
};

}  // namespace tic80_arduino
#endif  // desktop
