#include "tic_arduino_defines.h"

#include "api.h"
#include "kiss_fft.h"
#include "kiss_fftr.h"
#include "fftdata.h"
#include "fft.h"
#include "vqt.h"
#include <memory.h>
#include <stdio.h>

//////////////////////////////////////////////////////////////////////////

kiss_fftr_cfg fftcfg;
float sampleBuf[AUDIO_BUFFER_SIZE];

// Feeds `count` mono float samples, already averaged/normalized by the
// caller, into the rolling analysis window. Upstream captures these from
// a system audio device via a miniaudio callback; this port has none, so
// the caller (TIC80.cpp) pushes TIC-80's own synthesized PCM here once a
// frame instead.
void FFT_PushSamples(const float* samples, int count)
{
    if(count > AUDIO_BUFFER_SIZE)
    {
        if(samples) samples += (count - AUDIO_BUFFER_SIZE);
        count = AUDIO_BUFFER_SIZE;
    }

    float* p = sampleBuf;
    for(int i = 0; i < AUDIO_BUFFER_SIZE - count; i++)
    {
        *(p++) = sampleBuf[i + count];
    }
    for(int i = 0; i < count; i++)
    {
        *(p++) = samples ? samples[i] : 0.0f;
    }
}

void FFT_EnumerateDevices()
{
    // No system audio device to enumerate on this port - see FFT_PushSamples().
}

bool FFT_Open(bool CapturePlaybackDevices, const char* CaptureDeviceSearchString)
{
    (void)CapturePlaybackDevices;
    (void)CaptureDeviceSearchString;

    memset(sampleBuf, 0, sizeof sampleBuf);
    fftcfg = kiss_fftr_alloc(FFT_SIZE * 2, false, NULL, NULL);

    fftEnabled = true;
    if(!VQT_Open())
        FFT_DebugLog(FFT_LOG_WARNING, "VQT initialization failed; FFT remains available\n");
    return true;
}

void FFT_Close()
{
    VQT_Close();
    kiss_fft_free(fftcfg);
    fftEnabled = false;
}

//////////////////////////////////////////////////////////////////////////

void FFT_GetFFT(float* _samples)
{
    kiss_fft_cpx out[FFT_SIZE + 1];
    float samples[FFT_SIZE * 2];
    FFT_CopyAudio(samples, FFT_SIZE * 2);
    kiss_fftr(fftcfg, samples, out);

    float peakValue = fPeakMinValue;
    for(int i = 0; i < FFT_SIZE; i++)
    {
        float val = 2.0f * sqrtf(out[i].r * out[i].r + out[i].i * out[i].i);
        if(val > peakValue) peakValue = val;
        fftRawData[i] = val;
        _samples[i] = val * fAmplification;
    }
    if(peakValue > fPeakSmoothValue)
    {
        fPeakSmoothValue = peakValue;
    }
    if(peakValue < fPeakSmoothValue)
    {
        fPeakSmoothValue = fPeakSmoothValue * fPeakSmoothing + peakValue * (1 - fPeakSmoothing);
    }
    fAmplification = 1.0f / fPeakSmoothValue;

    float fFFTSmoothingFactor = 0.6f;
    for(int i = 0; i < FFT_SIZE; i++)
    {
        fftRawSmoothingData[i] = fftRawSmoothingData[i] * fFFTSmoothingFactor + (1 - fFFTSmoothingFactor) * fftRawData[i];
        fftSmoothingData[i] = fftSmoothingData[i] * fFFTSmoothingFactor + (1 - fFFTSmoothingFactor) * _samples[i];
    }
}

//////////////////////////////////////////////////////////////////////////

static double fft(s32 startFreq, s32 endFreq, bool smoothing, bool raw)
{
    if(!fftEnabled)
    {
        FFT_DebugLog(FFT_LOG_TRACE, "FFT: fft not enabled\n");
        return 0.0;
    }

    const float* data = raw
                            ? (smoothing ? fftRawSmoothingData : fftRawData)
                            : (smoothing ? fftSmoothingData : fftData);

    if(endFreq == -1)
    {
        if(startFreq < 0 || startFreq >= FFT_SIZE)
        {
            FFT_DebugLog(FFT_LOG_TRACE, "FFT: freq out of bounds at %d\n", startFreq);
            return 0.0;
        }
        return data[startFreq];
    }
    else
    {
        if((startFreq < 0 && endFreq < 0) || (startFreq >= FFT_SIZE && endFreq >= FFT_SIZE))
        {
            FFT_DebugLog(FFT_LOG_TRACE, "FFT: both startFreq and endFreq out of bounds, startFreq %d, endFreq %d\n", startFreq, endFreq);
            return 0.0;
        }

        if(startFreq < 0)
        {
            FFT_DebugLog(FFT_LOG_TRACE, "FFT: clamped startFreq to 0\n");
            startFreq = 0;
        }

        if(startFreq >= FFT_SIZE)
        {
            FFT_DebugLog(FFT_LOG_TRACE, "FFT: clamped startFreq to %d\n", FFT_SIZE - 1);
            startFreq = 0;
        }

        if(endFreq >= FFT_SIZE)
        {
            FFT_DebugLog(FFT_LOG_TRACE, "FFT: clamped endFreq to %d\n", FFT_SIZE - 1);
            endFreq = FFT_SIZE - 1;
        }

        if(startFreq > endFreq)
        {
            FFT_DebugLog(FFT_LOG_TRACE, "FFT: clamped startFreq to endFreq\n");
            endFreq = startFreq;
        }

        double sum = 0.0;
        for(int i = startFreq; i <= endFreq; i++)
        {
            sum += data[i];
        }
        return sum;
    }
}

double tic_api_fft(tic_mem* memory, s32 startFreq, s32 endFreq)
{
    (void)memory;
    return fft(startFreq, endFreq, false, false);
}

double tic_api_ffts(tic_mem* memory, s32 startFreq, s32 endFreq)
{
    (void)memory;
    return fft(startFreq, endFreq, true, false);
}

void FFT_CopyAudio(float* samples, int count)
{
    if(count <= 0 || count > AUDIO_BUFFER_SIZE) return;
    memcpy(samples, sampleBuf + AUDIO_BUFFER_SIZE - count, count * sizeof(float));
}

double tic_api_fftr(tic_mem* memory, s32 startFreq, s32 endFreq)
{
    (void)memory;
    return fft(startFreq, endFreq, false, true);
}

double tic_api_fftrs(tic_mem* memory, s32 startFreq, s32 endFreq)
{
    (void)memory;
    return fft(startFreq, endFreq, true, true);
}
