# Supported Boards

| Device class | Board | Display | Audio | Storage |
|---|---|---|---|---|
| `TIC80DeviceHosyondESP32S3_28` | Hosyond ESP32-S3 2.8" | ILI9341 240×320 | ES8311 | SD_MMC |
| `TIC80DeviceGuitionESP32S3_43` | Guition ESP32-S3 4.3" | NV3041A 480×272 | NS4168 | LittleFS |
| `TIC80DeviceCheapYellowDisplay` | ESP32 Cheap Yellow Display | ILI9341 240×320 | DAC | LittleFS |
| `TIC80DeviceGuitionESP32P4_43` | Guition ESP32-P4 4.3" | ST7701 480×800 | ES8311 | SD_MMC |
| `TIC80DeviceWeActSTM32H750` | WeAct MiniSTM32H7xx | ST7735 160×80 | — | — |
| `TIC80DeviceSTM32F723Discovery` | STM32F723E-Discovery | ST7789H2 240×240 | — | — |
| `TIC80DeviceTFTeSPI` | Any TFT_eSPI panel | user's `User_Setup.h` | — | — |
| `TIC80DeviceDesktopSDL` | Desktop Linux/macOS/Windows | SDL2 window | system | mock |

Each class is defined only when its platform and optional libraries are present —
unused boards add no compile-time overhead. All share the same `TIC80Device`
base interface: `board()`, `audio()`, `storage()`, `begin()`.

`TIC80DefaultDevice` / `TIC80DefaultInput` auto-select the right class for
ESP32, STM32, and desktop.
