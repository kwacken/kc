////////////////////////////////////////////////////////////////////////////////
//
// hash.c - rapidhash (hash_bytes) by key length, and against it the integer
// mixer (hash_u64) on 8-byte keys.
//
// Each run hashes the keys of LEN bytes in a 64 KiB buffer of random bytes,
// which stays in L2, so hashing rather than memory is measured.
//
////////////////////////////////////////////////////////////////////////////////

#include <stdint.h>
#include <string.h>

#include "kc/bench.h"
#include "kc/hash.h"

enum { BUF = 1 << 16 };

static unsigned char*
buffer(void) {
  static unsigned char buf[BUF];
  uint64_t x = 1;

  for (size_t i = 0; i < BUF; ++i) {
    x = x * 6364136223846793005ULL + 1442695040888963407ULL;
    buf[i] = (unsigned char) (x >> 56);
  }

  return buf;
}

// Hash each key of LEN bytes in the buffer with H(KEY, LEN).
#define HASH_KEYS(B, H)                         \
  do {                                          \
    size_t len = bench_param(B), n = BUF / len; \
    const unsigned char* buf = buffer();        \
                                                \
    bench_time(B) {                             \
      size_t s = 0;                             \
                                                \
      for (size_t i = 0; i < n; ++i) {          \
        s ^= H(buf + i * len, len);             \
      }                                         \
                                                \
      bench_keep(s);                            \
    }                                           \
                                                \
    bench_ops(B, n);                            \
  } while (0)

BENCH_BASELINE(hash, rapidhash, b, 4, 8, 16, 32, 64, 256, 4096) {
  HASH_KEYS(b, hash_bytes);
}

// An 8-byte integer key, read from the buffer.
static inline uint64_t
u64(const void* p, size_t len) {
  KC_IGNORE(len);
  uint64_t x;
  memcpy(&x, p, sizeof(x));
  return hash_u64(x);
}

BENCH(hash, mixer, b, 8) {
  HASH_KEYS(b, u64);
}
