#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// contract.h - Assertions and function contracts.
//
// Assertions (assertf, assume, UNREACHABLE) are checked in debug builds and
// removed with NDEBUG. Panics are always checked. Function contracts are
// below.
//
// With KC_ESBMC, for the ESBMC model checker, assertions and panics become
// properties for ESBMC to prove, regardless of NDEBUG, and assumptions
// restrict its inputs. Running out of memory (panic_oom) is assumed not to
// happen.
//
// Included in "prelude.h".
//
////////////////////////////////////////////////////////////////////////////////

#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>

#include "pp.h"
#include "type.h"

// Report WHAT at FILE:LINE with a printf-style message, and abort. Out of line
// and cold, so a check costs its call site only a test and a branch.
[[noreturn, gnu::cold, gnu::noinline, gnu::format(printf, 4, 5),
  maybe_unused]] static void
kc__fail(const char* what, const char* file, int line, const char* fmt, ...) {
  fprintf(stderr, "%s at %s : %d:\n", what, file, line);
  va_list args;
  va_start(args, fmt);
  vfprintf(stderr, fmt, args);
  va_end(args);
  fputc('\n', stderr);
  abort();
}

// Declare code path unreachable, fail in debug mode.
#if !defined(NDEBUG) || defined(KC_ESBMC)
#define KC_UNREACHABLE                \
  do {                                \
    kc_assertf(false, "Unreachable"); \
                                      \
    __builtin_unreachable();          \
  } while (0)
#else
#define KC_UNREACHABLE __builtin_unreachable()
#endif

// Declare code path incomplete.
#define KC_INCOMPLETE                                                 \
  do {                                                                \
    fprintf(stderr, "Unfinished code (%s:%d)\n", __FILE__, __LINE__); \
    exit(1);                                                          \
  } while (0)

// Report a fatal error and abort, regardless of NDEBUG.
/////
// if (n > max) panicf("Size %zu too large", n);
#ifdef KC_ESBMC
#define kc_panicf(MSG, ...)     \
  do {                          \
    __ESBMC_assert(false, MSG); \
    abort();                    \
  } while (0)
#else
#define kc_panicf(MSG, ...) \
  kc__fail("Panic", __FILE__, __LINE__, MSG __VA_OPT__(,) __VA_ARGS__)
#endif

// Report running out of system memory and abort. A model checker assumes it
// does not happen.
/////
// if (!ptr) panic_oom();
#ifdef KC_ESBMC
#define kc_panic_oom()     \
  do {                     \
    __ESBMC_assume(false); \
    abort();               \
  } while (0)
#else
#define kc_panic_oom() kc_panicf("Out of memory")
#endif

// Assert a condition with the given failure message, aborting on failure.
/////
// kc_assertf(x > 3, "Expected %d > 3", x);
#if defined(KC_ESBMC)
#define kc_assertf(COND, MSG, ...) __ESBMC_assert((COND), MSG)
#elif !defined(NDEBUG)
#define kc_assertf(COND, MSG, ...)                     \
  do {                                                 \
    if (kc_unlikely(!(COND))) {                        \
      kc__fail("Assertion failed", __FILE__, __LINE__, \
               MSG __VA_OPT__(,) __VA_ARGS__);         \
    }                                                  \
  } while (0)

#else
// Not evaluated, but still type-checked, and its variables count as used.
#define kc_assertf(COND, MSG, ...) ((void) sizeof((COND) ? 1 : 0))
#endif

// Assume a condition: checked as an assertion in debug, and restricting the
// inputs of a model checker.
/////
// assume(n <= 8);
#if defined(KC_ESBMC)
#define kc_assume(COND) __ESBMC_assume(COND)
#else
#define kc_assume(COND) kc_assertf((COND), "Assumption failed: %s", #COND)
#endif

////////////////////////////////////////////////////////////////////////////////
// Function contracts
//
// Contracts are written in the form a static verifier reads, and checked
// dynamically where possible, so that a verifier can be added later as
// another backend. A function states its preconditions (requires), what it
// modifies (assigns), then its postconditions (ensures) at the top of its
// body. A loop states its invariant in its condition.
//
// - requires: asserted on entry. A [[gnu::nonnull]] parameter needs no
//   requires: the attribute is its precondition (and GCC would remove the
//   check), checked at run time by -fsanitize=nonnull-attribute.
//   Functions with contracts are not [[gnu::pure]] or [[gnu::const]]: a
//   failed check aborts, and those attributes let the compiler remove calls.
// - loop_invariant: asserted each time the loop condition is tested,
//   including the last.
// - assigns: its targets must be lvalues; not checked at run time.
// - ensures: not compiled, as it cannot see the return value. For a future
//   verifier, kc_result is the return value and kc_old(E) is E on entry.
//
// static int
// sum(const int* xs, size_t n) {
//   requires_valid_n(xs, n);
//   assigns();
//   ensures(n > 0 || kc_result == 0);
//   int s = 0;
//   size_t i = 0;
//   while (loop_invariant(i <= n), i < n) s += xs[i++];
//   return s;
// }

// Precondition COND.
#define kc_requires(COND) kc_assertf((COND), "Precondition failed: %s", #COND)

// Precondition: P points to N valid elements.
#define kc_requires_valid_n(P, N) \
  kc_assertf((P) != NULL || (N) == 0, "Precondition failed: valid %s", #P)

// Precondition: each pointer points to a valid element, checked one by one so
// a failure names the pointer.
/////
// requires_valid(a, b);
#define kc_requires_valid(...) \
  KC__FOR_EACH(KC__REQUIRES_VALID, , __VA_ARGS__)

// The function modifies only the given lvalues.
#define kc_assigns(...) KC__FOR_EACH(KC__ASSIGNS, , __VA_ARGS__)

// Postcondition COND.
#define kc_ensures(COND)

// Invariant COND of a loop, as an expression in its condition.
/////
// for (i = 0; loop_invariant(i <= n), i < n; i++) { ... }
#if defined(NDEBUG) && !defined(KC_ESBMC)
#define kc_loop_invariant(COND) ((void) sizeof((COND) ? 1 : 0))
#else
#define kc_loop_invariant(COND) \
  ({ kc_assertf((COND), "Loop invariant failed: %s", #COND); })
#endif

#define KC__ASSIGNS(_, X) (void) sizeof(&(X));
#define KC__REQUIRES_VALID(_, P) kc_requires_valid_n((P), 1);

////////////////////////////////////////////////////////////////////////////////

// Declares a condition likely to occur.
#define kc_likely(COND) __builtin_expect((COND), 1)

// Declares a condition unlikely to occur.
#define kc_unlikely(COND) __builtin_expect((COND), 0)

// Declares a condition likely to occur with [0.0, 1.0] probability.
#define kc_likely_with(COND, PROB) \
  __builtin_expect_with_probability((COND), 1, (PROB))

// Declares a condition unlikely to occur with [0.0, 1.0] probability.
#define kc_unlikely_with(COND, PROB) \
  __builtin_expect_with_probability((COND), 0, (PROB))

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_CONTRACT)
#define UNREACHABLE      KC_UNREACHABLE
#define INCOMPLETE       KC_INCOMPLETE
#define panicf           kc_panicf
#define panic_oom        kc_panic_oom
#define assertf          kc_assertf
#define assume           kc_assume
#define requires         kc_requires
#define requires_valid   kc_requires_valid
#define requires_valid_n kc_requires_valid_n
#define assigns          kc_assigns
#define ensures          kc_ensures
#define loop_invariant   kc_loop_invariant
#define likely           kc_likely
#define unlikely         kc_unlikely
#define likely_with      kc_likely_with
#define unlikely_with    kc_unlikely_with
#endif
