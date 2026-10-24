#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// error.h - Errors as sum types, with propagation and exceptions.
//
// An error is a sum whose first variant, ok, means success; a zero error is
// ok. A result is an error whose ok variant carries a value.
//
// ERROR_DECL(parse_error, (eof), (unexpected, char));
// RESULT_DECL(parse_int, int, (overflow));
//
// struct parse_int r = parse(...);
// if (is_error(&r)) { switch (r.tag) { ... } }
//
// Values propagate with try_ret (return from the enclosing function) and
// try_jmp (goto a cleanup label):
//
// struct parse_int f() { int x = try_ret(parse(...)).ok; ... }
//
// Exceptions unwind from deep calls back to a try, which turns them back into
// an error value. The body runs in its own function, so no local of the caller
// can be clobbered by the jump; share state through CTX instead.
//
// static void body(catch_t(parse_error)* h, void* ctx) { ...; throw(h, eof); }
// struct parse_error e = try(parse_error, body, &ctx);
//
// Resources acquired between a throw and its try are not released by the
// throw; attach them to a region (r_new_struct) or to CTX.
//
////////////////////////////////////////////////////////////////////////////////

#include <setjmp.h>

#include "prelude.h"
#include "sum.h"

// Declare error NAME with ok and the given error variants (see SUM_DECL).
#define KC_ERROR_DECL(NAME, ...)                     \
  KC_SUM_DECL(NAME, (ok) __VA_OPT__(,) __VA_ARGS__); \
  KC__ERROR_CATCH(NAME)

// Declare result NAME whose ok variant holds TYPE, with the given error
// variants.
#define KC_RESULT_DECL(NAME, TYPE, ...)                    \
  KC_SUM_DECL(NAME, (ok, TYPE) __VA_OPT__(,) __VA_ARGS__); \
  KC__ERROR_CATCH(NAME)

// Check if the error at E is not ok.
#define kc_is_error(E) ({                    \
  auto kc__ie_e = (E);                       \
                                             \
  kc_requires_valid(kc__ie_e);               \
                                             \
  kc__ie_e->tag != kc_sum_tag(kc__ie_e, ok); \
})

// Evaluate an error expression, returning it from the enclosing function if
// it is not ok. Evaluates to the error.
/////
// int x = try_ret(parse_int(s)).ok;
#define kc_try_ret(...) ({       \
  auto kc__tr_e = (__VA_ARGS__); \
                                 \
  if (kc_is_error(&kc__tr_e)) {  \
    return kc__tr_e;             \
  }                              \
                                 \
  kc__tr_e;                      \
})

// Evaluate an error expression into *E, jumping to LABEL if it is not ok.
// Evaluates to the error.
/////
// try_jmp(&err, cleanup, parse(...));
#define kc_try_jmp(E, LABEL, ...) ({ \
  auto kc__tj_e = (E);               \
                                     \
  kc_requires_valid(kc__tj_e);       \
                                     \
  *kc__tj_e = (__VA_ARGS__);         \
                                     \
  if (kc_is_error(kc__tj_e)) {       \
    goto LABEL;                      \
  }                                  \
                                     \
  *kc__tj_e;                         \
})

////////////////////////////////////////////////////////////////////////////////
// Exceptions

// Type of the handle for catching exceptions of error NAME.
#define kc_catch_t(NAME) struct NAME ## __catch

// Run BODY(catch_t(NAME)* h, void* ctx) with CTX, catching exceptions thrown
// to h. Evaluates to the error thrown, or ok.
#define kc_try(NAME, BODY, CTX) ({          \
  kc_catch_t(NAME) kc__try_h = {};          \
  NAME ## __try(&kc__try_h, (BODY), (CTX)); \
  kc__try_h.err;                            \
})

// Throw error VARIANT, with payload initializer ..., to the handle H.
/////
// throw(h, unexpected, c);
#define kc_throw(H, VARIANT, ...)                                           \
  do {                                                                      \
    auto kc__th_h = (H);                                                    \
                                                                            \
    kc_requires_valid(kc__th_h);                                            \
                                                                            \
    static_assert(kc_sum_tag(&kc__th_h->err, VARIANT)                       \
                  != kc_sum_tag(&kc__th_h->err, ok), "Cannot throw ok");    \
    kc__th_h->err =                                                         \
      kc_sum_new(typeof(kc__th_h->err), VARIANT __VA_OPT__(,) __VA_ARGS__); \
    longjmp(kc__th_h->kc__jb, 1);                                           \
  } while (0)

// Evaluate an error expression, throwing it to the handle H if it is not ok.
// Evaluates to the error.
#define kc_try_throw(H, ...) ({   \
  auto kc__tt_h = (H);            \
                                  \
  kc_requires_valid(kc__tt_h);    \
                                  \
  auto kc__tt_e = (__VA_ARGS__);  \
                                  \
  if (kc_is_error(&kc__tt_e)) {   \
    kc__tt_h->err = kc__tt_e;     \
    longjmp(kc__tt_h->kc__jb, 1); \
  }                               \
                                  \
  kc__tt_e;                       \
})

////////////////////////////////////////////////////////////////////////////////
// Private
//
// NAME__try is the only function which calls setjmp. The handle lives in the
// caller and is only written through a pointer, and the runner's own locals
// are not modified after setjmp, so nothing is clobbered by longjmp. noinline
// keeps setjmp out of the caller's frame.

#define KC__ERROR_CATCH(NAME)                            \
  kc_catch_t(NAME) { jmp_buf kc__jb; struct NAME err; }; \
  [[gnu::noinline, maybe_unused]] static void            \
  NAME ## __try(kc_catch_t(NAME)* h,                     \
                void (*body)(kc_catch_t(NAME)*, void*),  \
                void* ctx) {                             \
    if (setjmp(h->kc__jb) == 0) {                        \
      body(h, ctx);                                      \
    }                                                    \
  }                                                      \
                                                         \
  KC__DECL_END

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_ERROR)
#define ERROR_DECL  KC_ERROR_DECL
#define RESULT_DECL KC_RESULT_DECL
#define is_error    kc_is_error
#define try_ret     kc_try_ret
#define try_jmp     kc_try_jmp
#define catch_t     kc_catch_t
#define try         kc_try
#define throw       kc_throw
#define try_throw   kc_try_throw
#endif
