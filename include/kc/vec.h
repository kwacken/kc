#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// vec.h - A generic growable array implementation.
//
// Running out of system memory panics. Under AddressSanitizer or valgrind
// (mem.h), elements past the length are inaccessible.
//
////////////////////////////////////////////////////////////////////////////////

#include <string.h>

#include "prelude.h"
#include "parray.h"
#include "region.h"
#include "mem.h"

// Declare a growable array NAME for elements TYPE.
#define KC_VEC_DECL(NAME, TYPE) \
  struct NAME { size_t cap; kc_parray_t(TYPE) parray; }

#define kc_vec_t(TYPE) \
  KC_VEC_DECL(, TYPE)

// Get pointer to the raw parray of the vector.
#define kc_vec_parray(VEC) \
  ((VEC)->parray)

// Get underlying pointer of the vector.
#define kc_vec_raw(VEC) \
  (kc_parray_raw(&kc_vec_parray(VEC)))

// Get the number of elements in the vec. Not assignable: the length changes
// only through the vec operations.
#define kc_vec_len(VEC) \
  ((size_t) kc_parray_len(&kc_vec_parray(VEC)))

#define kc_vec_elem_typeof(VEC) \
  kc_parray_elem_typeof(&kc_vec_parray(VEC))

#define kc_vec_elem_sizeof(VEC) \
  kc_parray_elem_sizeof(&kc_vec_parray(VEC))

// Get the capacity of the vec.
#define kc_vec_cap(VEC) \
  ((VEC)->cap)

// Check the invariant of the vec at VEC: its length is within its capacity,
// which fits in memory, and it has an array exactly when it has capacity.
#define kc_vec_valid(VEC) ({                                                 \
  auto kc__vv_v = (VEC);                                                     \
  kc__vv_v != NULL && kc_vec_len(kc__vv_v) <= kc_vec_cap(kc__vv_v)           \
    && (kc_vec_raw(kc__vv_v) == NULL) == (kc_vec_cap(kc__vv_v) == 0)         \
    && kc__size_fits(kc_vec_cap(kc__vv_v), kc_vec_elem_sizeof(kc__vv_v), 0); \
})

// Allocate a new vec of VEC_TYPE with initial capacity CAP.
#define kc_vec_new_w_cap(VEC_TYPE, CAP) ({ \
  VEC_TYPE kc__vn_v = {};                  \
  kc_vec_reserve(&kc__vn_v, (CAP));        \
  kc__vn_v;                                \
})

// Allocate a new vec of the type.
#define kc_vec_new(VEC_TYPE) kc_vec_new_w_cap(VEC_TYPE, 8)

// Destroy a vec, freeing its underlying array and leaving it empty.
#define kc_vec_destroy(VEC)                            \
  do {                                                 \
    auto kc__vd_v = (VEC);                             \
                                                       \
    kc_requires(kc_vec_valid(kc__vd_v));               \
                                                       \
    kc_sys_free(kc_vec_raw(kc__vd_v));                 \
    kc_parray_init(&kc_vec_parray(kc__vd_v), NULL, 0); \
    kc_vec_cap(kc__vd_v) = 0;                          \
  } while (0)

// Put a value, referenced by PTR, at the end of the vec. PTR may point into
// the vec itself: the value is copied before the vec grows.
#define kc_vec_push_ref(VEC, PTR)                                              \
  do {                                                                         \
    auto kc__vpr_v = (VEC);                                                    \
                                                                               \
    kc_requires(kc_vec_valid(kc__vpr_v));                                      \
                                                                               \
    kc_pointer(const kc_vec_elem_typeof(kc__vpr_v)) kc__vpr_p = (PTR);         \
    kc_vec_elem_typeof(kc__vpr_v) kc__vpr_x = *kc__vpr_p;                      \
    size_t kc__vpr_n = kc_vec_len(kc__vpr_v);                                  \
    kc_vec_raw(kc__vpr_v) = kc__vec_grow(kc_vec_raw(kc__vpr_v), &kc_vec_cap(kc__vpr_v), \
                                         kc__vpr_n, kc__vpr_n + 1,             \
                                         kc_vec_elem_sizeof(kc__vpr_v));       \
    kc__vec_set_len(kc__vpr_v, kc__vpr_n + 1);                                 \
    kc_vec_raw(kc__vpr_v)[kc__vpr_n] = kc__vpr_x;                              \
  } while (0)

// Put a value VAL at the end of the vec.
#define kc_vec_push(VEC, VAL)                      \
  do {                                             \
    auto kc__vp_v = (VEC);                         \
    kc_vec_elem_typeof(kc__vp_v) kc__vp_x = (VAL); \
    kc_vec_push_ref(kc__vp_v, &kc__vp_x);          \
  } while (0)

// Get the element at the index IDX, which must be in bounds.
#define kc_vec_get(VEC, IDX) \
  kc_parray_get(&kc_vec_parray(kc__vec_checked(VEC)), (IDX))

// Get a pointer to the last element in the vec, which must not be empty.
#define kc_vec_back(VEC) \
  (&kc_vec_get((VEC), kc_vec_len((VEC)) - 1))

// Remove the last element of the vec.
#define kc_vec_vpop(VEC)                                   \
  do {                                                     \
    auto kc__vvp_v = (VEC);                                \
                                                           \
    kc_requires(kc_vec_len(kc__vvp_v) > 0);                \
                                                           \
    kc__vec_set_len(kc__vvp_v, kc_vec_len(kc__vvp_v) - 1); \
  } while (0)

// Remove the last element of the vec, returning its value.
#define kc_vec_pop(VEC) ({                                                \
  auto kc__vpop_v = (VEC);                                                \
                                                                          \
  kc_requires(kc_vec_valid(kc__vpop_v) && kc_vec_len(kc__vpop_v) > 0);    \
                                                                          \
  typeof(*kc_vec_back(kc__vpop_v)) kc__vpop_x = *kc_vec_back(kc__vpop_v); \
  kc_vec_vpop(kc__vpop_v);                                                \
  kc__vpop_x;                                                             \
})

// Clear the vec, removing all elements.
#define kc_vec_clear(VEC)      \
  do {                         \
    kc__vec_set_len((VEC), 0); \
  } while (0)

// Reserve space for CAP elements in the vec.
#define kc_vec_reserve(VEC, CAP)                                               \
  do {                                                                         \
    auto kc__vr_v = (VEC);                                                     \
                                                                               \
    kc_requires(kc_vec_valid(kc__vr_v));                                       \
                                                                               \
    kc_vec_raw(kc__vr_v) = kc__vec_reserve(kc_vec_raw(kc__vr_v), &kc_vec_cap(kc__vr_v), \
                                           kc_vec_len(kc__vr_v), (CAP),        \
                                           kc_vec_elem_sizeof(kc__vr_v));      \
  } while (0)

// Return ptr_iter for the vec.
/////
// The lifetime of the ptr_iter is tied to immutable usage of the vec.
#define kc_vec_ptr_iter(VEC, ITER)                   \
  do {                                               \
    kc_parray_ptr_iter(&kc_vec_parray(VEC), (ITER)); \
  } while (0)

// Iterate over the elements of the vec.
#define kc_vec_foreach(VAR, VEC) \
  kc_array_foreach(VAR, kc_vec_len((VEC)), kc_vec_raw((VEC)))

// Iterate over the elements of the vec in reverse.
#define kc_vec_foreach_rev(VAR, VEC) \
  kc_array_foreach_rev(VAR, kc_vec_len((VEC)), kc_vec_raw((VEC)))

// Iterate over the elements of the vec, with their index in VAR_IDX.
#define kc_vec_idx_foreach(VAR, VAR_IDX, VEC) \
  kc_array_idx_foreach(VAR, VAR_IDX, kc_vec_len((VEC)), kc_vec_raw((VEC)))

// Iterate over the elements of the array, in reverse, with their index.
#define kc_vec_idx_foreach_rev(VAR, VAR_IDX, VEC) \
  kc_array_idx_foreach_rev(VAR, VAR_IDX, kc_vec_len((VEC)), kc_vec_raw((VEC)))

// Create a new vec stored in region REG with capacity CAP.
#define kc_vec_r_new_w_cap(REG, VEC_TYPE, CAP) ({         \
  kc_pointer(VEC_TYPE) kc__rnv_v =                        \
    kc_r_new_struct((REG), kc__vec_destructor, VEC_TYPE); \
  *kc__rnv_v = kc_vec_new_w_cap(VEC_TYPE, (CAP));         \
  kc__rnv_v;                                              \
})

// Create a new vec stored in region REG.
#define kc_vec_r_new(REG, VEC_TYPE) kc_vec_r_new_w_cap(REG, VEC_TYPE, 8)

////////////////////////////////////////////////////////////////////////////////
// Private

// VEC, after checking that it is valid.
#define kc__vec_checked(VEC) ({        \
  auto kc__vc_v = (VEC);               \
                                       \
  kc_requires(kc_vec_valid(kc__vc_v)); \
                                       \
  kc__vc_v;                            \
})

// Set the length of the vec to N, within its capacity.
#define kc__vec_set_len(VEC, N)                                                \
  do {                                                                         \
    auto kc__vsl_v = (VEC);                                                    \
    size_t kc__vsl_n = (N);                                                    \
                                                                               \
    kc_requires(kc_vec_valid(kc__vsl_v) && kc__vsl_n <= kc_vec_cap(kc__vsl_v)); \
                                                                               \
    kc__mem_array(kc_vec_raw(kc__vsl_v), kc_vec_cap(kc__vsl_v),                \
                  kc_vec_len(kc__vsl_v), kc__vsl_n, kc_vec_elem_sizeof(kc__vsl_v)); \
    kc_parray_len(&kc_vec_parray(kc__vsl_v)) = kc__vsl_n;                      \
  } while (0)

// Capacity after growing from CAP: doubled, and at least 8. Doubling must not
// overflow (it panics).
[[maybe_unused]] static inline size_t
kc__vec_next_cap(size_t cap) {
  kc_requires(cap <= SIZE_MAX / 2);
  kc_assigns();
  kc_ensures(kc_result == (cap * 2 > 8 ? cap * 2 : 8));

  size_t n;

  if (ckd_mul(&n, cap, 2)) {
    kc_panicf("Allocation size overflow");
  }

  return kc_max(n, (size_t) 8);
}

// Resize RAW, an array of *CAP elements of SIZE bytes with LEN in use, to hold
// exactly NEED elements if it holds fewer. Returns the (possibly moved) array.
[[nodiscard, maybe_unused]] static inline void*
kc__vec_reserve(void* raw, size_t* cap, size_t len, size_t need, size_t size) {
  kc_requires_valid(cap);
  kc_requires_valid_n((char*) raw, *cap * size);
  kc_requires(len <= *cap && size > 0 && kc__size_fits(need, size, 0));
  kc_assigns(*cap);
  kc_ensures(*cap == (kc_old(*cap) >= need ? kc_old(*cap) : need));

  if (need > *cap) {
    raw = kc__sys_check(kc__sys_realloc_mul(raw, need, size));
    *cap = need;
    kc__mem_array(raw, need, need, len, size);
  }

  return raw;
}

// As kc__vec_reserve, but growing geometrically, to hold NEED > 0 elements.
[[nodiscard, maybe_unused, gnu::returns_nonnull]] static inline void*
kc__vec_grow(void* raw, size_t* cap, size_t len, size_t need, size_t size) {
  kc_requires_valid(cap);
  kc_assigns(*cap);
  kc_ensures(*cap >= need && *cap >= kc_old(*cap));
  kc_ensures(need <= kc_old(*cap) ? *cap == kc_old(*cap) : *cap >= 8);

  if (need <= *cap) {
    return raw;
  }

  // Checked only when growing, the only path that relies on them.
  kc_requires_valid_n((char*) raw, *cap * size);
  kc_requires(len <= *cap && *cap <= SIZE_MAX / 2 && size > 0 && need > 0);
  kc_requires((raw == NULL) == (*cap == 0));
  kc_requires(kc__size_fits(need, size, 0) && kc__size_fits(*cap * 2, size, 0)
              && kc__size_fits(8, size, 0));

  return kc__vec_reserve(raw, cap, len, kc_max(kc__vec_next_cap(*cap), need),
                         size);
}

[[maybe_unused]] static inline void
kc__vec_destructor(void* v) {
  kc_requires_valid(v);

  kc_vec_t(char)* vec = kc_cast(typeof(vec), v);
  kc_vec_destroy(vec);
}

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_VEC)
#define VEC_DECL           KC_VEC_DECL
#define vec_t              kc_vec_t
#define vec_parray         kc_vec_parray
#define vec_raw            kc_vec_raw
#define vec_len            kc_vec_len
#define vec_elem_typeof    kc_vec_elem_typeof
#define vec_elem_sizeof    kc_vec_elem_sizeof
#define vec_cap            kc_vec_cap
#define vec_valid          kc_vec_valid
#define vec_new_w_cap      kc_vec_new_w_cap
#define vec_new            kc_vec_new
#define vec_destroy        kc_vec_destroy
#define vec_push_ref       kc_vec_push_ref
#define vec_push           kc_vec_push
#define vec_get            kc_vec_get
#define vec_back           kc_vec_back
#define vec_vpop           kc_vec_vpop
#define vec_pop            kc_vec_pop
#define vec_clear          kc_vec_clear
#define vec_reserve        kc_vec_reserve
#define vec_ptr_iter       kc_vec_ptr_iter
#define vec_foreach        kc_vec_foreach
#define vec_foreach_rev    kc_vec_foreach_rev
#define vec_idx_foreach    kc_vec_idx_foreach
#define vec_idx_foreach_rev kc_vec_idx_foreach_rev
#define vec_r_new_w_cap    kc_vec_r_new_w_cap
#define vec_r_new          kc_vec_r_new
#endif
