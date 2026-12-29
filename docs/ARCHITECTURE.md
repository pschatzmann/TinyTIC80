# Architecture

The TIC-80 engine (`src/tic80/`) is wrapped by `TIC80.h` / `TIC80.cpp` with
three narrow integration seams — each can be replaced independently:

```
TIC80 (adapter)
├── blitTo() ──► FrameBuffer<RGB565> ──► LCDBoard::display().writeData()  [TinyGPU]
├── write()  ──► AudioStream                                                [audio-tools]
└── onHidEvent() ◄── HIDBridge ◄── HIDInput(s)                            [TinyHID]
```

## Video — TinyGPU

Each tick `blitTo()` converts TIC-80's 4-bit palettised VRAM into a 240×136
RGB565 `FrameBuffer`; `board_->display().writeData()` pushes it to the LCD.

To replace: supply anything with `display().writeData(uint16_t*, size)` and
adjust the `FrameBuffer` allocation in `TIC80::begin()`.

## Audio — arduino-audio-tools

Each tick's 16-bit stereo PCM frame (44100 Hz, ~2940 bytes) is written to the
`AudioStream` passed to `begin()` — `I2SStream`, `AudioBoardStream`,
`MiniAudioStream`, or any subclass. The stream must be `begin()`'d with
`sample_rate=44100`, `channels=2`, `bits_per_sample=16` beforehand.

To replace: any object with `write(const uint8_t*, size_t)`.

An optional FFT side-channel (`setFFT()`) pipes the same PCM into an
`AudioFFTBase` driver so a sketch can read spectrum data each tick.

## Input — TinyHID

A `thid::HIDBridge` aggregates up to four `HIDInput` devices (BLE/USB gamepad,
keyboard) and maps HID events onto TIC-80's `tic80_gamepads` / `tic80_mouse`
structs. Arrow keys map to the d-pad; Z/X map to A/B. Touch is polled
separately via `board_->touchPanel()`.

To bypass TinyHID, call `setButton(btn, pressed)` directly — this is what
`TIC80GamepadPanel` does for on-screen software buttons.
