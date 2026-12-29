/**
 * @file test-core-compile.ino
 * @brief Compile-only smoke test for the vendored TIC-80 engine
 * (src/tic80/, produced by tools/migrate_from_tic80.py).
 *
 * Exercises the plain C tic80_create/tic80_load/tic80_tick/tic80_sound/
 * tic80_delete API directly, with no cart loaded and no TinyGPU/
 * arduino-audio-tools/TinyHID glue - just to confirm the engine itself
 * builds and links for the target board before layering the Arduino
 * adapter (TIC80.h) on top.
 */
#include <Arduino.h>

// tic80/tic80.h already wraps its declarations in #ifdef __cplusplus extern "C",
// so no extern "C" block is needed here.
// A bare, root-level include (see src/tic80_core.h's own doc comment for
// why) - not "tic80/tic80.h" directly, so Arduino's library discovery
// actually finds this library for a sketch (this one) that doesn't
// otherwise include anything of its own (no TIC80.h here - see this
// file's header comment).
#include "tic80_core.h"

static u64 counterCallback(void*) { return (u64)micros(); }
static u64 freqCallback(void*) { return 1000000ULL; }

// Runs the full create/tick/sound/delete sequence once and reports the
// result. Repeated from loop() (rather than once from setup()) so a
// serial monitor that attaches late - or a board that's still finishing
// its USB-CDC re-enumeration right after flashing - still gets to see a
// passing run, and so a hang or crash on a *later* iteration (not just
// the first) would also be visible.
static void runOnce(unsigned iteration) {
  tic80* console = tic80_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_ARGB8888);
  Serial.printf("[%u] tic80_create -> %p\n", iteration, (void*)console);
#if defined(ESP32)
  // ESP.getFreeHeap()/getFreePsram() are ESP32-Arduino-core-specific (not
  // part of plain Arduino.h) - guarded so this same .ino also builds on a
  // desktop Arduino emulator (see ../../CMakeLists.txt's
  // `desktop_test_core_compile` target), which has no `ESP` object.
  Serial.printf("[%u] free heap: %u", iteration, (unsigned)ESP.getFreeHeap());
#if defined(BOARD_HAS_PSRAM)
  Serial.printf(", free PSRAM: %u", (unsigned)ESP.getFreePsram());
#endif
  Serial.println();
#endif

  if (!console) {
    Serial.println("tic80_create() returned null - out of memory? "
                    "(this needs PSRAM, see README)");
    return;
  }

  tic80_input input = {0};
  tic80_tick(console, input, counterCallback, freqCallback);
  tic80_sound(console);

  Serial.printf("[%u] screen ptr: %p, sample count: %d\n", iteration,
                (void*)console->screen, (int)console->samples.count);

  tic80_delete(console);
  Serial.printf("[%u] tic80_delete done - engine smoke test passed\n\n",
                iteration);
}

void setup() {
  Serial.begin(115200);
  delay(2000);
}

void loop() {
  static unsigned iteration = 0;
  runOnce(iteration++);
  delay(3000);
}
