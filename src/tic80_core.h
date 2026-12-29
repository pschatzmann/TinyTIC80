#pragma once
/**
 * @file tic80_core.h
 * @brief Tiny forwarding header - exists purely so Arduino's library
 * discovery (which only adds a library's `src/` root to the compiler's
 * include path once some header directly in that root - not a subfolder -
 * has been named by a bare, unqualified `#include`; see README's "How this
 * is built") finds this library at all for a sketch that only needs the
 * plain C engine API (src/tic80/tic80.h) and deliberately avoids the
 * hand-written Arduino adapter (TIC80.h) - currently just
 * examples/test-core-compile.ino. TIC80.h itself already includes
 * "tic80/tic80.h" directly and is always resolved by its own bare name
 * first, so this forwarding header is never needed - or included - by any
 * sketch that uses TIC80.h.
 *
 * Named tic80_core.h, not tic80.h: a bare "tic80.h" would differ from
 * "TIC80.h" (the adapter, right next to this file in src/) only in case,
 * which silently collides on any case-insensitive filesystem (macOS's
 * default APFS mode, Windows) - two different files on Linux's
 * case-sensitive one become the same file there, which is exactly the
 * kind of break that stays invisible until someone actually builds on
 * one of those.
 */
#include "tic80/tic80.h"
