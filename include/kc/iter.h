#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// iter.h - Iteration over ranges, arrays, and pointer iterators.
//
// Included in "prelude.h".
//
////////////////////////////////////////////////////////////////////////////////

#include "pp.h"
#include "type.h"

// In every foreach, VAR may be an existing variable or a declaration, e.g.
// int* x or auto x, scoped to the loop. Its value after the loop is
// unspecified. break and continue behave as in a plain loop.

////////////////////////////////////////////////////////////////////////////////
// Ranges

// Iterate from START to END (exclusive), setting VAR to values of the common
// type of START and END. END is evaluated once.
/////
// range_foreach(size_t i, 0, vec_len(&v)) { ... }
#define kc_range_foreach(VAR, START, END)                                      \
  KC__FOREACH(VAR, kc__fe_i,                                                   \
              (typeof(true ? (START) : (END)) kc__fe_i = (START), kc__fe_e = (END)), \
              kc__fe_i < kc__fe_e, kc__fe_i++)

// Iterate from END (exclusive) down to START, setting VAR; the reverse of
// range_foreach.
/////
// range_foreach_rev(size_t i, 0, n) { ... }
#define kc_range_foreach_rev(VAR, START, END)                                  \
  KC__FOREACH(VAR, --kc__fe_i,                                                 \
              (typeof(true ? (START) : (END)) kc__fe_s = (START), kc__fe_i = (END)), \
              kc__fe_i > kc__fe_s, (void) 0)

////////////////////////////////////////////////////////////////////////////////
// Arrays

// Iterate over ARR of type <type>[LEN], setting VAR to each element's address.
/////
// int xs[3] = { 1, 2, 3 }; array_foreach(int* x, 3, xs) { ... }
#define kc_array_foreach(VAR, LEN, ARR)                                        \
  KC__FOREACH(VAR, kc__fe_p,                                                   \
              (typeof_unqual(&(ARR)[0]) kc__fe_p = (ARR), kc__fe_e = kc__fe_p + (LEN)), \
              kc__fe_p != kc__fe_e, kc__fe_p++)

// Iterate over ARR of type <type>[LEN], in reverse, setting VAR.
#define kc_array_foreach_rev(VAR, LEN, ARR)                                    \
  KC__FOREACH(VAR, --kc__fe_p,                                                 \
              (typeof_unqual(&(ARR)[0]) kc__fe_b = (ARR), kc__fe_p = kc__fe_b + (LEN)), \
              kc__fe_p != kc__fe_b, (void) 0)

// Iterate over ARR of type <type>[LEN], setting VAR_ARR and its size_t index
// VAR_IDX.
/////
// array_idx_foreach(auto x, size_t i, 3, xs) { ... }
#define kc_array_idx_foreach(VAR_ARR, VAR_IDX, LEN, ARR)                       \
  KC__FOREACH2(VAR_ARR, kc__fe_p,                                              \
               VAR_IDX, kc_cast(size_t, kc__fe_p - kc__fe_b),                  \
               (typeof_unqual(&(ARR)[0]) kc__fe_b = (ARR), kc__fe_p = kc__fe_b, \
                kc__fe_e = kc__fe_b + (LEN)),                                  \
               kc__fe_p != kc__fe_e, kc__fe_p++)

// Iterate over ARR of type <type>[LEN], in reverse, setting VAR_ARR and its
// size_t index VAR_IDX.
#define kc_array_idx_foreach_rev(VAR_ARR, VAR_IDX, LEN, ARR)                   \
  KC__FOREACH2(VAR_ARR, --kc__fe_p,                                            \
               VAR_IDX, kc_cast(size_t, kc__fe_p - kc__fe_b),                  \
               (typeof_unqual(&(ARR)[0]) kc__fe_b = (ARR), kc__fe_p = kc__fe_b + (LEN)), \
               kc__fe_p != kc__fe_b, (void) 0)

////////////////////////////////////////////////////////////////////////////////
// Pointer iterators

// Declare a pointer iterator NAME over elements of TYPE.
#define KC_PTR_ITER_DECL(NAME, TYPE) \
  struct NAME { kc_pointer(TYPE) start, end; }

#define kc_ptr_iter_t(TYPE) \
  KC_PTR_ITER_DECL(, TYPE)

// Check the invariant of the iterator at ITER: it does not end before it
// starts.
#define kc_ptr_iter_valid(ITER) ({                         \
  auto kc__piv_i = (ITER);                                 \
  kc__piv_i != NULL && kc__piv_i->start <= kc__piv_i->end; \
})

// Initialize ITER to cover [START, END).
#define kc_ptr_iter_init(ITER, START, END)              \
  do {                                                  \
    auto kc__pii_i = (ITER);                            \
                                                        \
    kc_requires_valid(kc__pii_i);                       \
                                                        \
    kc__pii_i->start = (START); kc__pii_i->end = (END); \
                                                        \
    kc_requires(kc_ptr_iter_valid(kc__pii_i));          \
  } while (0)

#define kc_ptr_iter_finished(ITER) \
  ((ITER)->start == (ITER)->end)

#define kc_ptr_iter_len(ITER) \
  (kc_cast(size_t, ((ITER)->end - (ITER)->start)))

#define kc_ptr_iter_peek(ITER) \
  ((kc_ptr_iter_finished((ITER))) ? NULL : (ITER)->start)

#define kc_ptr_iter_pop(ITER) \
  ((kc_ptr_iter_finished((ITER))) ? NULL : (ITER)->start++)

#define kc_ptr_iter_rev_pop(ITER) \
  ((kc_ptr_iter_finished((ITER))) ? NULL : --(ITER)->end)

// Pop each element from the front of ITER, setting VAR.
#define kc_ptr_iter_foreach(VAR, ITER)                                \
  KC__FOREACH(VAR, kc__fe_p, (typeof((ITER)->start) kc__fe_p = NULL), \
              (kc__fe_p = kc_ptr_iter_pop((ITER))) != NULL, (void) 0)

// Pop each element from the back of ITER, setting VAR.
#define kc_ptr_iter_foreach_rev(VAR, ITER)                            \
  KC__FOREACH(VAR, kc__fe_p, (typeof((ITER)->start) kc__fe_p = NULL), \
              (kc__fe_p = kc_ptr_iter_rev_pop((ITER))) != NULL, (void) 0)

////////////////////////////////////////////////////////////////////////////////
// Private

// Loop with state INIT while COND, advancing with STEP, running the body with
// VAR = VAL.
//
// The body runs in a one-pass inner loop which binds VAR, so VAR may be a
// declaration. The flag kc__fe_k is cleared when the body completes; if the
// body breaks, it stays set, so STEP is skipped and the loop around stops too.
// (STEP may not be valid after the body: slist_mut_foreach after removing the
// tail.)
#define KC__FOREACH(VAR, VAL, INIT, COND, STEP)                     \
  for (bool kc__fe_k = true; kc__fe_k; kc__fe_k = false)            \
    for (KC__UNPAREN INIT; kc__fe_k && (COND);                      \
         kc__fe_k = !kc__fe_k, kc__fe_k ? (void) (STEP) : (void) 0) \
      for (VAR = (VAL); kc__fe_k; kc__fe_k = !kc__fe_k)

// As KC__FOREACH, also binding VAR2 = VAL2. kc__fe_j makes the first binding
// loop run once.
#define KC__FOREACH2(VAR, VAL, VAR2, VAL2, INIT, COND, STEP)              \
  for (bool kc__fe_k = true, kc__fe_j = true; kc__fe_k; kc__fe_k = false) \
    for (KC__UNPAREN INIT; kc__fe_k && (COND);                            \
         kc__fe_k = !kc__fe_k, kc__fe_j = true,                           \
         kc__fe_k ? (void) (STEP) : (void) 0)                             \
      for (VAR = (VAL); kc__fe_j; kc__fe_j = false)                       \
        for (VAR2 = (VAL2); kc__fe_k; kc__fe_k = !kc__fe_k)

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_ITER)
#define range_foreach         kc_range_foreach
#define range_foreach_rev     kc_range_foreach_rev
#define array_foreach         kc_array_foreach
#define array_foreach_rev     kc_array_foreach_rev
#define array_idx_foreach     kc_array_idx_foreach
#define array_idx_foreach_rev kc_array_idx_foreach_rev
#define PTR_ITER_DECL         KC_PTR_ITER_DECL
#define ptr_iter_t            kc_ptr_iter_t
#define ptr_iter_init         kc_ptr_iter_init
#define ptr_iter_valid        kc_ptr_iter_valid
#define ptr_iter_finished     kc_ptr_iter_finished
#define ptr_iter_len          kc_ptr_iter_len
#define ptr_iter_peek         kc_ptr_iter_peek
#define ptr_iter_pop          kc_ptr_iter_pop
#define ptr_iter_rev_pop      kc_ptr_iter_rev_pop
#define ptr_iter_foreach      kc_ptr_iter_foreach
#define ptr_iter_foreach_rev  kc_ptr_iter_foreach_rev
#endif
