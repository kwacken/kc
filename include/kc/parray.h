#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// parray.h - Fat array type (pointer and length), referencing an array.
//
////////////////////////////////////////////////////////////////////////////////

#include "prelude.h"

// Declare a parray NAME for elements TYPE.
#define KC_PARRAY_DECL(NAME, TYPE) \
  struct NAME { kc_pointer(TYPE) val; size_t len; }

#define kc_parray_t(TYPE) \
  KC_PARRAY_DECL(, TYPE)

// Initializer for an empty parray.
/////
// parray_t(int) xs = parray_null;
#define kc_parray_null \
  { .val = NULL, .len = 0 }

// Get underlying pointer of the parray.
#define kc_parray_raw(PARRAY) \
  ((PARRAY)->val)

// Get the number of elements in the parray.
#define kc_parray_len(PARRAY) \
  ((PARRAY)->len)

#define kc_parray_elem_typeof(PARRAY) \
  kc_array_elem_typeof(typeof(kc_parray_raw(PARRAY)))

#define kc_parray_elem_sizeof(PARRAY) \
  (sizeof(kc_parray_elem_typeof(PARRAY)))

// Check the invariant of the parray at PARRAY: its pointer is null only if
// it is empty.
#define kc_parray_valid(PARRAY) ({                                          \
  auto kc__pav_a = (PARRAY);                                                \
  kc__pav_a != NULL                                                         \
    && (kc_parray_raw(kc__pav_a) != NULL || kc_parray_len(kc__pav_a) == 0); \
})

// Get the size of the parray's elements in bytes.
#define kc_parray_sizeof(PARRAY) \
  (kc_parray_elem_sizeof(PARRAY) * kc_parray_len(PARRAY))

// Initialize PARRAY with pointer PTR and length LEN.
/////
// int xs[3]; parray_t(int) p; parray_init(&p, xs, 3);
#define kc_parray_init(PARRAY, PTR, LEN)       \
  do {                                         \
    auto kc__pai_a = (PARRAY);                 \
    auto kc__pai_p = (PTR);                    \
    size_t kc__pai_n = (LEN);                  \
                                               \
    kc_requires_valid_n(kc__pai_p, kc__pai_n); \
                                               \
    kc_parray_raw(kc__pai_a) = kc__pai_p;      \
    kc_parray_len(kc__pai_a) = kc__pai_n;      \
  } while (0)

// Get the element at the index IDX, which must be in bounds.
#define kc_parray_get(PARRAY, IDX) (*({              \
  auto kc__pag_a = (PARRAY);                         \
  size_t kc__pag_i = (size_t) (IDX);                 \
                                                     \
  kc_requires(kc_parray_valid(kc__pag_a));           \
  kc_requires(kc__pag_i < kc_parray_len(kc__pag_a)); \
                                                     \
  &kc_parray_raw(kc__pag_a)[kc__pag_i];              \
}))

// Initialize ITER to cover the parray.
#define kc_parray_ptr_iter(PARRAY, ITER)                                     \
  do {                                                                       \
    auto kc__papi_a = (PARRAY);                                              \
                                                                             \
    kc_requires(kc_parray_valid(kc__papi_a));                                \
                                                                             \
    kc_ptr_iter_init((ITER), kc_parray_raw(kc__papi_a),                      \
                     kc_parray_raw(kc__papi_a) + kc_parray_len(kc__papi_a)); \
  } while (0)

#define kc_parray_foreach(VAR, PARRAY) \
  kc_array_foreach(VAR, kc_parray_len((PARRAY)), kc_parray_raw((PARRAY)))

#define kc_parray_foreach_rev(VAR, PARRAY) \
  kc_array_foreach_rev(VAR, kc_parray_len((PARRAY)), kc_parray_raw((PARRAY)))

#define kc_parray_idx_foreach(VAR, VAR_IDX, PARRAY) \
  kc_array_idx_foreach(VAR, VAR_IDX, kc_parray_len((PARRAY)), kc_parray_raw((PARRAY)))

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_PARRAY)
#define PARRAY_DECL        KC_PARRAY_DECL
#define parray_t           kc_parray_t
#define parray_null        kc_parray_null
#define parray_raw         kc_parray_raw
#define parray_valid       kc_parray_valid
#define parray_len         kc_parray_len
#define parray_elem_typeof kc_parray_elem_typeof
#define parray_elem_sizeof kc_parray_elem_sizeof
#define parray_sizeof      kc_parray_sizeof
#define parray_init        kc_parray_init
#define parray_get         kc_parray_get
#define parray_ptr_iter    kc_parray_ptr_iter
#define parray_foreach     kc_parray_foreach
#define parray_foreach_rev kc_parray_foreach_rev
#define parray_idx_foreach kc_parray_idx_foreach
#endif
