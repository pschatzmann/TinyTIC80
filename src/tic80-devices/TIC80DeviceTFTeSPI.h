#pragma once
#if defined(TIC80_USE_TFT_ESPI)
#include "TIC80DeviceBase.h"
#include "TinyGPU/Boards/LCDBoardsTFTeSPI.h"

namespace tic80_arduino {

/**
 * @brief Any panel driven by TFT_eSPI (configured in its User_Setup.h).
 * No audio, no storage. Use tftBoard().tft() for direct TFT_eSPI access.
 */
class TIC80DeviceTFTeSPI : public TIC80Device {
 public:
  TIC80DeviceTFTeSPI(size_t width, size_t height, bool hasTouch = false)
      : board_(width, height, hasTouch) {}

  tinygpu::LCDBoard& board() override { return board_; }
  audio_tools::AudioStream* audio() override { return nullptr; }
  bool begin() override { return board_.begin(); }

  tinygpu::LCDBoardTFTeSPI& tftBoard() { return board_; }

 private:
  tinygpu::LCDBoardTFTeSPI board_;
};

}  // namespace tic80_arduino
#endif  // TFT_eSPI.h
