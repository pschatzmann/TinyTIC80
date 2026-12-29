# Desktop (Linux/macOS/Windows) build of the vendored TIC-80 engine - NOT
# an Arduino build. This library ships as an Arduino library (see
# library.properties); the Arduino IDE/arduino-cli always build it their
# own way and never read this file.
#
# What this is for: the engine sources under src/tic80/ (produced by
# tools/migrate_from_tic80.py) are plain, dependency-free C - only
# src/TIC80.h/.cpp (the hand-written Arduino adapter, at the top level of
# src/ - see tic80_add_dependency()'s own comment further down for why the
# vendored engine lives one level deeper, in src/tic80/) touch Arduino/
# TinyGPU/arduino-audio-tools/TinyHID. That means the engine itself can be
# compiled, linked and run on a regular desktop machine with no
# Arduino/ESP32 toolchain and no board, which is useful when iterating on
# the engine or on migrate_from_tic80.py: this gives a fast compile/link/
# run cycle (plus a debugger, sanitizers, etc.) before flashing anything.
#
# Usage:
#   cmake -S . -B build
#   cmake --build build
#   ./build/tic80_smoke_test
#   ./build/test-core-compile   # the real example, running on the desktop
#
# Re-run the cmake configure step after re-running migrate_from_tic80.py
# (e.g. with --no-fennel/--no-moonscript), since the exact file list in
# src/tic80/ can change.

cmake_minimum_required(VERSION 3.16)
project(tic80_desktop C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# src/TIC80.cpp (the Arduino adapter) lives one level up from here and is
# .cpp anyway, so isn't picked up by this *.c glob - no explicit exclude
# needed.
file(GLOB TIC80_CORE_SOURCES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/src/tic80/*.c")

add_library(tic80_core STATIC ${TIC80_CORE_SOURCES})
target_include_directories(tic80_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src")

find_library(TIC80_MATH_LIBRARY m)
if(TIC80_MATH_LIBRARY)
  target_link_libraries(tic80_core PUBLIC ${TIC80_MATH_LIBRARY})
endif()

# Lua's loadlib.c (vendored as part of the Lua runtime) uses dlopen() for
# require()-style external modules; harmless here since no cart can reach
# the filesystem to load one, but it still needs libdl to link on Linux.
if(UNIX AND NOT APPLE)
  find_library(TIC80_DL_LIBRARY dl)
  if(TIC80_DL_LIBRARY)
    target_link_libraries(tic80_core PUBLIC ${TIC80_DL_LIBRARY})
  endif()
endif()

option(TIC80_BUILD_SMOKE_TEST
       "Build the desktop engine smoke-test executable" ON)
if(TIC80_BUILD_SMOKE_TEST)
  add_executable(tic80_smoke_test cmake/host_smoke_test.c)
  target_link_libraries(tic80_smoke_test PRIVATE tic80_core)
endif()

# examples/test-core-compile/test-core-compile.ino only touches a small,
# portable slice of the Arduino API (Serial, millis()/micros()/delay(), and
# ESP.getFreeHeap()/getFreePsram() guarded behind `#if defined(ESP32)`) and
# none of TinyGPU/arduino-audio-tools/TinyHID, so - unlike
# demo, which drives real display/audio/BLE hardware and
# genuinely needs a board - it can be built *and run* right on the desktop:
# compile that same, unmodified .ino file against
# https://github.com/pschatzmann/Arduino-Emulator (the same project
# TinyGPU's own CMakeLists.txt uses for its examples - see its
# "Examples and the Arduino-Emulator" comment), which supplies the
# setup()/loop() main() and the Serial/millis/delay/... runtime, linked
# with the engine (tic80_core).
option(TIC80_BUILD_DESKTOP_EXAMPLE
       "Build examples/test-core-compile as a desktop executable, via Arduino-Emulator" ON)
if(TIC80_BUILD_DESKTOP_EXAMPLE)
  # Only Serial/millis/micros/delay are needed (see above) - skip
  # Arduino-Emulator's optional HTTPS/Raspberry-Pi-GPIO support and their
  # extra dependencies/build time.
  set(USE_HTTPS OFF CACHE BOOL "" FORCE)
  set(USE_RPI OFF CACHE BOOL "" FORCE)

  include(FetchContent)
  FetchContent_Declare(
      arduino_emulator
      GIT_REPOSITORY https://github.com/pschatzmann/Arduino-Emulator.git
      GIT_TAG        main)
  FetchContent_MakeAvailable(arduino_emulator)
  # Silences one pre-existing, harmless warning in Arduino-Emulator's own
  # SignalHandler.h (an ignored pipe() return value) when building the
  # arduino_emulator target itself - unrelated to this library, and not
  # worth fixing upstream just to quiet -Wunused-result here.
  if(TARGET arduino_emulator)
    target_compile_options(arduino_emulator PRIVATE -Wno-unused-result)
  endif()

  # arduino_sketch(), from Arduino-Emulator's Arduino.cmake (included by
  # its CMakeLists.txt above): treats the .ino as C++, links
  # arduino_emulator automatically, and accepts extra libraries to link.
  arduino_sketch(test-core-compile
      "${CMAKE_CURRENT_SOURCE_DIR}/examples/test-core-compile/test-core-compile.ino"
      LIBRARIES tic80_core)
endif()

# demo.ino itself picks desktop stand-ins under #ifdef ESP32/
# #else (an SDL2 window via TinyGPU's LCDBoardDesktopSDL instead of the
# real display, MiniAudioStream instead of the ES8311 codec, a small
# keyboard-as-gamepad thid::HIDInput instead of the BLE gamepad - see that
# file's header comment), so the same, unmodified .ino also builds and
# runs on the desktop - it just additionally needs TinyGPU,
# arduino-audio-tools and TinyHID themselves (not just the engine). Reuses
# whichever checkout is already a sibling Arduino library (the normal
# layout for working on these together - see tic80_add_dependency()
# below), or fetches each from GitHub if there's no sibling checkout.
option(TIC80_BUILD_DEMO_DESKTOP_EXAMPLE
       "Build examples/demo as a desktop executable" ON)
if(TIC80_BUILD_DEMO_DESKTOP_EXAMPLE)
  include(FetchContent)

  # Makes `name` available - from the sibling Arduino library checkout at
  # ${CMAKE_CURRENT_SOURCE_DIR}/../<dir_name> if there is one
  # (TinyTIC80's own development layout - see README), otherwise
  # FetchContent-ing it fresh from `git_url`. Always goes through
  # FetchContent (redirected to the sibling dir via the standard
  # FETCHCONTENT_SOURCE_DIR_<NAME> override - see TinyMaterialDesign's own
  # README for this exact mechanism - rather than our own add_subdirectory)
  # so that a dependency *also* FetchContent-ing the same name itself (e.g.
  # TinyMaterialDesign's CMakeLists.txt does this for "tinygpu") finds it
  # already populated and reuses it, instead of re-fetching into a binary
  # directory name that collides with ours.
  function(tic80_add_dependency name dir_name git_url)
    set(sibling_dir "${CMAKE_CURRENT_SOURCE_DIR}/../${dir_name}")
    if(EXISTS "${sibling_dir}/CMakeLists.txt")
      string(TOUPPER "${name}" name_upper)
      set(FETCHCONTENT_SOURCE_DIR_${name_upper} "${sibling_dir}" CACHE PATH "" FORCE)
    endif()
    FetchContent_Declare(${name} GIT_REPOSITORY "${git_url}" GIT_TAG main)
    FetchContent_MakeAvailable(${name})
  endfunction()

  find_package(SDL2 REQUIRED)

  set(ADD_PORTAUDIO OFF CACHE BOOL "" FORCE)  # using MiniAudioStream instead
  set(ADD_ARDUINO_EMULATOR OFF CACHE BOOL "" FORCE)  # fetched above already
  tic80_add_dependency(arduino_audio_tools arduino-audio-tools
      https://github.com/pschatzmann/arduino-audio-tools.git)

  # MiniAudioStream.h (the sketch's desktop audio output - see its header
  # comment) needs miniaudio.h (https://miniaud.io/) on the include path;
  # it's a single header, not bundled in arduino-audio-tools' own src/
  # (see its tests-cmake/etc/miniaudio/CMakeLists.txt, which fetches it
  # the same way for its own desktop test).
  set(TIC80_MINIAUDIO_DIR "${CMAKE_CURRENT_BINARY_DIR}/_deps/miniaudio")
  file(MAKE_DIRECTORY "${TIC80_MINIAUDIO_DIR}")
  if(NOT EXISTS "${TIC80_MINIAUDIO_DIR}/miniaudio.h")
    file(DOWNLOAD
        https://raw.githubusercontent.com/mackron/miniaudio/master/miniaudio.h
        "${TIC80_MINIAUDIO_DIR}/miniaudio.h")
  endif()

  set(TGPU_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)  # just need the TinyGPU:: target
  tic80_add_dependency(tinygpu TinyGPU
      https://github.com/pschatzmann/TinyGPU.git)

  set(TINYFONTS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(TINYFONTS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  tic80_add_dependency(tinyfonts TinyFonts
      https://github.com/pschatzmann/TinyFonts.git)

  set(THID_BUILD_TESTS OFF CACHE BOOL "" FORCE)  # just need the TinyHID:: target
  set(THID_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
  tic80_add_dependency(tinyhid TinyHID
      https://github.com/pschatzmann/TinyHID.git)

  # IS_DESKTOP is arduino-audio-tools' own documented way to build one of
  # its sketches against a real Arduino core on desktop (see its
  # AudioTools/PlatformConfig/desktop.h and examples/examples-desktop/*/
  # CMakeLists.txt) instead of its built-in Emulation/Arduino.h fallback
  # (which would otherwise also get pulled in and collide with the
  # Arduino-Emulator's own classes, e.g. a duplicate, ambiguous `Client`).
  # It also `#define`s ARDUINO if not already defined, which - since the
  # Arduino-Emulator itself never defines it - is also what keeps
  # TinyHID.h (included by TIC80.h and by TIC80DesktopInput.h) from
  # thinking this is a plain, Arduino-less desktop Linux build and pulling
  # in its own real evdev/uinput device-discovery backend, irrelevant
  # here, whose Linux kernel header include would otherwise collide with
  # the Arduino-Emulator's own `bit(b)` macro.
  set(TIC80_DESKTOP_ADAPTER_DEFS IS_DESKTOP)
  set(TIC80_DESKTOP_ADAPTER_OPTS -Wno-unused-result)  # see below

  # tic80_core (the file(GLOB) *.c library above) deliberately excludes
  # src/TIC80.cpp (the hand-written Arduino/TinyGPU/audio-tools/TinyHID
  # adapter, the only .cpp in src/) - the sketch itself needs that code
  # too, so it's built here, once, as its own small library.
  add_library(tic80_adapter STATIC "${CMAKE_CURRENT_SOURCE_DIR}/src/TIC80.cpp")
  target_link_libraries(tic80_adapter PUBLIC
      tic80_core TinyGPU::TinyGPU TinyHID::TinyHID arduino-audio-tools
      TinyFonts::TinyFonts arduino_emulator)
  target_compile_definitions(tic80_adapter PRIVATE ${TIC80_DESKTOP_ADAPTER_DEFS})
  # Silences one pre-existing, harmless warning from the Arduino-Emulator's
  # own SignalHandler.h (an ignored pipe() return value) that <Arduino.h>
  # (pulled in transitively via TIC80.h) would otherwise turn into a build
  # failure under arduino_sketch()'s -Werror below.
  target_compile_options(tic80_adapter PRIVATE ${TIC80_DESKTOP_ADAPTER_OPTS})

  find_package(Threads REQUIRED)
  # miniaudio.h dlopen()s the system's real sound library (ALSA/PulseAudio/
  # ...) at runtime rather than linking it at compile time - only libdl
  # (for that) and libm (for its own math) need to be linked here. Passed
  # via arduino_sketch()'s own LIBRARIES (rather than a separate
  # target_link_libraries() call) because Arduino.cmake's arduino_sketch()
  # already links this target with the plain (non-keyword) signature, and
  # CMake forbids mixing plain and keyword target_link_libraries() calls on
  # the same target.
  find_library(TIC80_DL_LIBRARY dl)
  arduino_sketch(demo_desktop
      "${CMAKE_CURRENT_SOURCE_DIR}/examples/demo/demo.ino"
      LIBRARIES tic80_adapter SDL2::SDL2 Threads::Threads ${TIC80_DL_LIBRARY}
      DEFINITIONS ${TIC80_DESKTOP_ADAPTER_DEFS})
  target_compile_options(demo_desktop PRIVATE ${TIC80_DESKTOP_ADAPTER_OPTS})
  target_include_directories(demo_desktop PRIVATE "${TIC80_MINIAUDIO_DIR}")

  # examples/menu.ino adds a TinyMaterialDesign menu (Open via FileDialog,
  # Exit) around the same TIC80 console - nested in this `if()` (rather
  # than its own top-level one) since it reuses tic80_adapter and the
  # dependencies set up right above.
  option(TIC80_BUILD_MENU_DESKTOP_EXAMPLE
         "Build examples/menu as a desktop executable" ON)
  if(TIC80_BUILD_MENU_DESKTOP_EXAMPLE)
    set(TMD_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)  # just need the TinyMaterialDesign target
    set(TMD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    tic80_add_dependency(tinymaterialdesign TinyMaterialDesign
        https://github.com/pschatzmann/TinyMaterialDesign.git)

    # menu.ino's listCartsDir()/readCartFile() use <LittleFS.h>'s LittleFS
    # unconditionally (no #ifdef ESP32 of its own) - on the desktop that's
    # Arduino-Emulator's own LittleFS.h, a drop-in backed by a real folder
    # (LITTLEFS_ROOT, here examples/menu/data/ - an absolute path, so it's
    # found regardless of the executable's current directory) rather than
    # flash; USE_FILESYSTEM turns on its std::filesystem-based directory
    # listing (off by default - see Arduino-Emulator's own SD.h).
    arduino_sketch(menu_desktop
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/menu/menu.ino"
        LIBRARIES tic80_adapter TinyMaterialDesign SDL2::SDL2 Threads::Threads
                  ${TIC80_DL_LIBRARY}
        DEFINITIONS ${TIC80_DESKTOP_ADAPTER_DEFS} USE_FILESYSTEM
                    LITTLEFS_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/examples/menu/data")
    target_compile_options(menu_desktop PRIVATE ${TIC80_DESKTOP_ADAPTER_OPTS})
    target_include_directories(menu_desktop PRIVATE "${TIC80_MINIAUDIO_DIR}")
  endif()
endif()

# The examples/ sketches are real Arduino sketches (Serial, BLE, TinyGPU's
# display driver, ...) - they need the Arduino/ESP32 toolchain and board
# packages, not a desktop compiler, so (demo, which drives
# real hardware the emulator above can't stand in for) can't be added as
# a normal CMake target. Instead, when arduino-cli is available, define
# CMake targets that just invoke it with the right board/FQBN for each
# example (including test-core-compile, to also confirm it still compiles
# for its *real* target board, not just the desktop emulator above), so
# `cmake --build build --target examples` is one command that checks
# every example still compiles for its real target board - see README's
# "Building the examples" section for the equivalent plain arduino-cli
# commands.
option(TIC80_BUILD_ARDUINO_EXAMPLES
       "Define CMake targets that build examples/ via arduino-cli" ON)
if(TIC80_BUILD_ARDUINO_EXAMPLES)
  find_program(TIC80_ARDUINO_CLI arduino-cli)
  if(TIC80_ARDUINO_CLI)
    # name, example dir, FQBN (board + options)
    set(TIC80_EXAMPLES
        "test_core_compile|examples/test-core-compile|esp32:esp32:esp32s3:PSRAM=enabled"
        "demo|examples/demo|esp32:esp32:esp32s3:PSRAM=enabled,PartitionScheme=huge_app"
        "menu|examples/menu|esp32:esp32:esp32s3:PSRAM=enabled,PartitionScheme=huge_app"
        "softpad|examples/softpad|esp32:esp32:esp32s3:PSRAM=enabled,PartitionScheme=huge_app"
    )
    add_custom_target(examples)
    foreach(entry ${TIC80_EXAMPLES})
      string(REPLACE "|" ";" entry_list ${entry})
      list(GET entry_list 0 example_name)
      list(GET entry_list 1 example_dir)
      list(GET entry_list 2 example_fqbn)
      add_custom_target(example_${example_name}
          COMMAND ${TIC80_ARDUINO_CLI} compile -b ${example_fqbn}
                  "${CMAKE_CURRENT_SOURCE_DIR}/${example_dir}"
          WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
          COMMENT "arduino-cli compile ${example_dir} (${example_fqbn})"
          VERBATIM)
      add_dependencies(examples example_${example_name})
    endforeach()
  else()
    message(STATUS
        "arduino-cli not found - skipping examples/* CMake targets "
        "(TIC80_BUILD_ARDUINO_EXAMPLES has no effect without it)")
  endif()
endif()
