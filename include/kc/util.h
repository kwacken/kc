#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// util.h - Miscellaneous utility functions.
//
// Included in "prelude.h".
//
////////////////////////////////////////////////////////////////////////////////

#include <stdckdint.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "type.h"
#include "contract.h"

// Ignore VAR, suppressing compiler unused warnings.
/////
// void foo(int arg) { IGNORE(arg); }
#define KC_IGNORE(VAR) \
  kc_cast(void, VAR)

// Get length of a built-in array type.
// NOTE: A must be a real C array, not a pointer.
/////
// int xs[4]; array_len(xs) i.e. 4
#define kc_array_len(A) \
  ((sizeof(A)) / (sizeof((A)[0])) + kc__must_be_array(A))

// Get maximum of two values comparable via >.
#define kc_max(A, B) ({                            \
  typeof(A) kc__max_a = (A);                       \
  typeof(B) kc__max_b = (B);                       \
  (kc__max_a > kc__max_b) ? kc__max_a : kc__max_b; \
})

// Get minimum of two values comparable via >.
#define kc_min(A, B) ({                            \
  typeof(A) kc__min_a = (A);                       \
  typeof(B) kc__min_b = (B);                       \
  (kc__min_a > kc__min_b) ? kc__min_b : kc__min_a; \
})

// Swap the values of two references.
/////
// int a = 1, b = 2; swap(&a, &b);
#define kc_swap(A, B)              \
  do {                             \
    typeof(A) kc__swap_a = (A);    \
    typeof(A) kc__swap_b = (B);    \
    auto kc__swap_t = *kc__swap_a; \
    *kc__swap_a = *kc__swap_b;     \
    *kc__swap_b = kc__swap_t;      \
  } while (0)

////////////////////////////////////////////////////////////////////////////////
// Numbers and bits

// Load 8 or 4 bytes at P, at any alignment, as a little-endian integer.
static inline uint64_t
kc_load_le64(const void* p);
static inline uint32_t
kc_load_le32(const void* p);

// Multiply A and B in full: return the low 64 bits of the product, and store
// the high 64 bits at HI.
/////
// uint64_t hi, lo = mul_wide(a, b, &hi);
static inline uint64_t
kc_mul_wide(uint64_t a, uint64_t b, uint64_t* hi);

// Mark the zero bytes of X: each gets its high bit (0x80), all others are 0.
static inline uint64_t
kc_zero_bytes(uint64_t x);

// Gather the high bit of each byte of X: byte i's into bit i.
/////
// byte_mask(zero_bytes(x)) i.e. the zero bytes of x, as 8 bits
static inline uint8_t
kc_byte_mask(uint64_t x);

// Count the trailing zero bits of X, which is not 0: the index of its lowest
// set bit.
static inline unsigned
kc_ctz32(uint32_t x);
static inline unsigned
kc_ctz64(uint64_t x);

// Count the set bits of X.
static inline unsigned
kc_popcount64(uint64_t x);

// Check whether X is a power of two (so not 0).
static inline bool
kc_is_pow2(size_t x);

// Get the number of 64-bit words holding N bits.
/////
// words64(64) i.e. 1, words64(65) i.e. 2
static inline size_t
kc_words64(size_t n);

// Get the mask of bits N % 64 and above, those past N bits in their last
// word, or 0 if N fills it.
/////
// tail64(3) i.e. ~7, tail64(64) i.e. 0
static inline uint64_t
kc_tail64(size_t n);

// Get the least power of two at least X, which must have one in size_t.
/////
// next_pow2(1500) i.e. 2048, next_pow2(2048) i.e. 2048
static inline size_t
kc_next_pow2(size_t x);

// Round the address P down to a multiple of ALIGN, a power of two.
/////
// align_down(p, 4096) i.e. the start of p's 4 KiB page
static inline void*
kc_align_down(const void* p, size_t align);

////////////////////////////////////////////////////////////////////////////////
// System allocator

// Allocate memory for TYPE using system allocator.
/////
// int* x = sys_malloc(int);
#define kc_sys_malloc(TYPE) \
  (kc_cast(kc_pointer(TYPE), (malloc(sizeof(TYPE)))))

// Allocate memory for TYPE with SIZE trailing bytes using system allocator.
#define kc_sys_malloc_flex(TYPE, SIZE) \
  (kc_cast(kc_pointer(TYPE), kc__sys_malloc_add(sizeof(TYPE), (SIZE))))

// Allocate memory for COUNT elements of TYPE using system allocator.
/////
// int* xs = sys_malloc_array(int, 6);
#define kc_sys_malloc_array(TYPE, COUNT) \
  (kc_cast(kc_pointer(TYPE), kc__sys_realloc_mul(NULL, (COUNT), sizeof(TYPE))))

// Allocate memory for TYPE using system allocator and zero it.
#define kc_sys_calloc(TYPE) \
  (kc_cast(kc_pointer(TYPE), (calloc(1, sizeof(TYPE)))))

// Allocate memory for COUNT elements of TYPE using system allocator and zero
// it.
#define kc_sys_calloc_array(TYPE, COUNT) \
  (kc_cast(kc_pointer(TYPE), (calloc((COUNT), sizeof(TYPE)))))

// Allocate aligned memory for TYPE using system allocator.
#define kc_sys_aligned_malloc(TYPE) \
  (kc_cast(kc_pointer(TYPE), (aligned_alloc(alignof(TYPE), sizeof(TYPE)))))

// Allocate aligned memory for COUNT elements of TYPE using system allocator.
#define kc_sys_aligned_malloc_array(TYPE, COUNT) \
  (kc_cast(kc_pointer(TYPE), kc__sys_aligned_mul(alignof(TYPE), (COUNT), sizeof(TYPE))))

// Reallocate PTR for TYPE using system allocator.
#define kc_sys_realloc(TYPE, PTR) \
  (kc_cast(kc_pointer(TYPE), (realloc((PTR), sizeof(TYPE)))))

// Reallocate PTR for COUNT elements of TYPE using system allocator.
#define kc_sys_realloc_array(TYPE, PTR, COUNT) \
  (kc_cast(kc_pointer(TYPE), kc__sys_realloc_mul((PTR), (COUNT), sizeof(TYPE))))

// Free memory allocated by system allocator.
/////
// int* x = sys_malloc(int); ...; sys_free(x);
#define kc_sys_free(PTR) \
  (free(PTR))

////////////////////////////////////////////////////////////////////////////////
// Private

// Zero, or a compile error if A is not an array (e.g. a decayed pointer).
#define kc__must_be_array(A) \
  (0 * sizeof(struct { int kc__mba : 1 - 2 * __builtin_types_compatible_p(typeof(A), typeof(&(A)[0])); }))

// Whether A * B + C fits in size_t, for contracts.
#define kc__size_fits(A, B, C) ({                                      \
  size_t kc__sf_n;                                                     \
  !ckd_mul(&kc__sf_n, (A), (B)) && !ckd_add(&kc__sf_n, kc__sf_n, (C)); \
})

[[maybe_unused]] static inline uint64_t
kc_load_le64(const void* p) {
  kc_requires_valid_n((const char*) p, 8);
  kc_assigns();

  uint64_t v;
  memcpy(&v, p, sizeof(v));
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
  v = __builtin_bswap64(v);
#endif
  return v;
}

[[maybe_unused]] static inline uint32_t
kc_load_le32(const void* p) {
  kc_requires_valid_n((const char*) p, 4);
  kc_assigns();

  uint32_t v;
  memcpy(&v, p, sizeof(v));
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
  v = __builtin_bswap32(v);
#endif
  return v;
}

[[maybe_unused]] static inline uint64_t
kc_mul_wide(uint64_t a, uint64_t b, uint64_t* hi) {
  kc_requires_valid(hi);
  kc_assigns(*hi);

#ifdef __SIZEOF_INT128__
  unsigned __int128 r = (unsigned __int128) a * b;
  *hi = (uint64_t) (r >> 64);
  return (uint64_t) r;
#else
  // By 32-bit halves: a * b = ha hb 2^64 + (ha lb + hb la) 2^32 + la lb.
  uint64_t ha = a >> 32, hb = b >> 32, la = (uint32_t) a, lb = (uint32_t) b;
  uint64_t rh = ha * hb, rm0 = ha * lb, rm1 = hb * la, rl = la * lb;
  uint64_t t = rl + (rm0 << 32), c = t < rl;
  uint64_t lo = t + (rm1 << 32);
  c += lo < t;
  *hi = rh + (rm0 >> 32) + (rm1 >> 32) + c;
  return lo;
#endif
}

[[maybe_unused]] static inline uint64_t
kc_zero_bytes(uint64_t x) {
  kc_assigns();

  // Adding 0x7f to a byte's low 7 bits sets its high bit unless they are all
  // zero; with the byte's own high bit, only zero bytes are left clear. No
  // carry crosses bytes, unlike the inexact (x - 0x01..) & ~x.
  const uint64_t lows = 0x7f7f7f7f7f7f7f7fULL;
  return ~(((x & lows) + lows) | x | lows);
}

[[maybe_unused]] static inline uint8_t
kc_byte_mask(uint64_t x) {
  kc_assigns();

  // Byte i's bit, moved to bit 0 of the byte, times 2^(56 - 7i) lands on bit
  // 56 + i; every other product falls above bit 63 or on a distinct bit below
  // 56, so nothing carries into the top byte.
  const uint64_t highs = 0x8080808080808080ULL;
  return (uint8_t) ((((x & highs) >> 7) * 0x0102040810204080ULL) >> 56);
}

[[maybe_unused]] static inline unsigned
kc_ctz32(uint32_t x) {
  kc_requires(x != 0);
  kc_assigns();
  kc_ensures(kc_result < 32 && (x >> kc_result & 1));

  return (unsigned) __builtin_ctz(x);
}

[[maybe_unused]] static inline unsigned
kc_ctz64(uint64_t x) {
  kc_requires(x != 0);
  kc_assigns();
  kc_ensures(kc_result < 64 && (x >> kc_result & 1));

  return (unsigned) __builtin_ctzll(x);
}

[[maybe_unused]] static inline bool
kc_is_pow2(size_t x) {
  kc_assigns();

  return x != 0 && (x & (x - 1)) == 0;
}

[[maybe_unused]] static inline size_t
kc_words64(size_t n) {
  kc_assigns();
  kc_ensures(kc_result - n / 64 == (n % 64 != 0));

  return n / 64 + (n % 64 != 0);
}

[[maybe_unused]] static inline uint64_t
kc_tail64(size_t n) {
  kc_assigns();

  return n % 64 ? ~(uint64_t) 0 << (n % 64) : 0;
}

[[maybe_unused]] static inline size_t
kc_next_pow2(size_t x) {
  kc_requires(x <= SIZE_MAX / 2 + 1);
  kc_assigns();
  kc_ensures(kc_is_pow2(kc_result) && kc_result >= x
             && (kc_result == 1 || kc_result / 2 < x));

  return x <= 1 ? 1 : (size_t) 1 << (64 - __builtin_clzll((uint64_t) x - 1));
}

[[maybe_unused]] static inline void*
kc_align_down(const void* p, size_t align) {
  kc_requires(kc_is_pow2(align));
  kc_assigns();
  kc_ensures((uintptr_t) kc_result % align == 0
             && (uintptr_t) p - (uintptr_t) kc_result < align);

  return (void*) ((uintptr_t) p & ~(uintptr_t) (align - 1));
}

[[maybe_unused]] static inline unsigned
kc_popcount64(uint64_t x) {
  kc_assigns();
  kc_ensures(kc_result <= 64);

  return (unsigned) __builtin_popcountll(x);
}

// Return P from the system allocator, panicking if it failed.
[[nodiscard, maybe_unused, gnu::returns_nonnull]] static inline void*
kc__sys_check(void* p) {
  kc_assigns();
  kc_ensures(kc_result == p && kc_result != NULL);

  if (p == NULL) {
    kc_panic_oom();
  }

  return p;
}

// Allocations whose size overflows fail with NULL.
[[nodiscard, maybe_unused, gnu::malloc]] static inline void*
kc__sys_malloc_add(size_t size, size_t extra) {
  kc_assigns();
  kc_ensures(kc__size_fits(size, 1, extra) || kc_result == NULL);

  size_t n;
  return ckd_add(&n, size, extra) ? NULL : malloc(n);
}

[[nodiscard, maybe_unused, gnu::alloc_size(2, 3)]] static inline void*
kc__sys_realloc_mul(void* ptr, size_t count, size_t size) {
  kc_assigns();
  kc_ensures(kc__size_fits(count, size, 0) || kc_result == NULL);

  size_t n;

  if (ckd_mul(&n, count, size)) {
    return NULL;
  }

  // As realloc, but ESBMC (8.6) mis-models realloc of a null variable.
  return ptr == NULL ? malloc(n) : realloc(ptr, n);
}

[[nodiscard, maybe_unused, gnu::malloc, gnu::alloc_size(2, 3),
  gnu::alloc_align(1)]]
static inline void*
kc__sys_aligned_mul(size_t align, size_t count, size_t size) {
  kc_requires(kc_is_pow2(align));
  kc_assigns();
  kc_ensures(kc__size_fits(count, size, 0) || kc_result == NULL);
  kc_ensures((uintptr_t) kc_result % align == 0);

  size_t n;
  return ckd_mul(&n, count, size) ? NULL : aligned_alloc(align, n);
}

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_UTIL)
#define IGNORE                   KC_IGNORE
#define array_len                kc_array_len
#define max                      kc_max
#define min                      kc_min
#define swap                     kc_swap
#define load_le64                kc_load_le64
#define load_le32                kc_load_le32
#define mul_wide                 kc_mul_wide
#define zero_bytes               kc_zero_bytes
#define byte_mask                kc_byte_mask
#define ctz32                    kc_ctz32
#define ctz64                    kc_ctz64
#define popcount64               kc_popcount64
#define is_pow2                  kc_is_pow2
#define next_pow2                kc_next_pow2
#define words64                  kc_words64
#define tail64                   kc_tail64
#define align_down               kc_align_down
#define sys_malloc               kc_sys_malloc
#define sys_malloc_flex          kc_sys_malloc_flex
#define sys_malloc_array         kc_sys_malloc_array
#define sys_calloc               kc_sys_calloc
#define sys_calloc_array         kc_sys_calloc_array
#define sys_aligned_malloc       kc_sys_aligned_malloc
#define sys_aligned_malloc_array kc_sys_aligned_malloc_array
#define sys_realloc              kc_sys_realloc
#define sys_realloc_array        kc_sys_realloc_array
#define sys_free                 kc_sys_free
#endif
