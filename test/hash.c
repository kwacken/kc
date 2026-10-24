#include <math.h>
#include <stdint.h>
#include <string.h>

#include "kc/gen.h"
#include "kc/hash.h"
#include "kc/test.h"

// Hashes of N bytes (i * 7 + 1) with seeds 0 and 42, from the reference
// rapidhash: every length boundary of the algorithm.
static const struct {
  size_t n;
  uint64_t h0, h42;
} known[] = {
  { 0, 0x0338dc4be2cecdaeULL, 0x9293ba21a570895dULL },
  { 1, 0xdc3697f74433a2f0ULL, 0xe4bec850da73f077ULL },
  { 2, 0x0017a5a5cef9655fULL, 0xcfc041437301520aULL },
  { 3, 0x42bc1ce4d0ebf222ULL, 0xf53076e12b3c4e4aULL },
  { 4, 0xe3606c4a0295d767ULL, 0x2270509edc5a05d5ULL },
  { 7, 0xe488591943a7b7a8ULL, 0x47deaa59f0eff146ULL },
  { 8, 0x0c5f6fc2cf60b07aULL, 0xdbd6200c6e1272d1ULL },
  { 9, 0xa565f0d988e3db26ULL, 0x20025252fd55a61eULL },
  { 15, 0xbd139c5b40160e4dULL, 0x23261b28edd8eb9bULL },
  { 16, 0xccd2d32fbdbc501fULL, 0xee8f43a4d5a3a774ULL },
  { 17, 0xa7bba4a87e6814c5ULL, 0x0273744c088a4f5cULL },
  { 32, 0xde5bb4d16e4d0d4fULL, 0x8534dcfec152db34ULL },
  { 33, 0x3745e0941feca6feULL, 0x13c4c54b9054e33bULL },
  { 48, 0x0c440a87a51afb38ULL, 0xdf1ee555dfb11b6aULL },
  { 64, 0x8a0d9a28d53f997dULL, 0xaaf3a254d61f5c7dULL },
  { 65, 0x56204e78241cd869ULL, 0xcefb613a1ac9ac67ULL },
  { 80, 0xde486995c063696bULL, 0x2b405f37fb312dbeULL },
  { 96, 0x2db6188e182d8313ULL, 0x06f86335e07ec86aULL },
  { 97, 0x582cb6e758865600ULL, 0x535ea58d6f0d2ed1ULL },
  { 112, 0xb763c5b991abda0cULL, 0xc03d77e4a09b45d8ULL },
  { 113, 0xc8f3bd2979de6390ULL, 0x7830c6c8d4cc488eULL },
  { 224, 0x386ee46bdda4efc8ULL, 0x791773498177f157ULL },
  { 225, 0xd559866741c88c12ULL, 0x508ce16970c9fc21ULL },
  { 300, 0xb90f78eae80dc606ULL, 0xba1b25bc15469477ULL },
};

TEST(hash, known_answers, r) {
  IGNORE(r);
  unsigned char buf[300];

  range_foreach(size_t i, 0UL, sizeof(buf)) {
    buf[i] = (unsigned char) (i * 7 + 1);
  }

  range_foreach(size_t i, 0UL, kc_array_len(known)) {
    checkf(hash_bytes(buf, known[i].n) == known[i].h0, "n = %zu", known[i].n);
    checkf(hash_bytes_seed(buf, known[i].n, 42) == known[i].h42, "n = %zu",
           known[i].n);
  }
}

// The hash depends on the bytes, not their alignment.
TEST(hash, alignment, r) {
  IGNORE(r);
  unsigned char a[300], b[308];
  size_t n = gen_size(sizeof(a)), off = gen_range(size_t, 0, 8);
  gen_bytes(a, n);

  if (n > 0) {
    memcpy(b + off, a, n);
  }

  check_eq(hash_bytes(a, n), hash_bytes(b + off, n));
}

////////////////////////////////////////////////////////////////////////////////
// Avalanche: flipping any input bit flips each output bit with probability
// about 1/2, for every pair of input and output bits. With 2000 samples per
// pair, chance moves an estimate by about 0.011, so a bound of 0.1 holds for
// a good hash, while a weak one has pairs near 0 or 1 (a single folded
// multiply reaches 0.47 off). Pooling all input bits would hide such pairs.

static constexpr size_t SAMPLES = 2000;

// Check the hash H of N-byte keys, for N up to 33.
static void
avalanche(uint64_t (*h)(const unsigned char*, size_t), size_t n) {
  static unsigned flips[33 * 8][64];
  memset(flips, 0, sizeof(flips));
  unsigned char key[33];
  uint64_t s = 1;

  for (size_t k = 0; k < SAMPLES; ++k) {
    range_foreach(size_t i, 0UL, n) {
      key[i] = (unsigned char) hash_u64(s++);
    }

    uint64_t x = h(key, n);

    range_foreach(size_t b, 0UL, 8 * n) {
      key[b / 8] ^= (unsigned char) (1 << (b % 8));
      uint64_t d = x ^ h(key, n);
      key[b / 8] ^= (unsigned char) (1 << (b % 8));

      range_foreach(int j, 0, 64) {
        flips[b][j] += (unsigned) ((d >> j) & 1);
      }
    }
  }

  double worst = 0;
  size_t wb = 0;
  int wj = 0;

  range_foreach(size_t b, 0UL, 8 * n) {
    range_foreach(int j, 0, 64) {
      double e = fabs((double) flips[b][j] / (double) SAMPLES - 0.5);

      if (e > worst) {
        worst = e, wb = b, wj = j;
      }
    }
  }

  checkf(worst < 0.1,
         "%zu bytes: input bit %zu flips output bit %d with "
         "p off by %.3f",
         n, wb, wj, worst);
}

static uint64_t
u64(const unsigned char* k, size_t n) {
  IGNORE(n);
  return hash_u64(load_le64(k));
}

static uint64_t
bytes(const unsigned char* k, size_t n) {
  return hash_bytes(k, n);
}

TEST(hash, avalanche_u64, r) {
  IGNORE(r);
  avalanche(u64, 8);
}

// Each length path: under 4 bytes, 4 to 16, and over 16.
TEST(hash, avalanche_bytes, r) {
  IGNORE(r);
  avalanche(bytes, 3);
  avalanche(bytes, 8);
  avalanche(bytes, 16);
  avalanche(bytes, 33);
}
