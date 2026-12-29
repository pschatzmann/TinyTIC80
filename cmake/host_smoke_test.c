/*
 * Desktop smoke test for the vendored TIC-80 engine (src/tic80/*.c,
 * produced by tools/migrate_from_tic80.py). Host analog of
 * examples/test-core-compile/test-core-compile.ino: exercises the plain C
 * tic80_create/tic80_load/tic80_tick/tic80_sound/tic80_delete API directly,
 * with no cart loaded and no TinyGPU/arduino-audio-tools/TinyHID glue - just
 * to confirm the engine itself builds, links and runs on the desktop, so
 * engine-level changes (or a `migrate_from_tic80.py` re-run) can be checked
 * without an Arduino/ESP32 toolchain or real board.
 */
#include <stdio.h>
#include <time.h>

#include "tic80/tic80.h"

static u64 counterCallback(void* data) {
  (void)data;
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (u64)ts.tv_sec * 1000000ULL + (u64)(ts.tv_nsec / 1000);
}

static u64 freqCallback(void* data) {
  (void)data;
  return 1000000ULL;
}

int main(void) {
  tic80* console = tic80_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_ARGB8888);
  printf("tic80_create -> %p\n", (void*)console);
  if (!console) {
    fprintf(stderr, "tic80_create() returned NULL - out of memory?\n");
    return 1;
  }

  tic80_input input = {0};
  tic80_tick(console, input, counterCallback, freqCallback);
  tic80_sound(console);

  printf("screen ptr: %p, sample count: %d\n", (void*)console->screen,
         (int)console->samples.count);

  tic80_delete(console);
  printf("tic80_delete done - engine smoke test passed\n");
  return 0;
}
