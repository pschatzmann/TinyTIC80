# How this is built

TIC-80's engine (the "fantasy console" itself: CPU-agnostic, no
window/audio-device/input code of its own - see its `src/core/`, `tic.c`,
`cart.c`, ... and its own `cmake/core.cmake`) is vendored flat into
`src/tic80/` by [`tools/migrate_from_tic80.py`](../tools/migrate_from_tic80.py),
which:

- copies exactly the files upstream's own CMake build (`cmake/core.cmake`,
  `cmake/lua.cmake`) says make up the engine plus the Lua script runtime,
  plus Fennel and MoonScript (`cmake/fennel.cmake`/`cmake/moon.cmake`) -
  see [FEATURES.md](FEATURES.md); every other scripting language is still
  left out,
- flattens them into one directory, fixing up the handful of upstream
  `#include`s that only resolved under TIC-80's own `-Isrc` build - every
  vendored file refers to its neighbors by bare filename, so they all stay
  resolvable via a plain quoted `#include` (relative to the including
  file's own directory) regardless of where that one directory sits. The
  hand-written Arduino adapter at the top of `src/` (`TIC80.h`/`.cpp`,
  outside this flattened tree) reaches in with the two path-qualified
  `#include "tic80/tic80.h"`/`"tic80/api.h"` instead - the same pattern
  this library's own examples use for TinyGPU/TinyHID/arduino-audio-tools'
  subpath headers, since Arduino's 1.5 library format only adds a
  library's top-level `src/` (not any subfolder) to the compiler's include
  path,
- replaces two files whose real implementation needs zlib/libpng
  (`ext/png.c`, `zip.c`) with small dependency-free equivalents: a
  from-scratch zlib-compatible *inflate* (`tic_inflate.c`/`.h`,
  decompression only) backs both the legacy `CHUNK_CODE_ZIP` cart chunk
  and PNG-wrapped carts' "caRt" chunk - no libpng/zlib needed, since
  finding that chunk is a plain PNG chunk scan, not image decoding,
- records exactly what it did (including the upstream git commit it ran
  against) in `src/tic80/tic80_generated.manifest.json`.

Everything that script writes lives under `src/tic80/`, tracked in that
manifest and safely regenerated on every run - it never touches the
hand-written Arduino adapter (`src/TIC80.h`, `src/TIC80.cpp`,
`src/TIC80DesktopInput.h`) one level up. **Re-run it whenever your TIC-80
checkout changes:**

```sh
python3 tools/migrate_from_tic80.py --tic80-src /path/to/TIC-80
```

If upstream has restructured something this script depends on (a file
moved, an `#include` changed), it fails loudly with a specific error
instead of silently producing a broken vendor tree - fix the matching
table in the script (see its module docstring) and re-run.

Fennel and MoonScript are vendored by default (they add roughly 290KB and
190KB of flash respectively, including MoonScript's LPeg dependency - see
the main [README](../README.md#arduino-installation)'s partition-size
note). If you don't need one or both, drop them with:

```sh
python3 tools/migrate_from_tic80.py --tic80-src /path/to/TIC-80 --no-fennel --no-moonscript
```
