#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool FFT_Open(bool CapturePlaybackDevices, const char* CaptureDeviceSearchString);
void FFT_EnumerateDevices();
void FFT_GetFFT(float* _samples);
void FFT_Close();

// Copy the latest mono capture samples for spectral analysis.
void FFT_CopyAudio(float* samples, int count);

// Feeds mono float samples (already averaged/normalized to [-1, 1]) into
// the rolling analysis window - see fft.c's own comment on this function
// for why this replaces upstream's miniaudio capture-device callback.
void FFT_PushSamples(const float* samples, int count);

#ifdef __cplusplus
}
#endif
