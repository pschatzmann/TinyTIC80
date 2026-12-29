#!/usr/bin/env python3
"""Regenerate the vendored TIC-80 engine inside this Arduino library from a
local checkout of the upstream TIC-80 repository (github.com/nesbox/TIC-80).

What this does
---------------
TIC-80's own CMake build (cmake/core.cmake, cmake/lua.cmake) defines exactly
which source files make up the portable "tic80core" engine plus the Lua
script runtime. This script copies that same file set out of a TIC-80
checkout, flattens it into one directory (so Arduino's single include path
per library keeps working), fixes up the handful of "../" and "core/"
qualified #includes that only resolved under TIC-80's own -Isrc build, and
replaces two files whose upstream implementation pulls in zlib/libpng
(ext/png.c, zip.c) with small dependency-free equivalents - a from-scratch
~250-line zlib-compatible inflate (TIC_INFLATE_C/H below; decompression
only, no compression, so still nowhere near zlib's own size) backs both
the legacy CHUNK_CODE_ZIP cart chunk and PNG-wrapped carts' "caRt" chunk,
and STUB_PNG_C only needs a plain PNG *chunk* scan (no image decoding) to
find that chunk's bytes. Steganography-encoded PNG carts (bits hidden in
pixel data, upstream's fallback for carts too big for a chunk) are still
not supported - that would need real PNG image decoding. See STUB_PNG_C,
STUB_ZIP_C and TIC_INFLATE_C below for the exact scope.

Everything this script writes lives under src/tic80/ and is wiped and
rebuilt on every run. Hand-written Arduino glue (src/TIC80.h,
src/TIC80.cpp, src/TIC80DesktopInput.h, examples/) is never touched here,
so re-running this after a TIC-80 upstream update is safe.

Usage:
    python3 tools/migrate_from_tic80.py --tic80-src /path/to/TIC-80

Re-run whenever the upstream TIC-80 checkout changes. If upstream has
restructured one of the files this script patches, it will fail loudly
(each substitution is required to match, or asserted file is required to
exist) rather than silently producing a broken vendor tree.
"""
import argparse
import datetime
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

LIB_ROOT = Path(__file__).resolve().parent.parent
# Arduino's 1.5 library format only adds a library's top-level src/ to the
# compiler's include path (not any subfolder), so the two hand-written
# files that reach into this vendored tree from outside it (src/TIC80.h's
# `#include "tic80/tic80.h"`, src/TIC80.cpp's `#include "tic80/api.h"`) use
# that one path-qualified form - same as this project's own subpath
# includes into TinyGPU/TinyHID/arduino-audio-tools. Every vendored file
# *within* this tree still refers to its neighbors by bare filename (no
# path) - safe regardless of which single directory they're all flattened
# into together, since a quoted #include resolves relative to the
# including file's own directory first, before any compiler include path
# - so everything here still lives in one flat directory, just src/tic80/
# instead of bare src/ (which now holds only the hand-written Arduino
# adapter - src/TIC80.h, src/TIC80.cpp, src/TIC80DesktopInput.h). Generated
# files are kept track of (and safely cleaned up) via MANIFEST_FILENAME.
GENERATED_DIR = LIB_ROOT / "src" / "tic80"
MANIFEST_FILENAME = "tic80_generated.manifest.json"

# ---------------------------------------------------------------------------
# File lists, mirrored from the upstream TIC-80 build (cmake/core.cmake and
# cmake/lua.cmake). Paths are relative to the TIC-80 repo root.
# ---------------------------------------------------------------------------

# From cmake/core.cmake TIC80CORE_SRC, plus the headers/.inl files those
# sources need, minus BUILD_RENDER_CACHE / BUILD_DEPRECATED extras and minus
# ext/png.c (replaced by STUB_PNG_C) and zip.c (replaced by STUB_ZIP_C, which
# both lean on the authored TIC_INFLATE_C/H below instead of zlib/libpng).
CORE_SOURCES = [
    "src/fftdata.c",
    "src/vqtdata.c",
    "src/core/core.c",
    "src/core/draw.c",
    "src/core/io.c",
    "src/core/sound.c",
    "src/tic.c",
    "src/cart.c",
    "src/tools.c",
    "src/fontmap.c",
    "src/tilesheet.c",
    "src/script.c",
    "src/ext/fft.c",
    "src/ext/vqt.c",
    "src/ext/vqt_kernel.c",
    "src/ext/kiss_fft.c",
    "src/ext/kiss_fftr.c",
]

CORE_HEADERS = [
    "src/fftdata.h",
    "src/vqtdata.h",
    "src/core/core.h",
    "src/core/altfont.inl",
    "src/core/font.inl",
    "src/tic.h",
    "src/defines.h",
    "src/api.h",
    "src/tic_assert.h",
    "src/cart.h",
    "src/tools.h",
    "src/fontmap.h",
    "src/tilesheet.h",
    "src/script.h",
    "src/ext/fft.h",
    "src/ext/vqt.h",
    "src/ext/vqt_kernel.h",
    "src/ext/kiss_fft.h",
    "src/ext/kiss_fftr.h",
    "src/ext/_kiss_fft_guts.h",
    "src/ext/kiss_fft_log.h",
    "src/ext/png.h",  # type-only header; png.c itself is STUB_PNG_C
]

# From public include/ (tic80.h and friends).
INCLUDE_HEADERS = [
    "include/retro_endianness.h",
    "include/retro_inline.h",
    "include/tic80.h",
    "include/tic80_config.h",
    "include/tic80_types.h",
]

# The Lua script engine: src/api/lua.c + luaapi (+ parse_note.c), from
# cmake/lua.cmake.
LUA_API_SOURCES = [
    "src/api/lua.c",
    "src/api/luaapi.c",
    "src/api/parse_note.c",
]
LUA_API_HEADERS = [
    "src/api/luaapi.h",
]

# Lua 5.x itself, from cmake/lua.cmake's LUA_SRC list (lua.c/luac.c, the
# standalone interpreter/compiler mains, are intentionally excluded).
LUA_VENDOR_SOURCES = [
    "lapi.c", "lcode.c", "lctype.c", "ldebug.c", "ldo.c", "ldump.c",
    "lfunc.c", "lgc.c", "llex.c", "lmem.c", "lobject.c", "lopcodes.c",
    "lparser.c", "lstate.c", "lstring.c", "ltable.c", "ltm.c", "lundump.c",
    "lvm.c", "lzio.c", "lauxlib.c", "lbaselib.c", "lcorolib.c", "ldblib.c",
    "liolib.c", "lmathlib.c", "loslib.c", "lstrlib.c", "ltablib.c",
    "lutf8lib.c", "loadlib.c", "linit.c", "lbitlib.c",
]
LUA_VENDOR_DIR = "vendor/lua"  # headers: every *.h in here is copied as-is

BLIPBUF_SOURCES = ["vendor/blip-buf/blip_buf.c"]
BLIPBUF_HEADERS = ["vendor/blip-buf/blip_buf.h"]

# Fennel (a Lisp) and MoonScript (CoffeeScript-like syntax): both compile
# down to and run on the same Lua VM/luaapi already vendored for Lua carts
# above, so neither needs a new runtime - just its src/api/*.c glue plus
# its compiler, which upstream already ships pre-baked as a C byte array
# of the compiler's own Lua source (fennel.h/moonscript.h: a
# `unsigned char loadfennel_lua[] = {...}`-style literal, loaded into the
# cart's lua_State once at boot via luaL_loadbuffer()) - no new C
# dependency for Fennel at all. MoonScript's compiler additionally needs
# LPeg (vendor/lpeg) for parsing - a small, dependency-free, long-stable
# Lua PEG-parsing library (by one of Lua's own co-authors); that is the one
# genuinely new third-party C code either language pulls in.
FENNEL_API_SOURCES = ["src/api/fennel.c"]
FENNEL_API_HEADERS = ["vendor/fennel/fennel.h"]

MOON_API_SOURCES = ["src/api/moonscript.c"]
MOON_API_HEADERS = ["vendor/moonscript/moonscript.h"]
LPEG_SOURCES = [
    "vendor/lpeg/lpcap.c",
    "vendor/lpeg/lpcode.c",
    "vendor/lpeg/lpcset.c",
    "vendor/lpeg/lpprint.c",
    "vendor/lpeg/lptree.c",
    "vendor/lpeg/lpvm.c",
]
LPEG_HEADERS = [
    "vendor/lpeg/lpcap.h",
    "vendor/lpeg/lpcode.h",
    "vendor/lpeg/lpcset.h",
    "vendor/lpeg/lpprint.h",
    "vendor/lpeg/lptree.h",
    "vendor/lpeg/lpvm.h",
    "vendor/lpeg/lptypes.h",
]

# ---------------------------------------------------------------------------
# Include-path fixups. TIC-80's own build passes a single -Isrc, so sibling
# files reference each other with a mix of bare names and "../"/"core/"
# qualified paths that only resolve under that one convention. Flattened
# into one directory (required for Arduino's single-include-dir-per-library
# model) every include must be bare, so these are rewritten on copy.
# Keyed by the file's path relative to the TIC-80 repo root.
# ---------------------------------------------------------------------------
INCLUDE_FIXUPS = {
    "src/ext/vqt.c": [
        ('#include "../vqtdata.h"', '#include "vqtdata.h"'),
        ('#include "../fftdata.h"', '#include "fftdata.h"'),
    ],
    "src/ext/vqt_kernel.c": [
        ('#include "../vqtdata.h"', '#include "vqtdata.h"'),
    ],
    "src/ext/vqt_kernel.h": [
        ('#include "../vqtdata.h"', '#include "vqtdata.h"'),
    ],
    "src/ext/fft.c": [
        ('#include "../fftdata.h"', '#include "fftdata.h"'),
    ],
    "src/core/core.c": [
        ('#include "../ext/fft.h"', '#include "fft.h"'),
        ('#include "../ext/vqt.h"', '#include "vqt.h"'),
    ],
    "src/api/luaapi.c": [
        ('#include "core/core.h"', '#include "core.h"'),
    ],
    "src/api/lua.c": [
        ('#include "core/core.h"', '#include "core.h"'),
    ],
    "src/api/fennel.c": [
        ('#include "core/core.h"', '#include "core.h"'),
    ],
    "src/api/moonscript.c": [
        ('#include "core/core.h"', '#include "core.h"'),
    ],
    "src/cart.h": [
        ('#include "ext/png.h"', '#include "png.h"'),
    ],
    "src/cart.c": [
        ('#include "ext/png.h"', '#include "png.h"'),
    ],
    # Angle-bracket #includes resolve via the compiler's include-path list,
    # not relative to the including file's own directory (quoted #includes
    # resolve there *first*, which is what keeps every other vendored
    # cross-reference working regardless of which one directory this tree
    # is flattened into - see this file's GENERATED_DIR comment) - these
    # four need to be quoted so they still resolve now that this flattened
    # tree lives in src/tic80/ rather than directly in src/ (the only
    # directory Arduino's 1.5 library format ever adds to that list).
    "include/retro_endianness.h": [
        ('#include <retro_inline.h>', '#include "retro_inline.h"'),
    ],
    "src/api/lua.c": [
        ('#include <lua.h>', '#include "lua.h"'),
        ('#include <lauxlib.h>', '#include "lauxlib.h"'),
        ('#include <lualib.h>', '#include "lualib.h"'),
    ],
    "src/api/luaapi.c": [
        ('#include <lua.h>', '#include "lua.h"'),
        ('#include <lauxlib.h>', '#include "lauxlib.h"'),
        ('#include <lualib.h>', '#include "lualib.h"'),
    ],
    "src/api/luaapi.h": [
        ('#include <lua.h>', '#include "lua.h"'),
        ('#include <lauxlib.h>', '#include "lauxlib.h"'),
        ('#include <lualib.h>', '#include "lualib.h"'),
    ],
    "src/ext/png.h": [
        ('#include <tic80_types.h>', '#include "tic80_types.h"'),
    ],
}

# Fennel's and MoonScript's compilers (loadfennel_lua[]/moonscript_lua[] in
# fennel.h/moonscript.h - see FENNEL_API_HEADERS/MOON_API_HEADERS above)
# are vendored upstream as plain (non-const) `unsigned char foo[] = {...}`
# byte arrays, ~250 KB and ~170 KB respectively. On ESP32 Arduino that
# puts them in writable DRAM (copied there from flash at boot) rather than
# flash's directly-addressable, cached .rodata - together enough to blow
# the ~320 KB DRAM budget on their own, on top of everything else this
# library already uses. Adding `const` is enough to move them to flash
# (standard ESP32 behavior - no PROGMEM macros needed, unlike 8-bit AVR);
# both files only matter inside the one .c file that #includes them, so
# `static` is added too, for a tidier symbol table.
DRAM_TO_FLASH_FIXUPS = {
    "vendor/fennel/fennel.h": [
        ("unsigned char loadfennel_lua[] = {",
         "static const unsigned char loadfennel_lua[] = {"),
        ("unsigned int loadfennel_lua_len = ",
         "static const unsigned int loadfennel_lua_len = "),
    ],
    "vendor/moonscript/moonscript.h": [
        ("unsigned char moonscript_lua[] = {",
         "static const unsigned char moonscript_lua[] = {"),
        ("unsigned int moonscript_lua_len = ",
         "static const unsigned int moonscript_lua_len = "),
    ],
}

# src/ext/fft.c backs tic_api_fft()/tic_api_vqt() (audio spectrum analysis,
# used by some carts for visualizers) with a real kiss_fftr-based
# computation, but upstream feeds it from a captured system audio device
# via vendor/miniaudio (not vendored here at all, and not applicable on a
# microcontroller anyway). These fixups strip that device-capture plumbing
# (the miniaudio include/globals/callback and the device-setup code inside
# FFT_Open()/FFT_Close()/FFT_EnumerateDevices()) and replace it with a
# plain rolling sample buffer fed by a new FFT_PushSamples(), which
# TIC80.cpp calls every tick with TIC-80's own already-synthesized PCM
# instead. The actual spectrum math (FFT_GetFFT(), fft(), tic_api_fft*)
# is untouched. Each fixup is required to match exactly once.
FFT_C_FIXUPS = {
    "src/ext/fft.c": [
        (
            '#ifndef TIC80_FFT_UNSUPPORTED\n'
            '// #define MA_DEBUG_OUTPUT\n'
            '#define MINIAUDIO_IMPLEMENTATION\n'
            '#include "kiss_fft.h"\n'
            '#include "kiss_fftr.h"\n'
            '\n'
            '#include "miniaudio.h"\n'
            '#include "fftdata.h"\n'
            '#include "fft.h"\n'
            '#include "vqt.h"\n'
            '#endif\n',
            '#include "kiss_fft.h"\n'
            '#include "kiss_fftr.h"\n'
            '#include "fftdata.h"\n'
            '#include "fft.h"\n'
            '#include "vqt.h"\n',
        ),
        (
            '#ifndef TIC80_FFT_UNSUPPORTED\n'
            'kiss_fftr_cfg fftcfg;\n'
            'ma_context context;\n'
            'ma_device captureDevice;\n'
            'float sampleBuf[AUDIO_BUFFER_SIZE];\n'
            'static ma_spinlock sampleLock = 0;\n'
            '\n'
            'void miniaudioLogCallback(void* userData, ma_uint32 level, const char* message)\n'
            '{\n'
            '    FFT_DebugLog(FFT_LOG_TRACE, "miniaudioLogCallback got called\\n");\n'
            '\n'
            '    (void)userData;\n'
            '    switch(level)\n'
            '    {\n'
            '        case MA_LOG_LEVEL_DEBUG:\n'
            '            printf("[MA DEBUG]: %s", message);\n'
            '            break;\n'
            '        case MA_LOG_LEVEL_INFO:\n'
            '            printf("[MA INFO]: %s", message);\n'
            '            break;\n'
            '        case MA_LOG_LEVEL_WARNING:\n'
            '            printf("[MA WARNING]: %s", message);\n'
            '            break;\n'
            '        case MA_LOG_LEVEL_ERROR:\n'
            '            printf("[MA ERROR]: %s", message);\n'
            '            break;\n'
            '    }\n'
            '\n'
            '    return;\n'
            '}\n'
            '\n'
            'void OnReceiveFrames(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount)\n'
            '{\n'
            '    (void)pDevice;\n'
            '    (void)pOutput;\n'
            '    const float* samples = (const float*)pInput;\n'
            '    if(frameCount > AUDIO_BUFFER_SIZE)\n'
            '    {\n'
            '        if(samples) samples += (frameCount - AUDIO_BUFFER_SIZE) * 2;\n'
            '        frameCount = AUDIO_BUFFER_SIZE;\n'
            '    }\n'
            '    ma_spinlock_lock(&sampleLock);\n'
            '\n'
            '    // Just rotate the buffer; copy existing, append new\n'
            '    float* p = sampleBuf;\n'
            '    for(ma_uint32 i = 0; i < AUDIO_BUFFER_SIZE - frameCount; i++)\n'
            '    {\n'
            '        *(p++) = sampleBuf[i + frameCount];\n'
            '    }\n'
            '    for(ma_uint32 i = 0; i < frameCount; i++)\n'
            '    {\n'
            '        *(p++) = samples ? (samples[i * 2] + samples[i * 2 + 1]) / 2.0f : 0.0f;\n'
            '    }\n'
            '    ma_spinlock_unlock(&sampleLock);\n'
            '}\n'
            '\n'
            'void print_device_id(ma_device_id id, ma_backend backend)\n'
            '{\n'
            '    switch(backend)\n'
            '    {\n'
            '        case ma_backend_wasapi:\n'
            '            wprintf(L"WASAPI ID: %ls\\n", id.wasapi);\n'
            '            break;\n'
            '        case ma_backend_dsound:\n'
            '            printf("DirectSound GUID: ");\n'
            '            for(int i = 0; i < 16; i++)\n'
            '            {\n'
            '                printf("%02X", id.dsound[i]);\n'
            '                if(i < 15)\n'
            '                    printf("-");\n'
            '            }\n'
            '            printf("\\n");\n'
            '            break;\n'
            '        case ma_backend_winmm:\n'
            '            printf("WinMM Device ID: %u\\n", id.winmm);\n'
            '            break;\n'
            '        case ma_backend_coreaudio:\n'
            '            printf("Core Audio Device Name: %s\\n", id.coreaudio);\n'
            '            break;\n'
            '        case ma_backend_sndio:\n'
            '            printf("sndio Device Identifier: %s\\n", id.sndio);\n'
            '            break;\n'
            '        case ma_backend_audio4:\n'
            '            printf("Audio4 Device Path: %s\\n", id.audio4);\n'
            '            break;\n'
            '        case ma_backend_oss:\n'
            '            printf("OSS Device Path: %s\\n", id.oss);\n'
            '            break;\n'
            '        case ma_backend_pulseaudio:\n'
            '            printf("PulseAudio Device Name: %s\\n", id.pulse);\n'
            '            break;\n'
            '        case ma_backend_alsa:\n'
            '            printf("ALSA Device Name: %s\\n", id.alsa);\n'
            '            break;\n'
            '        case ma_backend_jack:\n'
            '            printf("JACK Device ID: %d\\n", id.jack);\n'
            '            break;\n'
            '        case ma_backend_aaudio:\n'
            '            printf("AAudio Device ID: %d\\n", id.aaudio);\n'
            '            break;\n'
            '        case ma_backend_opensl:\n'
            '            printf("OpenSL ES Device ID: %u\\n", id.opensl);\n'
            '            break;\n'
            '        case ma_backend_webaudio:\n'
            '            printf("Web Audio Device ID: %s\\n", id.webaudio);\n'
            '            break;\n'
            '        case ma_backend_custom:\n'
            '            printf("Custom Backend: Integer ID: %d, String: %s, Pointer: %p\\n", id.custom.i, id.custom.s, id.custom.p);\n'
            '            break;\n'
            '        case ma_backend_null:\n'
            '            printf("Null Backend Device ID: %d\\n", id.nullbackend);\n'
            '            break;\n'
            '        default:\n'
            '            printf("Unknown backend\\n");\n'
            '    }\n'
            '}\n'
            '#endif\n',
            'kiss_fftr_cfg fftcfg;\n'
            'float sampleBuf[AUDIO_BUFFER_SIZE];\n'
            '\n'
            '// Feeds `count` mono float samples, already averaged/normalized by the\n'
            '// caller, into the rolling analysis window. Upstream captures these from\n'
            '// a system audio device via a miniaudio callback; this port has none, so\n'
            '// the caller (TIC80.cpp) pushes TIC-80\'s own synthesized PCM here once a\n'
            '// frame instead.\n'
            'void FFT_PushSamples(const float* samples, int count)\n'
            '{\n'
            '    if(count > AUDIO_BUFFER_SIZE)\n'
            '    {\n'
            '        if(samples) samples += (count - AUDIO_BUFFER_SIZE);\n'
            '        count = AUDIO_BUFFER_SIZE;\n'
            '    }\n'
            '\n'
            '    float* p = sampleBuf;\n'
            '    for(int i = 0; i < AUDIO_BUFFER_SIZE - count; i++)\n'
            '    {\n'
            '        *(p++) = sampleBuf[i + count];\n'
            '    }\n'
            '    for(int i = 0; i < count; i++)\n'
            '    {\n'
            '        *(p++) = samples ? samples[i] : 0.0f;\n'
            '    }\n'
            '}\n',
        ),
        (
            'void FFT_EnumerateDevices()\n'
            '{\n'
            '#ifdef TIC80_FFT_UNSUPPORTED\n'
            '    return;\n'
            '#else\n'
            '\n'
            '    ma_context_config context_config = ma_context_config_init();\n'
            '    ma_log log;\n'
            '    ma_log_init(NULL, &log);\n'
            '    ma_log_register_callback(&log, ma_log_callback_init(miniaudioLogCallback, NULL));\n'
            '\n'
            '    context_config.pLog = &log;\n'
            '\n'
            '    ma_result result = ma_context_init(NULL, 0, &context_config, &context);\n'
            '    if(result != MA_SUCCESS)\n'
            '    {\n'
            '        FFT_DebugLog(FFT_LOG_ERROR, "[FFT] Failed to initialize context: %s", ma_result_description(result));\n'
            '        return;\n'
            '    }\n'
            '\n'
            '    FFT_DebugLog(FFT_LOG_INFO, "MAL context initialized, backend is \'%s\'\\n", ma_get_backend_name(context.backend));\n'
            '\n'
            '    ma_device_info* pPlaybackInfos;\n'
            '    ma_uint32 playbackCount;\n'
            '    ma_device_info* pCaptureInfos;\n'
            '    ma_uint32 captureCount;\n'
            '    result = ma_context_get_devices(&context, &pPlaybackInfos, &playbackCount, &pCaptureInfos, &captureCount);\n'
            '    if(result != MA_SUCCESS)\n'
            '    {\n'
            '        FFT_DebugLog(FFT_LOG_ERROR, "Failed to retrieve device information.\\n");\n'
            '        FFT_DebugLog(FFT_LOG_ERROR, "Error: %s\\n", ma_result_description(result));\n'
            '        return;\n'
            '    }\n'
            '\n'
            '    FFT_DebugLog(FFT_LOG_INFO, "Playback Devices\\n");\n'
            '    for(ma_uint32 iDevice = 0; iDevice < playbackCount; ++iDevice)\n'
            '    {\n'
            '        FFT_DebugLog(FFT_LOG_INFO, "    %u: %s\\n", iDevice, pPlaybackInfos[iDevice].name);\n'
            '    }\n'
            '\n'
            '    printf("\\n");\n'
            '\n'
            '    FFT_DebugLog(FFT_LOG_INFO, "Capture Devices\\n");\n'
            '    for(ma_uint32 iDevice = 0; iDevice < captureCount; ++iDevice)\n'
            '    {\n'
            '        FFT_DebugLog(FFT_LOG_INFO, "    %u: %s\\n", iDevice, pCaptureInfos[iDevice].name);\n'
            '    }\n'
            '\n'
            '    printf("\\n");\n'
            '\n'
            '    return;\n'
            '#endif\n'
            '}\n',
            'void FFT_EnumerateDevices()\n'
            '{\n'
            '    // No system audio device to enumerate on this port - see FFT_PushSamples().\n'
            '}\n',
        ),
        (
            'bool FFT_Open(bool CapturePlaybackDevices, const char* CaptureDeviceSearchString)\n'
            '{\n'
            '#ifdef TIC80_FFT_UNSUPPORTED\n'
            '    (void)CapturePlaybackDevices;\n'
            '    (void)CaptureDeviceSearchString;\n'
            '    return true;\n'
            '#else\n'
            '\n'
            '    memset(sampleBuf, 0, sizeof sampleBuf);\n'
            '\n'
            '    fftcfg = kiss_fftr_alloc(FFT_SIZE * 2, false, NULL, NULL);\n'
            '\n'
            '    ma_context_config context_config = ma_context_config_init();\n'
            '    ma_log log;\n'
            '    ma_log_init(NULL, &log);\n'
            '    ma_log_register_callback(&log, ma_log_callback_init(miniaudioLogCallback, NULL));\n'
            '\n'
            '    context_config.pLog = &log;\n'
            '\n'
            '    ma_result result = ma_context_init(NULL, 0, &context_config, &context);\n'
            '    if(result != MA_SUCCESS)\n'
            '    {\n'
            '        FFT_DebugLog(FFT_LOG_ERROR, "Failed to initialize context: %d", result);\n'
            '        return false;\n'
            '    }\n'
            '\n'
            '    FFT_DebugLog(FFT_LOG_INFO, "MAL context initialized, backend is \'%s\'\\n", ma_get_backend_name(context.backend));\n'
            '\n'
            '    ma_device_info* pPlaybackInfos;\n'
            '    ma_uint32 playbackCount;\n'
            '    ma_device_info* pCaptureInfos;\n'
            '    ma_uint32 captureCount;\n'
            '    result = ma_context_get_devices(&context, &pPlaybackInfos, &playbackCount, &pCaptureInfos, &captureCount);\n'
            '    if(result != MA_SUCCESS)\n'
            '    {\n'
            '        FFT_DebugLog(FFT_LOG_ERROR, "Failed to retrieve device information.\\n");\n'
            '        FFT_DebugLog(FFT_LOG_ERROR, "Error: %s\\n", ma_result_description(result));\n'
            '        return false;\n'
            '    }\n'
            '\n'
            '    FFT_DebugLog(FFT_LOG_INFO, "Playback Devices\\n");\n'
            '    for(ma_uint32 iDevice = 0; iDevice < playbackCount; ++iDevice)\n'
            '    {\n'
            '        FFT_DebugLog(FFT_LOG_INFO, "    %u: %s\\n", iDevice, pPlaybackInfos[iDevice].name);\n'
            '    }\n'
            '\n'
            '    FFT_DebugLog(FFT_LOG_INFO, "\\n");\n'
            '\n'
            '    FFT_DebugLog(FFT_LOG_INFO, "Capture Devices\\n");\n'
            '    for(ma_uint32 iDevice = 0; iDevice < captureCount; ++iDevice)\n'
            '    {\n'
            '        FFT_DebugLog(FFT_LOG_INFO, "    %u: %s\\n", iDevice, pCaptureInfos[iDevice].name);\n'
            '    }\n'
            '\n'
            '    FFT_DebugLog(FFT_LOG_INFO, "\\n");\n'
            '\n'
            '    // only available on Windows\n'
            '    bool useLoopback = (ma_is_loopback_supported(context.backend) && CapturePlaybackDevices);\n'
            '    FFT_DebugLog(FFT_LOG_INFO, "Miniaudio loopback support (WASAPI only!): %s, Use loopback: %s\\n", ma_is_loopback_supported(context.backend) ? "Yes" : "No", useLoopback ? "Yes" : "No");\n'
            '\n'
            '    ma_device_id* TargetDevice = NULL;\n'
            '    if(CaptureDeviceSearchString && strlen(CaptureDeviceSearchString) > 0)\n'
            '    {\n'
            '        if(useLoopback)\n'
            '        {\n'
            '            for(ma_uint32 iDevice = 0; iDevice < playbackCount; ++iDevice)\n'
            '            {\n'
            '                char* DeviceName = pPlaybackInfos[iDevice].name;\n'
            '                if(strstr(DeviceName, CaptureDeviceSearchString) != NULL)\n'
            '                {\n'
            '                    FFT_DebugLog(FFT_LOG_INFO, "Using playback device %s for config\\n", DeviceName);\n'
            '                    TargetDevice = &pPlaybackInfos[iDevice].id;\n'
            '                    print_device_id(*TargetDevice, context.backend);\n'
            '                    FFT_DebugLog(FFT_LOG_INFO, "Selected Device ID logged above.\\n");\n'
            '                    break;\n'
            '                }\n'
            '            }\n'
            '        }\n'
            '        else\n'
            '        {\n'
            '            for(ma_uint32 iDevice = 0; iDevice < captureCount; ++iDevice)\n'
            '            {\n'
            '                char* DeviceName = pCaptureInfos[iDevice].name;\n'
            '                if(strstr(DeviceName, CaptureDeviceSearchString) != NULL)\n'
            '                {\n'
            '                    FFT_DebugLog(FFT_LOG_INFO, "Using capture device %s for config\\n", DeviceName);\n'
            '                    TargetDevice = &pCaptureInfos[iDevice].id;\n'
            '                    print_device_id(*TargetDevice, context.backend);\n'
            '                    FFT_DebugLog(FFT_LOG_INFO, "Selected Device ID logged above.\\n");\n'
            '                    break;\n'
            '                }\n'
            '            }\n'
            '        }\n'
            '    }\n'
            '\n'
            '    ma_device_config config = {0};\n'
            '\n'
            '    config = ma_device_config_init(useLoopback ? ma_device_type_loopback : ma_device_type_capture);\n'
            '    config.capture.pDeviceID = TargetDevice;\n'
            '    config.capture.format = ma_format_f32;\n'
            '    config.capture.channels = 2;\n'
            '    config.sampleRate = 44100;\n'
            '    config.dataCallback = OnReceiveFrames;\n'
            '    config.pUserData = NULL;\n'
            '\n'
            '    result = ma_device_init(&context, &config, &captureDevice);\n'
            '    if(result != MA_SUCCESS)\n'
            '    {\n'
            '        ma_context_uninit(&context);\n'
            '        FFT_DebugLog(FFT_LOG_ERROR, "Failed to initialize capture device: %d\\n", result);\n'
            '        return false;\n'
            '    }\n'
            '\n'
            '    result = ma_device_start(&captureDevice);\n'
            '    if(result != MA_SUCCESS)\n'
            '    {\n'
            '        ma_device_uninit(&captureDevice);\n'
            '        ma_context_uninit(&context);\n'
            '        FFT_DebugLog(FFT_LOG_ERROR, "Failed to start capture device: %d\\n", result);\n'
            '        return false;\n'
            '    }\n'
            '\n'
            '    FFT_DebugLog(FFT_LOG_INFO, "Capturing %s\\n", captureDevice.capture.name);\n'
            '\n'
            '    fftEnabled = true;\n'
            '    if(!VQT_Open())\n'
            '        FFT_DebugLog(FFT_LOG_WARNING, "VQT initialization failed; FFT remains available\\n");\n'
            '    return true;\n'
            '#endif\n'
            '}\n',
            'bool FFT_Open(bool CapturePlaybackDevices, const char* CaptureDeviceSearchString)\n'
            '{\n'
            '    (void)CapturePlaybackDevices;\n'
            '    (void)CaptureDeviceSearchString;\n'
            '\n'
            '    memset(sampleBuf, 0, sizeof sampleBuf);\n'
            '    fftcfg = kiss_fftr_alloc(FFT_SIZE * 2, false, NULL, NULL);\n'
            '\n'
            '    fftEnabled = true;\n'
            '    if(!VQT_Open())\n'
            '        FFT_DebugLog(FFT_LOG_WARNING, "VQT initialization failed; FFT remains available\\n");\n'
            '    return true;\n'
            '}\n',
        ),
        (
            'void FFT_Close()\n'
            '{\n'
            '#ifdef TIC80_FFT_UNSUPPORTED\n'
            '    return;\n'
            '#else\n'
            '\n'
            '    VQT_Close();\n'
            '    ma_device_stop(&captureDevice);\n'
            '    ma_device_uninit(&captureDevice);\n'
            '    ma_context_uninit(&context);\n'
            '    kiss_fft_free(fftcfg);\n'
            '    fftEnabled = false;\n'
            '#endif\n'
            '}\n',
            'void FFT_Close()\n'
            '{\n'
            '    VQT_Close();\n'
            '    kiss_fft_free(fftcfg);\n'
            '    fftEnabled = false;\n'
            '}\n',
        ),
        (
            'void FFT_GetFFT(float* _samples)\n'
            '{\n'
            '#ifdef TIC80_FFT_UNSUPPORTED\n'
            '    (void)_samples;\n'
            '    return;\n'
            '#else\n'
            '\n'
            '    kiss_fft_cpx out[FFT_SIZE + 1];\n',
            'void FFT_GetFFT(float* _samples)\n'
            '{\n'
            '    kiss_fft_cpx out[FFT_SIZE + 1];\n',
        ),
        (
            '        fftSmoothingData[i] = fftSmoothingData[i] * fFFTSmoothingFactor + (1 - fFFTSmoothingFactor) * _samples[i];\n'
            '    }\n'
            '\n'
            '    return;\n'
            '#endif\n'
            '}\n',
            '        fftSmoothingData[i] = fftSmoothingData[i] * fFFTSmoothingFactor + (1 - fFFTSmoothingFactor) * _samples[i];\n'
            '    }\n'
            '}\n',
        ),
        (
            'static double fft(s32 startFreq, s32 endFreq, bool smoothing, bool raw)\n'
            '{\n'
            '#ifdef TIC80_FFT_UNSUPPORTED\n'
            '    (void)startFreq;\n'
            '    (void)endFreq;\n'
            '    (void)smoothing;\n'
            '    (void)raw;\n'
            '    return 0.0;\n'
            '#else\n'
            '    if(!fftEnabled)\n',
            'static double fft(s32 startFreq, s32 endFreq, bool smoothing, bool raw)\n'
            '{\n'
            '    if(!fftEnabled)\n',
        ),
        (
            '        double sum = 0.0;\n'
            '        for(int i = startFreq; i <= endFreq; i++)\n'
            '        {\n'
            '            sum += data[i];\n'
            '        }\n'
            '        return sum;\n'
            '    }\n'
            '#endif\n'
            '}\n'
            '\n'
            'double tic_api_fft(tic_mem* memory, s32 startFreq, s32 endFreq)\n'
            '{\n'
            '    (void)memory;\n'
            '#ifdef TIC80_FFT_UNSUPPORTED\n'
            '    (void)startFreq;\n'
            '    (void)endFreq;\n'
            '    return 0.0;\n'
            '#else\n'
            '    return fft(startFreq, endFreq, false, false);\n'
            '#endif\n'
            '}\n'
            '\n'
            'double tic_api_ffts(tic_mem* memory, s32 startFreq, s32 endFreq)\n'
            '{\n'
            '    (void)memory;\n'
            '#ifdef TIC80_FFT_UNSUPPORTED\n'
            '    (void)startFreq;\n'
            '    (void)endFreq;\n'
            '    return 0.0;\n'
            '#else\n'
            '    return fft(startFreq, endFreq, true, false);\n'
            '#endif\n'
            '}\n'
            '\n'
            'void FFT_CopyAudio(float* samples, int count)\n'
            '{\n'
            '#ifndef TIC80_FFT_UNSUPPORTED\n'
            '    if(count <= 0 || count > AUDIO_BUFFER_SIZE) return;\n'
            '    ma_spinlock_lock(&sampleLock);\n'
            '    memcpy(samples, sampleBuf + AUDIO_BUFFER_SIZE - count, count * sizeof(float));\n'
            '    ma_spinlock_unlock(&sampleLock);\n'
            '#else\n'
            '    (void)samples;\n'
            '    (void)count;\n'
            '#endif\n'
            '}\n',
            '        double sum = 0.0;\n'
            '        for(int i = startFreq; i <= endFreq; i++)\n'
            '        {\n'
            '            sum += data[i];\n'
            '        }\n'
            '        return sum;\n'
            '    }\n'
            '}\n'
            '\n'
            'double tic_api_fft(tic_mem* memory, s32 startFreq, s32 endFreq)\n'
            '{\n'
            '    (void)memory;\n'
            '    return fft(startFreq, endFreq, false, false);\n'
            '}\n'
            '\n'
            'double tic_api_ffts(tic_mem* memory, s32 startFreq, s32 endFreq)\n'
            '{\n'
            '    (void)memory;\n'
            '    return fft(startFreq, endFreq, true, false);\n'
            '}\n'
            '\n'
            'void FFT_CopyAudio(float* samples, int count)\n'
            '{\n'
            '    if(count <= 0 || count > AUDIO_BUFFER_SIZE) return;\n'
            '    memcpy(samples, sampleBuf + AUDIO_BUFFER_SIZE - count, count * sizeof(float));\n'
            '}\n',
        ),
    ],
    "src/ext/fft.h": [
        # Wrap all declarations in #ifdef __cplusplus so the header is
        # includable from C++ without an extern "C" { } wrapper at every
        # call site.
        (
            '#pragma once\n'
            '#include <stdbool.h>\n',
            '#pragma once\n'
            '#include <stdbool.h>\n'
            '\n'
            '#ifdef __cplusplus\n'
            'extern "C" {\n'
            '#endif\n',
        ),
        (
            '// Copy the latest mono capture samples for spectral analysis.\n'
            'void FFT_CopyAudio(float* samples, int count);\n',
            '// Copy the latest mono capture samples for spectral analysis.\n'
            'void FFT_CopyAudio(float* samples, int count);\n'
            '\n'
            '// Feeds mono float samples (already averaged/normalized to [-1, 1]) into\n'
            '// the rolling analysis window - see fft.c\'s own comment on this function\n'
            '// for why this replaces upstream\'s miniaudio capture-device callback.\n'
            'void FFT_PushSamples(const float* samples, int count);\n'
            '\n'
            '#ifdef __cplusplus\n'
            '}\n'
            '#endif\n',
        ),
    ],
}

# src/api/lua.c bakes 14 built-in demo carts into the binary via
# `#include "../build/assets/*.tic.dat"` (generated at TIC-80 build time by
# assets.sh) so the desktop app has something to show with no cart loaded.
# Pointless bloat for an embedded cart *player*, and those generated .dat
# files don't exist outside a full TIC-80 build anyway, so they are removed
# here rather than vendored. Each regex is required to match exactly once;
# if upstream restructures this, the script aborts instead of silently
# dropping something else.
# core/draw.c declares `static double ZBuffer[TIC80_WIDTH * TIC80_HEIGHT]`
# (261 KB) as a plain static array - fine on desktop, but alone more than
# half of an ESP32-S3's ~512 KB of internal SRAM, which this port cannot
# spare (see README's PSRAM requirement - that's for the ~2-3 MB *heap*
# allocation tic80_create() makes, which is a separate budget from static
# SRAM). This turns it into a lazily heap-allocated buffer instead (same
# lifetime/zero-init-on-first-use behavior, just allocated once on first
# touch rather than reserved for the process lifetime) - which, under a
# PSRAM-enabled ESP32 Arduino build, lands in PSRAM rather than SRAM. Each
# replacement is required to match exactly once.
DRAW_C_ZBUFFER_TRANSFORMS = [
    (
        "static double ZBuffer[TIC80_WIDTH * TIC80_HEIGHT];",
        "// Arduino port: heap-allocated (lazily, on first use), not a "
        "static array - see migrate_from_tic80.py's DRAW_C_ZBUFFER_TRANSFORMS.\n"
        "static double* ZBuffer = NULL;\n"
        "static double* zbuffer(void)\n"
        "{\n"
        "    if(!ZBuffer) ZBuffer = (double*)calloc(TIC80_WIDTH * TIC80_HEIGHT, sizeof(double));\n"
        "    return ZBuffer;\n"
        "}",
    ),
    ("ZEROMEM(ZBuffer);",
     "memset(zbuffer(), 0, sizeof(double) * TIC80_WIDTH * TIC80_HEIGHT);"),
    ("memset(&ZBuffer[y * TIC80_WIDTH + x], 0, sizeof(double) * (size_t)width);",
     "memset(&zbuffer()[y * TIC80_WIDTH + x], 0, sizeof(double) * (size_t)width);"),
    ("if(ZBuffer[pixel] < vars->z)", "if(zbuffer()[pixel] < vars->z)"),
    ("ZBuffer[pixel] = vars->z;", "zbuffer()[pixel] = vars->z;"),
]


def apply_draw_c_zbuffer_transform(content: str) -> str:
    for old, new in DRAW_C_ZBUFFER_TRANSFORMS:
        count = content.count(old)
        if count != 1:
            raise RuntimeError(
                f"ZBuffer de-staticization expected exactly one occurrence "
                f"of {old!r} in src/core/draw.c, found {count}. Upstream "
                f"has likely changed - update DRAW_C_ZBUFFER_TRANSFORMS in "
                f"{Path(__file__).name}."
            )
        content = content.replace(old, new)
    return content


LUA_DEMO_TRANSFORMS = [
    (
        re.compile(
            r"static const u8 DemoRom\[\].*?"
            r"(?=TIC_EXPORT const tic_script EXPORT_SCRIPT\(Lua\))",
            re.S,
        ),
        "",
    ),
    (
        re.compile(r'\.demo = \{DemoRom, sizeof DemoRom, NULL\},'),
        ".demo = {0},",
    ),
    (
        re.compile(r'\.mark = \{MarkRom, sizeof MarkRom, "luamark\.tic"\},'),
        ".mark = {0},",
    ),
    (
        re.compile(r'\.demos = \(struct tic_demo\[\]\)\{.*?\},\n\};', re.S),
        ".demos = NULL,\n};",
    ),
]

# Same rationale as LUA_DEMO_TRANSFORMS above: src/api/fennel.c bakes in one
# built-in demo cart the same way (via a generated .tic.dat that doesn't
# exist outside a full TIC-80 build), removed here rather than vendored.
FENNEL_DEMO_TRANSFORMS = [
    (
        re.compile(
            r"static const u8 DemoRom\[\].*?"
            r"(?=TIC_EXPORT const tic_script EXPORT_SCRIPT\(Fennel\))",
            re.S,
        ),
        "",
    ),
    (
        re.compile(r'\.demo = \{DemoRom, sizeof DemoRom, NULL\},'),
        ".demo = {0},",
    ),
]

# Same again for src/api/moonscript.c, which bakes in a demo cart *and* a
# "mark" cart (both via generated .tic.dat files) right next to each other.
MOON_DEMO_TRANSFORMS = [
    (
        re.compile(
            r"static const u8 DemoRom\[\].*?"
            r"(?=TIC_EXPORT const tic_script EXPORT_SCRIPT\(Moon\))",
            re.S,
        ),
        "",
    ),
    (
        re.compile(r'\.demo = \{DemoRom, sizeof DemoRom, NULL\},'),
        ".demo = {0},",
    ),
    (
        re.compile(r'\.mark = \{MarkRom, sizeof MarkRom, "moonmark\.tic"\},'),
        ".mark = {0},",
    ),
]

# ---------------------------------------------------------------------------
# Authored replacements for the two upstream files this port drops, because
# their real implementation needs zlib/libpng - too heavy a dependency chain
# to pull in just for the PNG-cart-sharing format and a deprecated cart
# compression scheme. Both keep the exact upstream function signatures (see
# src/zip.c and src/ext/png.h), so cart.c/tools.c compile and link
# unmodified. Decompression (needed by both) is real, backed by
# TIC_INFLATE_C/H - a from-scratch, dependency-free zlib-compatible
# *inflate* (RFC 1950/1951), decompression only; this port never needs to
# *write* a zip-chunked cart or a PNG cart, so tic_tool_zip() (compression)
# and PNG image encoding stay no-ops.
# ---------------------------------------------------------------------------
TIC_INFLATE_H = """\
// Arduino port of TIC-80: from-scratch, dependency-free, decompress-only
// zlib-compatible (RFC 1950 wrapper around RFC 1951 DEFLATE) inflate -
// backs STUB_ZIP_C's tic_tool_unzip() (see migrate_from_tic80.py), used for
// the legacy CHUNK_CODE_ZIP cart chunk and PNG-wrapped carts' "caRt" chunk
// (see STUB_PNG_C). Not a general-purpose zlib replacement: no compression
// (this port never needs to write a compressed cart), and the trailing
// Adler-32 checksum is not verified (a corrupt cart fails to parse as a
// cart anyway once decompressed).
// Regenerated by tools/migrate_from_tic80.py - do not edit by hand.
#pragma once

#include <stddef.h>
#include <stdint.h>

/// Decompresses a zlib-wrapped DEFLATE stream src[0..srcLen) into
/// dst[0..dstCap). Returns the number of bytes written, or 0 if the input
/// is malformed/truncated or the output would exceed dstCap.
size_t tic_inflate_zlib(uint8_t* dst, size_t dstCap, const uint8_t* src, size_t srcLen);
"""

TIC_INFLATE_C = """\
// Arduino port of TIC-80: see tic_inflate.h.
// Regenerated by tools/migrate_from_tic80.py - do not edit by hand.
#include "tic_inflate.h"

typedef struct {
    const uint8_t* data;
    size_t len;
    size_t pos;
    uint32_t bitbuf;
    int bitcnt;
    int error;
} BitReader;

static int getBit(BitReader* br) {
    if (br->bitcnt == 0) {
        if (br->pos >= br->len) { br->error = 1; return 0; }
        br->bitbuf = br->data[br->pos++];
        br->bitcnt = 8;
    }
    int bit = (int)(br->bitbuf & 1);
    br->bitbuf >>= 1;
    br->bitcnt--;
    return bit;
}

static uint32_t getBits(BitReader* br, int n) {
    uint32_t val = 0;
    for (int i = 0; i < n; i++) val |= ((uint32_t)getBit(br)) << i;
    return val;
}

#define MAXBITS 15
#define MAXLITLEN 288
#define MAXDIST 30

// Canonical Huffman decode table: counts[len] = how many codes have that
// length, symbols[] holds the symbols sorted by (length, symbol) - the
// classic compact representation (see e.g. zlib's puff.c) that avoids a
// full lookup table.
typedef struct {
    uint16_t counts[MAXBITS + 1];
    uint16_t symbols[MAXLITLEN];
} Huffman;

static void buildHuffman(Huffman* h, const uint8_t* lengths, int n) {
    int i;
    for (i = 0; i <= MAXBITS; i++) h->counts[i] = 0;
    for (i = 0; i < n; i++) h->counts[lengths[i]]++;
    h->counts[0] = 0;

    uint16_t offs[MAXBITS + 1];
    offs[0] = 0;
    for (i = 0; i < MAXBITS; i++) offs[i + 1] = (uint16_t)(offs[i] + h->counts[i]);

    for (i = 0; i < n; i++) {
        if (lengths[i] != 0) h->symbols[offs[lengths[i]]++] = (uint16_t)i;
    }
}

static int decodeSymbol(BitReader* br, const Huffman* h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= MAXBITS; len++) {
        code |= getBit(br);
        if (br->error) return -1;
        int count = h->counts[len];
        if (code - first < count) return h->symbols[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

static void buildFixedLitLen(Huffman* h) {
    uint8_t lengths[MAXLITLEN];
    int sym = 0;
    for (; sym < 144; sym++) lengths[sym] = 8;
    for (; sym < 256; sym++) lengths[sym] = 9;
    for (; sym < 280; sym++) lengths[sym] = 7;
    for (; sym < 288; sym++) lengths[sym] = 8;
    buildHuffman(h, lengths, 288);
}

static void buildFixedDist(Huffman* h) {
    uint8_t lengths[MAXDIST];
    for (int i = 0; i < MAXDIST; i++) lengths[i] = 5;
    buildHuffman(h, lengths, MAXDIST);
}

static const uint16_t LENGTH_BASE[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint8_t LENGTH_EXTRA[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint16_t DIST_BASE[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t DIST_EXTRA[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
static const uint8_t CLEN_ORDER[19] = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

typedef struct {
    uint8_t* dst;
    size_t cap;
    size_t pos;
    int error;
} OutBuf;

static void putByte(OutBuf* ob, uint8_t b) {
    if (ob->pos >= ob->cap) { ob->error = 1; return; }
    ob->dst[ob->pos++] = b;
}

static int inflateBlockData(BitReader* br, OutBuf* ob, const Huffman* lit, const Huffman* dist) {
    for (;;) {
        int sym = decodeSymbol(br, lit);
        if (sym < 0) return -1;
        if (sym < 256) {
            putByte(ob, (uint8_t)sym);
            if (ob->error) return -1;
        } else if (sym == 256) {
            return 0;
        } else {
            sym -= 257;
            if (sym >= 29) return -1;
            uint32_t length = LENGTH_BASE[sym] + getBits(br, LENGTH_EXTRA[sym]);
            if (br->error) return -1;
            int dsym = decodeSymbol(br, dist);
            if (dsym < 0 || dsym >= 30) return -1;
            uint32_t distance = DIST_BASE[dsym] + getBits(br, DIST_EXTRA[dsym]);
            if (br->error) return -1;
            if (distance == 0 || distance > ob->pos) return -1;
            for (uint32_t i = 0; i < length; i++) {
                putByte(ob, ob->dst[ob->pos - distance]);
                if (ob->error) return -1;
            }
        }
    }
}

static int inflateDynamicBlock(BitReader* br, OutBuf* ob) {
    uint32_t hlit = getBits(br, 5) + 257;
    uint32_t hdist = getBits(br, 5) + 1;
    uint32_t hclen = getBits(br, 4) + 4;
    if (br->error) return -1;

    uint8_t clenLengths[19] = {0};
    for (uint32_t i = 0; i < hclen; i++) clenLengths[CLEN_ORDER[i]] = (uint8_t)getBits(br, 3);
    if (br->error) return -1;

    Huffman clenHuff;
    buildHuffman(&clenHuff, clenLengths, 19);

    uint8_t lengths[MAXLITLEN + MAXDIST] = {0};
    uint32_t total = hlit + hdist;
    if (total > MAXLITLEN + MAXDIST) return -1;

    uint32_t n = 0;
    while (n < total) {
        int sym = decodeSymbol(br, &clenHuff);
        if (sym < 0) return -1;
        if (sym < 16) {
            lengths[n++] = (uint8_t)sym;
        } else if (sym == 16) {
            if (n == 0) return -1;
            uint8_t prev = lengths[n - 1];
            uint32_t rep = getBits(br, 2) + 3;
            if (br->error || n + rep > total) return -1;
            while (rep--) lengths[n++] = prev;
        } else if (sym == 17) {
            uint32_t rep = getBits(br, 3) + 3;
            if (br->error || n + rep > total) return -1;
            while (rep--) lengths[n++] = 0;
        } else if (sym == 18) {
            uint32_t rep = getBits(br, 7) + 11;
            if (br->error || n + rep > total) return -1;
            while (rep--) lengths[n++] = 0;
        } else {
            return -1;
        }
    }

    Huffman lit, dist;
    buildHuffman(&lit, lengths, (int)hlit);
    buildHuffman(&dist, lengths + hlit, (int)hdist);
    return inflateBlockData(br, ob, &lit, &dist);
}

static int inflateStoredBlock(BitReader* br, OutBuf* ob) {
    br->bitcnt = 0;  // discard any partial byte - stored blocks are byte-aligned
    if (br->pos + 4 > br->len) return -1;
    uint16_t len = (uint16_t)(br->data[br->pos] | (br->data[br->pos + 1] << 8));
    uint16_t nlen = (uint16_t)(br->data[br->pos + 2] | (br->data[br->pos + 3] << 8));
    br->pos += 4;
    if ((uint16_t)(~len) != nlen) return -1;
    if (br->pos + len > br->len) return -1;
    for (uint16_t i = 0; i < len; i++) {
        putByte(ob, br->data[br->pos + i]);
        if (ob->error) return -1;
    }
    br->pos += len;
    return 0;
}

static int inflateRaw(const uint8_t* src, size_t srcLen, OutBuf* ob) {
    BitReader br = {src, srcLen, 0, 0, 0, 0};
    int final;
    do {
        final = getBit(&br);
        if (br.error) return -1;
        uint32_t btype = getBits(&br, 2);
        if (br.error) return -1;

        int rc;
        if (btype == 0) {
            rc = inflateStoredBlock(&br, ob);
        } else if (btype == 1) {
            Huffman lit, dist;
            buildFixedLitLen(&lit);
            buildFixedDist(&dist);
            rc = inflateBlockData(&br, ob, &lit, &dist);
        } else if (btype == 2) {
            rc = inflateDynamicBlock(&br, ob);
        } else {
            return -1;
        }
        if (rc != 0) return -1;
    } while (!final);
    return 0;
}

size_t tic_inflate_zlib(uint8_t* dst, size_t dstCap, const uint8_t* src, size_t srcLen) {
    if (srcLen < 2) return 0;
    uint8_t cmf = src[0];
    uint8_t flg = src[1];
    if ((cmf & 0x0F) != 8) return 0;  // only the "deflate" CM is valid in zlib

    size_t offset = 2;
    if (flg & 0x20) {  // FDICT: a 4-byte preset dictionary id follows the header
        if (srcLen < offset + 4) return 0;
        offset += 4;
    }

    OutBuf ob = {dst, dstCap, 0, 0};
    if (inflateRaw(src + offset, srcLen - offset, &ob) != 0) return 0;
    if (ob.error) return 0;
    return ob.pos;
}
"""

STUB_ZIP_C = """\
// Arduino port of TIC-80: zlib-free replacement for src/zip.c, backed by
// tic_inflate.h's dependency-free inflate instead (see migrate_from_tic80.py).
//
// Upstream's tic_tool_zip/unzip wrap zlib's compress2/uncompress. This port
// drops zlib itself (and libpng, which also needs it - see png.c) but keeps
// real decompression: tic_tool_unzip() backs the deprecated CHUNK_CODE_ZIP
// cart chunk and (via png.c's "caRt"-chunk scan) PNG-wrapped carts.
// tic_tool_zip() (compression) stays a stub - this port never needs to
// write a compressed cart.
// Regenerated by tools/migrate_from_tic80.py - do not edit by hand.

#include "tic_inflate.h"
#include "tools.h"

u32 tic_tool_zip(void* dest, s32 destSize, const void* source, s32 size)
{
    (void)dest;
    (void)destSize;
    (void)source;
    (void)size;
    return 0;
}

u32 tic_tool_unzip(void* dest, s32 destSize, const void* source, s32 size)
{
    if(dest == NULL || destSize <= 0 || source == NULL || size <= 0)
        return 0;

    return (u32)tic_inflate_zlib((uint8_t*)dest, (size_t)destSize, (const uint8_t*)source, (size_t)size);
}
"""

STUB_RUNTIME_VERSIONS_H = """\
// Arduino port of TIC-80: hand-filled replacement for the file upstream's
// CMake generates from cmake/runtime_versions.h.in (it stamps in each
// scripting engine's version string, detected from the vendored source of
// whichever engines are enabled). This port only vendors Lua, Fennel and
// MoonScript (see TIC_BUILD_WITH_LUA/FENNEL/MOON in tic_arduino_defines.h),
// and script.c only reads the macro for an engine that's actually compiled
// in, so every other engine's macro below is just a placeholder - never
// read, but still required to exist so script.c's LangRuntimeVersions
// table parses.
// Regenerated by tools/migrate_from_tic80.py - do not edit by hand.
#pragma once

#define TIC_RUNTIME_VERSION_LUA "Lua 5.3.6"
#define TIC_RUNTIME_VERSION_RUBY "not built"
#define TIC_RUNTIME_VERSION_JS "not built"
// vendor/fennel/fennel.lua's own `local version = "1.5.0"`.
#define TIC_RUNTIME_VERSION_FENNEL {fennel_version}
// vendor/moonscript has no version string of its own to read (unlike
// Fennel/Lua) - just note it's the vendored snapshot.
#define TIC_RUNTIME_VERSION_MOON {moon_version}
#define TIC_RUNTIME_VERSION_YUE "not built"
#define TIC_RUNTIME_VERSION_SCHEME "not built"
#define TIC_RUNTIME_VERSION_SQUIRREL "not built"
#define TIC_RUNTIME_VERSION_WREN "not built"
#define TIC_RUNTIME_VERSION_WASM "not built"
#define TIC_RUNTIME_VERSION_JANET "not built"
#define TIC_RUNTIME_VERSION_PYTHON "not built"
#define TIC_RUNTIME_VERSION_MINISCRIPT "not built"
#define TIC_RUNTIME_VERSION_FORTH "not built"
#define TIC_RUNTIME_VERSION_GRAVITY "not built"
"""

STUB_PNG_C = """\
// Arduino port of TIC-80: libpng-free replacement for src/ext/png.c.
//
// Upstream implements this on top of libpng, used for PNG-wrapped ".tic"
// carts (a cart saved inside a screenshot PNG, a format some cart sharing
// sites use - tic80.com's own export defaults to it) and for the studio's
// own screenshot/cover export - this build only needs the cart-loading
// half (cart.c's getRawCartFromPng() only calls png_decode()/png_create()).
//
// A cart-bearing PNG stores the cart's zlib-compressed bytes verbatim in a
// custom ancillary chunk named "caRt" (see upstream's EXTRA_CHUNK), appended
// after the image data - finding it is a plain PNG *chunk* scan (8-byte
// signature, then length/type/data/CRC chunks), no image decoding and so
// no libpng/zlib-the-library needed; only the chunk's own payload needs
// decompressing, via tic_inflate.h's dependency-free inflate (same one
// STUB_ZIP_C's tic_tool_unzip() uses - see migrate_from_tic80.py).
//
// Not supported: upstream's steganography fallback (cart bytes hidden in
// the image's pixel data, used when a cart doesn't fit in a chunk, or by
// carts exported by much older TIC-80 versions) - that needs real PNG
// image decoding (IDAT -> zlib inflate -> per-scanline unfiltering), which
// this stub does not implement. Such a PNG simply loads as an empty cart
// (no crash) - load a plain .tic binary cart, or one using the modern
// chunk-based PNG export, instead.
// Regenerated by tools/migrate_from_tic80.py - do not edit by hand.

#include "png.h"
#include "tic_inflate.h"

#include <stdlib.h>
#include <string.h>

png_buffer png_create(s32 size)
{
    png_buffer buf = {0};
    buf.data = (u8*)malloc(size);
    if(buf.data)
    {
        memset(buf.data, 0, size);
        buf.size = size;
    }
    return buf;
}

png_img png_read(png_buffer buf, png_buffer* cart)
{
    (void)buf;
    (void)cart;
    png_img img = {0};
    return img;
}

png_buffer png_write(png_img src, png_buffer cart)
{
    (void)src;
    return cart;
}

png_buffer png_encode(png_buffer cover, png_buffer cart)
{
    (void)cart;
    return cover;
}

static const u8 PNG_SIGNATURE[8] = {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a};

// Finds the raw (still zlib-compressed) bytes of the PNG's "caRt" chunk, if
// any - that's what getRawCartFromPng() in cart.c then feeds through
// tic_tool_unzip() to get the actual cart. Returns {0} if `cover` isn't a
// PNG, or has no such chunk (including a steganography-only PNG cart, see
// this file's header comment).
png_buffer png_decode(png_buffer cover)
{
    png_buffer none = {0};

    if(cover.data == NULL || cover.size < 8 || memcmp(cover.data, PNG_SIGNATURE, 8) != 0)
        return none;

    s32 pos = 8;
    while(pos + 8 <= cover.size)
    {
        const u8* lenBytes = cover.data + pos;
        u32 len = ((u32)lenBytes[0] << 24) | ((u32)lenBytes[1] << 16) |
                  ((u32)lenBytes[2] << 8) | (u32)lenBytes[3];
        const u8* type = cover.data + pos + 4;
        const u8* data = cover.data + pos + 8;

        // 64-bit so a corrupt/adversarial huge `len` can't wrap this back
        // into range - just treat it as "chunk doesn't fit" and bail out.
        if((s64)pos + 8 + (s64)len + 4 > (s64)cover.size)
            break;

        if(memcmp(type, "caRt", 4) == 0)
        {
            png_buffer out = {0};
            out.data = (u8*)malloc(len ? len : 1);
            if(out.data)
            {
                memcpy(out.data, data, len);
                out.size = (s32)len;
            }
            return out;
        }

        if(memcmp(type, "IEND", 4) == 0)
            break;

        pos += 8 + (s32)len + 4; // length + type + data + CRC
    }

    return none;
}
"""

# Force-included (by prepending to every generated .c file) ahead of
# anything else in that file, so the conditional compilation inside the
# vendored TIC-80 sources (script.c's engine selection, lua.c's
# TIC_RUNTIME_STATIC branch, ...) sees these no matter what the file's own
# first #include is.
ARDUINO_DEFINES_HEADER = """\
// Regenerated by tools/migrate_from_tic80.py - do not edit by hand.
// Forced into every vendored TIC-80 .c file (see migrate_from_tic80.py's
// BUILD_DEFINES_PREAMBLE) so these are visible regardless of include order.
#pragma once

// Compile in the Lua script engine (see src/script.c), plus (unless
// disabled with --no-fennel/--no-moonscript - see migrate_from_tic80.py's
// --help) Fennel and MoonScript, which both compile to and run on this
// same Lua VM (see FENNEL_API_SOURCES/MOON_API_SOURCES above), so no other
// engine's runtime is vendored here. Fennel and MoonScript together add
// roughly 400 KB of flash (their compilers, each vendored upstream as a
// big embedded Lua-source byte array) - on a board without a lot of flash
// to spare, disabling one or both (and re-running this script) may be the
// difference between fitting and not; see README's board-settings section.
#define TIC_BUILD_WITH_LUA 1
#define LUA_COMPAT_5_2 1
{fennel_define}{moon_define}

// Matches upstream's BUILD_STATIC=ON convention (cmake's `runtime` target):
// skips lua.c's dlopen()-based external-module and runtime-version-string
// support, neither of which makes sense on a microcontroller.
#define TIC_RUNTIME_STATIC 1

// Upstream's tic_api_fft()/tic_api_vqt() (audio spectrum analysis, used
// by some carts for visualizers) are left enabled: fft.c is patched (see
// FFT_FIXUPS below) to drop its vendor/miniaudio-based system audio
// device capture - not applicable on a microcontroller, and not vendored
// here at all - in favor of TIC80.cpp pushing TIC-80's own synthesized
// PCM into the same analysis window every tick.
"""

ARDUINO_DEFINES_FILENAME = "tic_arduino_defines.h"


def read_text(path: Path) -> str:
    return path.read_text(encoding="utf-8")


def apply_fixups(repo_rel_path: str, content: str, fixups: dict, fixups_name: str) -> str:
    for old, new in fixups.get(repo_rel_path, []):
        count = content.count(old)
        if count != 1:
            raise RuntimeError(
                f"fixup for {repo_rel_path} expected exactly one "
                f"occurrence of {old!r}, found {count}. Upstream TIC-80 "
                f"source has likely changed - update {fixups_name} in "
                f"{Path(__file__).name}."
            )
        content = content.replace(old, new)
    return content


def apply_demo_transforms(content: str, transforms: list, repo_rel_path: str,
                           transforms_name: str) -> str:
    for pattern, replacement in transforms:
        new_content, count = pattern.subn(replacement, content)
        if count != 1:
            raise RuntimeError(
                f"demo-cart removal pattern {pattern.pattern!r} matched "
                f"{count} times (expected 1) in {repo_rel_path}. Upstream "
                f"has likely changed - update {transforms_name} in "
                f"{Path(__file__).name}."
            )
        content = new_content
    return content


def copy_flat(src_root: Path, repo_rel_path: str, dest_dir: Path,
               is_source: bool, manifest: list, seen_basenames: dict):
    src_path = src_root / repo_rel_path
    if not src_path.is_file():
        raise FileNotFoundError(
            f"expected TIC-80 source file not found: {src_path}\n"
            f"(looked relative to --tic80-src {src_root})"
        )

    basename = src_path.name
    if basename in seen_basenames and seen_basenames[basename] != repo_rel_path:
        raise RuntimeError(
            f"filename collision while flattening: {repo_rel_path!r} and "
            f"{seen_basenames[basename]!r} both produce {basename!r}. "
            f"Flattening requires unique basenames - rename one on copy."
        )
    seen_basenames[basename] = repo_rel_path

    content = read_text(src_path)
    content = apply_fixups(repo_rel_path, content, INCLUDE_FIXUPS, "INCLUDE_FIXUPS")
    content = apply_fixups(repo_rel_path, content, DRAM_TO_FLASH_FIXUPS, "DRAM_TO_FLASH_FIXUPS")
    content = apply_fixups(repo_rel_path, content, FFT_C_FIXUPS, "FFT_C_FIXUPS")
    if repo_rel_path == "src/api/lua.c":
        content = apply_demo_transforms(content, LUA_DEMO_TRANSFORMS, repo_rel_path,
                                         "LUA_DEMO_TRANSFORMS")
    if repo_rel_path == "src/api/fennel.c":
        content = apply_demo_transforms(content, FENNEL_DEMO_TRANSFORMS, repo_rel_path,
                                         "FENNEL_DEMO_TRANSFORMS")
    if repo_rel_path == "src/api/moonscript.c":
        content = apply_demo_transforms(content, MOON_DEMO_TRANSFORMS, repo_rel_path,
                                         "MOON_DEMO_TRANSFORMS")
    if repo_rel_path == "src/core/draw.c":
        content = apply_draw_c_zbuffer_transform(content)
    if is_source and src_path.suffix == ".c":
        content = f'#include "{ARDUINO_DEFINES_FILENAME}"\n' + content

    dest_path = dest_dir / basename
    dest_path.write_text(content, encoding="utf-8")

    DEMO_PATCHED_FILES = ("src/api/lua.c", "src/api/fennel.c",
                          "src/api/moonscript.c", "src/core/draw.c")
    manifest.append({
        "upstream_path": repo_rel_path,
        "generated_as": basename,
        "sha256_upstream": hashlib.sha256(src_path.read_bytes()).hexdigest(),
        "patched": (repo_rel_path in INCLUDE_FIXUPS or
                    repo_rel_path in DRAM_TO_FLASH_FIXUPS or
                    repo_rel_path in DEMO_PATCHED_FILES),
    })


def tic80_git_commit(tic80_src: Path) -> str:
    try:
        out = subprocess.run(
            ["git", "-C", str(tic80_src), "rev-parse", "HEAD"],
            capture_output=True, text=True, timeout=10,
        )
        if out.returncode == 0:
            return out.stdout.strip()
    except Exception:
        pass
    return "unknown (not a git checkout, or git unavailable)"


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                      formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--tic80-src", required=True, type=Path,
                         help="Path to a TIC-80 source checkout (the repo root, "
                              "containing src/, include/, vendor/).")
    parser.add_argument("--out", type=Path, default=LIB_ROOT,
                         help=f"Arduino library root (default: {LIB_ROOT}).")
    parser.add_argument("--no-fennel", action="store_true",
                         help="Skip vendoring Fennel support (saves ~290 KB of "
                              "flash). Lua carts are unaffected.")
    parser.add_argument("--no-moonscript", action="store_true",
                         help="Skip vendoring MoonScript (and the LPeg library "
                              "it needs) support (saves ~190 KB of flash). Lua "
                              "carts are unaffected.")
    args = parser.parse_args()

    tic80_src = args.tic80_src.resolve()
    lib_root = args.out.resolve()
    generated_dir = lib_root / "src" / "tic80"
    manifest_path = generated_dir / MANIFEST_FILENAME

    for required in ("src", "include", "vendor"):
        if not (tic80_src / required).is_dir():
            sys.exit(f"error: {tic80_src} does not look like a TIC-80 checkout "
                      f"(missing {required}/)")

    generated_dir.mkdir(parents=True, exist_ok=True)

    # Remove exactly what the *previous* run generated (per its own
    # manifest), never anything else - this is what makes it safe to run
    # even if a hand-written file ever ended up in src/tic80/ by mistake.
    if manifest_path.is_file():
        old_manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        for entry in old_manifest.get("files", []):
            stale = generated_dir / entry["generated_as"]
            if stale.is_file():
                stale.unlink()
        manifest_path.unlink(missing_ok=True)

    manifest = []
    seen_basenames = {}

    def add(paths, is_source):
        for p in paths:
            copy_flat(tic80_src, p, generated_dir, is_source, manifest, seen_basenames)

    add(CORE_SOURCES, is_source=True)
    add(CORE_HEADERS, is_source=False)
    add(INCLUDE_HEADERS, is_source=False)
    add(LUA_API_SOURCES, is_source=True)
    add(LUA_API_HEADERS, is_source=False)
    if not args.no_fennel:
        add(FENNEL_API_SOURCES, is_source=True)
        add(FENNEL_API_HEADERS, is_source=False)
    if not args.no_moonscript:
        add(MOON_API_SOURCES, is_source=True)
        add(MOON_API_HEADERS, is_source=False)
        add(LPEG_SOURCES, is_source=True)
        add(LPEG_HEADERS, is_source=False)
    add(BLIPBUF_SOURCES, is_source=True)
    add(BLIPBUF_HEADERS, is_source=False)

    lua_vendor_dir = tic80_src / LUA_VENDOR_DIR
    if not lua_vendor_dir.is_dir():
        sys.exit(f"error: expected Lua vendor dir at {lua_vendor_dir}")
    add([f"{LUA_VENDOR_DIR}/{name}" for name in LUA_VENDOR_SOURCES], is_source=True)
    lua_headers = sorted(h.name for h in lua_vendor_dir.glob("*.h"))
    if not lua_headers:
        sys.exit(f"error: no Lua headers found in {lua_vendor_dir}")
    add([f"{LUA_VENDOR_DIR}/{name}" for name in lua_headers], is_source=False)

    # Authored stubs (not copied from upstream).
    (generated_dir / "tic_inflate.h").write_text(TIC_INFLATE_H, encoding="utf-8")
    (generated_dir / "tic_inflate.c").write_text(TIC_INFLATE_C, encoding="utf-8")
    (generated_dir / "zip.c").write_text(STUB_ZIP_C, encoding="utf-8")
    (generated_dir / "png.c").write_text(STUB_PNG_C, encoding="utf-8")
    (generated_dir / ARDUINO_DEFINES_FILENAME).write_text(
        ARDUINO_DEFINES_HEADER.format(
            fennel_define=("" if args.no_fennel else "#define TIC_BUILD_WITH_FENNEL 1\n"),
            moon_define=("" if args.no_moonscript else "#define TIC_BUILD_WITH_MOON 1\n"),
        ), encoding="utf-8")
    (generated_dir / "runtime_versions.h").write_text(
        STUB_RUNTIME_VERSIONS_H.format(
            fennel_version=('"not built"' if args.no_fennel else '"Fennel 1.5.0"'),
            moon_version=('"not built"' if args.no_moonscript else '"MoonScript (vendored)"'),
        ), encoding="utf-8")
    manifest.append({"upstream_path": None, "generated_as": "tic_inflate.h",
                      "sha256_upstream": None, "patched": False,
                      "note": "authored, see TIC_INFLATE_H in migrate_from_tic80.py"})
    manifest.append({"upstream_path": None, "generated_as": "tic_inflate.c",
                      "sha256_upstream": None, "patched": False,
                      "note": "authored, see TIC_INFLATE_C in migrate_from_tic80.py"})
    manifest.append({"upstream_path": None, "generated_as": "zip.c",
                      "sha256_upstream": None, "patched": False,
                      "note": "authored, see STUB_ZIP_C in migrate_from_tic80.py"})
    manifest.append({"upstream_path": None, "generated_as": "png.c",
                      "sha256_upstream": None, "patched": False,
                      "note": "authored, see STUB_PNG_C in migrate_from_tic80.py"})
    manifest.append({"upstream_path": None, "generated_as": ARDUINO_DEFINES_FILENAME,
                      "sha256_upstream": None, "patched": False,
                      "note": "authored, see ARDUINO_DEFINES_HEADER in migrate_from_tic80.py"})
    manifest.append({"upstream_path": None, "generated_as": "runtime_versions.h",
                      "sha256_upstream": None, "patched": False,
                      "note": "authored, see STUB_RUNTIME_VERSIONS_H in migrate_from_tic80.py"})

    git_commit = tic80_git_commit(tic80_src)
    manifest_path.write_text(json.dumps({
        "generated_at": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "tic80_source_dir": str(tic80_src),
        "tic80_git_commit": git_commit,
        "migrate_script": "tools/migrate_from_tic80.py",
        "note": "Generated files listed here live flat in src/, alongside "
                "hand-written files like TIC80.h/TIC80.cpp which are NOT "
                "listed here and are never touched by this script.",
        "files": manifest,
    }, indent=2) + "\n", encoding="utf-8")
    manifest.append({"upstream_path": None, "generated_as": MANIFEST_FILENAME,
                      "sha256_upstream": None, "patched": False,
                      "note": "this manifest itself"})
    # Re-write once more now that the manifest also tracks itself, so the
    # *next* run's cleanup removes it too if this script is ever retired.
    manifest_path.write_text(json.dumps({
        "generated_at": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "tic80_source_dir": str(tic80_src),
        "tic80_git_commit": git_commit,
        "migrate_script": "tools/migrate_from_tic80.py",
        "note": "Generated files listed here live flat in src/, alongside "
                "hand-written files like TIC80.h/TIC80.cpp which are NOT "
                "listed here and are never touched by this script.",
        "files": manifest,
    }, indent=2) + "\n", encoding="utf-8")

    c_count = sum(1 for p in generated_dir.glob("*.c"))
    h_count = sum(1 for p in generated_dir.glob("*.h")) + sum(1 for p in generated_dir.glob("*.inl"))
    print(f"Wrote {c_count} .c files and {h_count} headers/.inl to {generated_dir}")
    print(f"TIC-80 source commit: {git_commit}")
    print("Done. Next: (re)compile the library, e.g. with the test-core-compile example.")


if __name__ == "__main__":
    main()
