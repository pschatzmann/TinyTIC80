#pragma once
/**
 * @file TIC80Device.h
 * @brief Board + audio + storage for TinyTIC80. Includes all device classes
 * behind the common TIC80Device base. Individual devices are in tic80-devices/.
 *
 * Usage:
 * @code
 *   #define TIC80_BOARD TINYGPU_BOARD_HOSYOND_ESP32S3_28
 *   #include "TIC80Device.h"
 *   TIC80DefaultDevice device;
 *   void setup() { device.begin(); }
 * @endcode
 *
 * TIC80.h must be included before this header.
 */
#include "tic80-devices/TIC80DeviceBase.h"
#include "tic80-devices/TIC80DeviceDesktopSDL.h"
#include "tic80-devices/TIC80DeviceHosyondESP32S3_28.h"
#include "tic80-devices/TIC80DeviceGuitionESP32S3_43.h"
#include "tic80-devices/TIC80DeviceCheapYellowDisplay.h"
#include "tic80-devices/TIC80DeviceGuitionESP32P4_43.h"
#include "tic80-devices/TIC80DeviceSTM32.h"
#include "tic80-devices/TIC80DeviceTFTeSPI.h"

// ---- TIC80DefaultDevice — auto-selected alias for the current platform ------
#include "TinyGPU/Boards/BoardIds.h"

#if defined(__linux__) || defined(__APPLE__) || defined(_WIN32)
  using TIC80DefaultDevice = tic80_arduino::TIC80DeviceDesktopSDL;
#elif defined(ESP32)
# ifndef TIC80_BOARD
#   define TIC80_BOARD TINYGPU_BOARD_HOSYOND_ESP32S3_28
# endif
# if   TIC80_BOARD == TINYGPU_BOARD_HOSYOND_ESP32S3_28 && defined(TIC80_USE_AUDIO_DRIVER)
    using TIC80DefaultDevice = tic80_arduino::TIC80DeviceHosyondESP32S3_28;
# elif TIC80_BOARD == TINYGPU_BOARD_GUITION_ESP32S3_43
    using TIC80DefaultDevice = tic80_arduino::TIC80DeviceGuitionESP32S3_43;
# elif TIC80_BOARD == TINYGPU_BOARD_ESP32_CYD_24
    using TIC80DefaultDevice = tic80_arduino::TIC80DeviceCheapYellowDisplay;
# elif TIC80_BOARD == TINYGPU_BOARD_GUITION_ESP32P4_43 && defined(TIC80_USE_AUDIO_DRIVER)
    using TIC80DefaultDevice = tic80_arduino::TIC80DeviceGuitionESP32P4_43;
# endif
#elif defined(ARDUINO_ARCH_STM32)
# if defined(STM32F723xx)
    using TIC80DefaultDevice = tic80_arduino::TIC80DeviceSTM32F723Discovery;
# else
    using TIC80DefaultDevice = tic80_arduino::TIC80DeviceWeActSTM32H750;
# endif
#endif

// ---- auto-expose without namespace qualification ----------------------------
#ifndef TIC80_NO_AUTO_NAMESPACE
using tic80_arduino::TIC80Device;
#  if defined(__linux__) || defined(__APPLE__) || defined(_WIN32)
     using tic80_arduino::TIC80DeviceDesktopSDL;
#  endif
#  ifdef ESP32
     using tic80_arduino::StorageKind;
     using tic80_arduino::TIC80DeviceGuitionESP32S3_43;  using tic80_arduino::JC4827W543C;
     using tic80_arduino::TIC80DeviceCheapYellowDisplay; using tic80_arduino::ESP32CheapYellowDisplay;
     using tic80_arduino::ESP32_2432S028R;
#    ifdef TIC80_USE_AUDIO_DRIVER
       using tic80_arduino::TIC80DeviceHosyondESP32S3_28; using tic80_arduino::ESP32S3HosyondLCD;
       using tic80_arduino::TIC80DeviceGuitionESP32P4_43; using tic80_arduino::JC4880P443C;
#    endif
#  endif
#  ifdef ARDUINO_ARCH_STM32
     using tic80_arduino::TIC80DeviceWeActSTM32H750; using tic80_arduino::MiniSTM32H7xx;
#    ifdef STM32F723xx
       using tic80_arduino::TIC80DeviceSTM32F723Discovery; using tic80_arduino::STM32F723Discovery;
#    endif
#  endif
#  ifdef TIC80_USE_TFT_ESPI
     using tic80_arduino::TIC80DeviceTFTeSPI;
#  endif
#endif
