#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// hash.h - Hash functions for hash tables.
//
// Fast, well-mixed 64-bit hashes: every output bit depends on every input
// bit. Not cryptographic, and not meant to resist chosen collisions.
//
//   - hash_u64: an integer, by SplitMix64's output function (a bijection).
//   - hash_bytes: N bytes, by rapidhash (Nicolas De Carli, MIT), its compact
//     form. Hashes are the same on every platform and match the reference.
//
////////////////////////////////////////////////////////////////////////////////

#include <stdint.h>
#include <string.h>

#include "prelude.h"

// Hash the integer X.
[[nodiscard]] static inline uint64_t
kc_hash_u64(uint64_t x);

// Hash N bytes at P.
KC_ACCESS(read_only, 1, 2) [[nodiscard]] static inline uint64_t
kc_hash_bytes(const void* p, size_t n);

// Hash N bytes at P, with SEED.
KC_ACCESS(read_only, 1, 2) [[nodiscard]] static uint64_t
kc_hash_bytes_seed(const void* p, size_t n, uint64_t seed);

////////////////////////////////////////////////////////////////////////////////
// Private

[[maybe_unused]] static inline uint64_t
kc_hash_u64(uint64_t x) {
  kc_assigns();

  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
  return x ^ (x >> 31);
}

static const uint64_t kc__hash_secret[8] = {
  0x2d358dccaa6c78a5ULL, 0x8bb84b93962eacc9ULL, 0x4b33a62ed433d4a3ULL,
  0x4d5a2da51de1aa47ULL, 0xa0761d6478bd642fULL, 0xe7037ed1a0b428dbULL,
  0x90ed1765281c388cULL, 0xaaaaaaaaaaaaaaaaULL,
};

// The 128-bit product of *A and *B: low half to *A, high half to *B.
static inline void
kc__hash_mum(uint64_t* a, uint64_t* b) {
  kc_requires_valid(a, b);
  kc_assigns(*a, *b);

  *a = kc_mul_wide(*a, *b, b);
}

// The halves of the 128-bit product of A and B, xored.
static inline uint64_t
kc__hash_mix(uint64_t a, uint64_t b) {
  kc_assigns();

  uint64_t hi, lo = kc_mul_wide(a, b, &hi);
  return lo ^ hi;
}

[[maybe_unused]] static uint64_t
kc_hash_bytes_seed(const void* key, size_t n, uint64_t seed) {
  kc_requires_valid_n((const char*) key, n);
  kc_assigns();

  const uint64_t* s = kc__hash_secret;
  const unsigned char* p = key;
  seed ^= kc__hash_mix(seed ^ s[2], s[1]);
  uint64_t a = 0, b = 0;
  size_t i = n;

  if (kc_likely(n <= 16)) {
    if (n >= 8) {
      seed ^= n;
      a = kc_load_le64(p);
      b = kc_load_le64(p + n - 8);
    } else if (n >= 4) {
      seed ^= n;
      a = kc_load_le32(p);
      b = kc_load_le32(p + n - 4);
    } else if (n > 0) {
      a = ((uint64_t) p[0] << 45) | p[n - 1];
      b = p[n >> 1];
    }
  } else {
    if (n > 112) {
      uint64_t s1 = seed, s2 = seed, s3 = seed, s4 = seed, s5 = seed, s6 = seed;

      do {
        seed = kc__hash_mix(kc_load_le64(p) ^ s[0], kc_load_le64(p + 8) ^ seed);
        s1 = kc__hash_mix(kc_load_le64(p + 16) ^ s[1],
                          kc_load_le64(p + 24) ^ s1);
        s2 = kc__hash_mix(kc_load_le64(p + 32) ^ s[2],
                          kc_load_le64(p + 40) ^ s2);
        s3 = kc__hash_mix(kc_load_le64(p + 48) ^ s[3],
                          kc_load_le64(p + 56) ^ s3);
        s4 = kc__hash_mix(kc_load_le64(p + 64) ^ s[4],
                          kc_load_le64(p + 72) ^ s4);
        s5 = kc__hash_mix(kc_load_le64(p + 80) ^ s[5],
                          kc_load_le64(p + 88) ^ s5);
        s6 = kc__hash_mix(kc_load_le64(p + 96) ^ s[6],
                          kc_load_le64(p + 104) ^ s6);

        p += 112;
        i -= 112;
      } while (i > 112);

      seed ^= s1;
      s2 ^= s3;
      s4 ^= s5;
      seed ^= s6;
      s2 ^= s4;
      seed ^= s2;
    }

    // The remaining 16-byte chunks but the last. Nested as in the reference,
    // which a loop is up to 1.4x slower than for 32 to 112 bytes.
    // clang-format off
    if (i > 16) {
      seed = kc__hash_mix(kc_load_le64(p) ^ s[2], kc_load_le64(p + 8) ^ seed);

      if (i > 32) {
        seed = kc__hash_mix(kc_load_le64(p + 16) ^ s[2], kc_load_le64(p + 24) ^ seed);

        if (i > 48) {
          seed = kc__hash_mix(kc_load_le64(p + 32) ^ s[1], kc_load_le64(p + 40) ^ seed);

          if (i > 64) {
            seed = kc__hash_mix(kc_load_le64(p + 48) ^ s[1], kc_load_le64(p + 56) ^ seed);

            if (i > 80) {
              seed = kc__hash_mix(kc_load_le64(p + 64) ^ s[2], kc_load_le64(p + 72) ^ seed);

              if (i > 96) {
                seed = kc__hash_mix(kc_load_le64(p + 80) ^ s[1], kc_load_le64(p + 88) ^ seed);
              }
            }
          }
        }
      }
    }

    // clang-format on
    a = kc_load_le64(p + i - 16) ^ i;
    b = kc_load_le64(p + i - 8);
  }

  a ^= s[1];
  b ^= seed;
  kc__hash_mum(&a, &b);
  return kc__hash_mix(a ^ s[7], b ^ s[1] ^ i);
}

[[maybe_unused]] static inline uint64_t
kc_hash_bytes(const void* p, size_t n) {
  kc_requires_valid_n((const char*) p, n);
  kc_assigns();

  return kc_hash_bytes_seed(p, n, 0);
}

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_HASH)
#define hash_u64        kc_hash_u64
#define hash_bytes      kc_hash_bytes
#define hash_bytes_seed kc_hash_bytes_seed
#endif
