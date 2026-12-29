#pragma once
#ifdef ARDUINO_ARCH_STM32
#include "TIC80DeviceBase.h"
#include <SPI.h>
#include <Wire.h>

namespace tic80_arduino {

/**
 * @brief WeAct "MiniSTM32H7xx" (ST7735 160×80, no touch, no audio, no storage).
 */
class TIC80DeviceWeActSTM32H750 : public TIC80Device {
 public:
  tinygpu::LCDBoard& board() override { return board_; }
  audio_tools::AudioStream* audio() override { return nullptr; }
  bool begin() override { return board_.begin(); }
 private:
  tinygpu::LCDBoardWeActMiniSTM32H750 board_;
};

using MiniSTM32H7xx = TIC80DeviceWeActSTM32H750;

#if defined(STM32F723xx)
#include "TinyGPU/Boards/LCDBoardsSTM32F723Discovery.h"

/**
 * @brief STM32F723E-Discovery (ST7789H2 240×240, touch). No audio, no storage.
 */
class TIC80DeviceSTM32F723Discovery : public TIC80Device {
 public:
  tinygpu::LCDBoard& board() override { return board_; }
  audio_tools::AudioStream* audio() override { return nullptr; }
  bool begin() override { return board_.begin(); }
 private:
  tinygpu::LCDBoardSTM32F723Discovery board_;
};

using STM32F723Discovery = TIC80DeviceSTM32F723Discovery;
#endif  // STM32F723Discovery.h

}  // namespace tic80_arduino
#endif  // ARDUINO_ARCH_STM32
