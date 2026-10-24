#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// bitvec.h - A growable vector of bits, over a vec of 64-bit words.
//
// Bit i is bit i % 64 of word i / 64. Bits past the length in the last word
// are kept zero, so whole words can be counted and compared.
//
// struct kc_bitvec b = bitvec_new();
// bitvec_push(&b, true);
// bitvec_foreach(size_t i, &b) printf("%zu\n", i);  // each set bit
// bitvec_destroy(&b);
//
////////////////////////////////////////////////////////////////////////////////

#include <stdint.h>
#include <string.h>

#include "prelude.h"
#include "vec.h"

KC_VEC_DECL(kc__bitvec_words, uint64_t);

struct kc_bitvec {
  struct kc__bitvec_words words;
  size_t len; // In bits.
};

// Create an empty bitvec, allocating nothing.
[[nodiscard]] static inline struct kc_bitvec
kc_bitvec_new(void);

// Free the words of B, leaving it empty.
static inline void
kc_bitvec_destroy(struct kc_bitvec* b);

// Get the length of B in bits.
static inline size_t
kc_bitvec_len(const struct kc_bitvec* b);

// Get, set and flip bit I of B, which must be within its length.
static inline bool
kc_bitvec_get(const struct kc_bitvec* b, size_t i);
static inline void
kc_bitvec_set(struct kc_bitvec* b, size_t i, bool v);
static inline void
kc_bitvec_flip(struct kc_bitvec* b, size_t i);

// Append bit V to B; remove and return its last bit, which it must have.
static inline void
kc_bitvec_push(struct kc_bitvec* b, bool v);
static inline bool
kc_bitvec_pop(struct kc_bitvec* b);

// Set the length of B to N bits: new bits are 0, and bits past N dropped.
static inline void
kc_bitvec_resize(struct kc_bitvec* b, size_t n);

// Make B empty, keeping its words' capacity.
static inline void
kc_bitvec_clear(struct kc_bitvec* b);

// Make room in B for N bits in all.
static inline void
kc_bitvec_reserve(struct kc_bitvec* b, size_t n);

// Count the set bits of B.
static inline size_t
kc_bitvec_count(const struct kc_bitvec* b);

// Check whether A and B have the same length and bits.
static inline bool
kc_bitvec_eq(const struct kc_bitvec* a, const struct kc_bitvec* b);

// Check the invariant of the bitvec at B: its words are a valid vec, exactly
// enough for its length, and the bits past its length are zero.
static inline bool
kc_bitvec_valid(const struct kc_bitvec* b);

// Iterate over the indices of the set bits of B, in order, setting VAR (which
// may be a declaration, as size_t i). The body may not change B; debug builds
// check it.
#define kc_bitvec_foreach(VAR, B)                                        \
  KC__FOREACH(VAR, kc__bitvec_iter_index(&kc__fe_it),                    \
              (struct kc__bitvec_iter kc__fe_it = kc__bitvec_iter((B))), \
              kc__bitvec_iter_more(&kc__fe_it),                          \
              kc__bitvec_iter_next(&kc__fe_it))

////////////////////////////////////////////////////////////////////////////////
// Private

static constexpr size_t KC__BITVEC_W = 64;

[[maybe_unused]] static inline bool
kc_bitvec_valid(const struct kc_bitvec* b) {
  kc_assigns();

  if (b == nullptr || !kc_vec_valid(&b->words)
      || kc_vec_len(&b->words) != kc_words64(b->len)) {
    return false;
  }

  return b->len % KC__BITVEC_W == 0
         || !(*kc_vec_back(&b->words) & kc_tail64(b->len));
}

[[maybe_unused]] static inline struct kc_bitvec
kc_bitvec_new(void) {
  kc_assigns();
  kc_ensures(kc_bitvec_valid(&kc_result) && kc_result.len == 0);

  return (struct kc_bitvec) {
    .words = kc_vec_new_w_cap(struct kc__bitvec_words, 0),
  };
}

[[maybe_unused]] static inline void
kc_bitvec_destroy(struct kc_bitvec* b) {
  kc_requires_valid(b);
  kc_requires(kc_bitvec_valid(b));
  kc_assigns(*b);
  kc_ensures(kc_bitvec_valid(b) && b->len == 0);

  kc_vec_destroy(&b->words);
  b->len = 0;
}

[[maybe_unused]] static inline size_t
kc_bitvec_len(const struct kc_bitvec* b) {
  kc_requires_valid(b);
  kc_assigns();

  return b->len;
}

// The word holding bit I of B.
static inline uint64_t*
kc__bitvec_word(const struct kc_bitvec* b, size_t i) {
  kc_requires_valid(b);
  kc_requires(kc_bitvec_valid(b) && i < b->len);
  kc_assigns();

  return &kc_vec_raw(&b->words)[i / KC__BITVEC_W];
}

[[maybe_unused]] static inline bool
kc_bitvec_get(const struct kc_bitvec* b, size_t i) {
  kc_assigns();

  return *kc__bitvec_word(b, i) >> (i % KC__BITVEC_W) & 1;
}

[[maybe_unused]] static inline void
kc_bitvec_set(struct kc_bitvec* b, size_t i, bool v) {
  kc_assigns(*kc__bitvec_word(b, i));
  kc_ensures(kc_bitvec_get(b, i) == v);

  uint64_t* w = kc__bitvec_word(b, i);
  uint64_t m = (uint64_t) 1 << (i % KC__BITVEC_W);
  *w = v ? *w | m : *w & ~m;
}

[[maybe_unused]] static inline void
kc_bitvec_flip(struct kc_bitvec* b, size_t i) {
  kc_assigns(*kc__bitvec_word(b, i));
  kc_ensures(kc_bitvec_get(b, i) != kc_old(kc_bitvec_get(b, i)));

  *kc__bitvec_word(b, i) ^= (uint64_t) 1 << (i % KC__BITVEC_W);
}

[[maybe_unused]] static inline void
kc_bitvec_push(struct kc_bitvec* b, bool v) {
  kc_requires_valid(b);
  kc_requires(kc_bitvec_valid(b) && b->len < SIZE_MAX);
  kc_assigns(*b);
  kc_ensures(kc_bitvec_valid(b) && b->len == kc_old(b->len) + 1);

  if (b->len % KC__BITVEC_W == 0) {
    kc_vec_push(&b->words, 0);
  }

  ++b->len;

  if (v) {
    kc_bitvec_set(b, b->len - 1, true);
  }
}

[[maybe_unused]] static inline bool
kc_bitvec_pop(struct kc_bitvec* b) {
  kc_requires_valid(b);
  kc_requires(kc_bitvec_valid(b) && b->len > 0);
  kc_assigns(*b);
  kc_ensures(kc_bitvec_valid(b) && b->len == kc_old(b->len) - 1);

  bool v = kc_bitvec_get(b, b->len - 1);
  kc_bitvec_set(b, b->len - 1, false);

  if (--b->len % KC__BITVEC_W == 0) {
    kc_vec_vpop(&b->words);
  }

  return v;
}

[[maybe_unused]] static inline void
kc_bitvec_resize(struct kc_bitvec* b, size_t n) {
  kc_requires_valid(b);
  kc_requires(kc_bitvec_valid(b));
  kc_assigns(*b);
  kc_ensures(kc_bitvec_valid(b) && b->len == n);

  size_t w = kc_words64(n);
  kc_vec_reserve(&b->words, w);

  while (kc_vec_len(&b->words) < w) {
    kc_vec_push(&b->words, 0);
  }

  while (kc_vec_len(&b->words) > w) {
    kc_vec_vpop(&b->words);
  }

  if (n < b->len && n % KC__BITVEC_W) {
    *kc_vec_back(&b->words) &= ~kc_tail64(n);
  }

  b->len = n;
}

[[maybe_unused]] static inline void
kc_bitvec_clear(struct kc_bitvec* b) {
  kc_requires_valid(b);
  kc_requires(kc_bitvec_valid(b));
  kc_assigns(*b);
  kc_ensures(kc_bitvec_valid(b) && b->len == 0);

  kc_vec_clear(&b->words);
  b->len = 0;
}

[[maybe_unused]] static inline void
kc_bitvec_reserve(struct kc_bitvec* b, size_t n) {
  kc_requires_valid(b);
  kc_requires(kc_bitvec_valid(b));
  kc_assigns(b->words);

  kc_vec_reserve(&b->words, kc_words64(n));
}

[[maybe_unused]] static inline size_t
kc_bitvec_count(const struct kc_bitvec* b) {
  kc_requires_valid(b);
  kc_requires(kc_bitvec_valid(b));
  kc_assigns();
  kc_ensures(kc_result <= b->len);

  size_t n = 0;

  kc_vec_foreach(const uint64_t* w, &b->words) {
    n += kc_popcount64(*w);
  }

  return n;
}

[[maybe_unused]] static inline bool
kc_bitvec_eq(const struct kc_bitvec* a, const struct kc_bitvec* b) {
  kc_requires_valid(a, b);
  kc_requires(kc_bitvec_valid(a) && kc_bitvec_valid(b));
  kc_assigns();

  // Bits past the lengths are zero, so equal bits are equal words.
  return a->len == b->len
         && (a->len == 0
             || !memcmp(kc_vec_raw(&a->words), kc_vec_raw(&b->words),
                        kc_vec_len(&a->words) * sizeof(uint64_t)));
}

////////////////////////////////////////////////////////////////////////////////
// Iteration
//
// Word by word, over each word's set bits. The words and length are recorded
// so debug builds find the bitvec changed during iteration.

struct kc__bitvec_iter {
  const struct kc_bitvec* b;
  const uint64_t* raw;
  size_t len, w;
  uint64_t bits; // Bits of word w not yet visited.
};

static inline struct kc__bitvec_iter
kc__bitvec_iter(const struct kc_bitvec* b) {
  kc_requires_valid(b);
  kc_requires(kc_bitvec_valid(b));
  kc_assigns();

  const uint64_t* raw = kc_vec_raw(&b->words);
  return (struct kc__bitvec_iter) { b, raw, b->len, 0, b->len ? raw[0] : 0 };
}

// Whether I has a set bit left, moving to the next word which has one.
static inline bool
kc__bitvec_iter_more(struct kc__bitvec_iter* i) {
  kc_requires_valid(i, i->b);

  // Not changed since the iteration began.
  kc_requires(kc_vec_raw(&i->b->words) == i->raw && i->b->len == i->len);
  kc_assigns(*i);

  size_t n = kc_words64(i->len);

  while (kc_loop_invariant(i->w < n || n == 0), i->bits == 0 && i->w + 1 < n) {
    i->bits = i->raw[++i->w];
  }

  return i->bits != 0;
}

static inline size_t
kc__bitvec_iter_index(const struct kc__bitvec_iter* i) {
  kc_requires_valid(i);
  kc_requires(i->bits != 0);
  kc_assigns();

  return i->w * KC__BITVEC_W + kc_ctz64(i->bits);
}

static inline void
kc__bitvec_iter_next(struct kc__bitvec_iter* i) {
  kc_requires_valid(i);
  kc_requires(i->bits != 0);
  kc_assigns(i->bits);

  i->bits &= i->bits - 1;
}

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_BITVEC)
#define bitvec_new     kc_bitvec_new
#define bitvec_destroy kc_bitvec_destroy
#define bitvec_len     kc_bitvec_len
#define bitvec_get     kc_bitvec_get
#define bitvec_set     kc_bitvec_set
#define bitvec_flip    kc_bitvec_flip
#define bitvec_push    kc_bitvec_push
#define bitvec_pop     kc_bitvec_pop
#define bitvec_resize  kc_bitvec_resize
#define bitvec_clear   kc_bitvec_clear
#define bitvec_reserve kc_bitvec_reserve
#define bitvec_count   kc_bitvec_count
#define bitvec_eq      kc_bitvec_eq
#define bitvec_valid   kc_bitvec_valid
#define bitvec_foreach kc_bitvec_foreach
#endif
