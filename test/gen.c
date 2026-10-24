#include <limits.h>
#include <stdint.h>

#include "kc/gen.h"
#include "kc/test.h"

TEST(gen, zero_is_simplest, r) {
  IGNORE(r);
  kc__test_stream_init(nullptr, 0, 0);
  check_eq(gen(int), 0);
  check_eq(gen(unsigned), 0U);
  check_eq(gen(bool), false);
  check_eq(gen_range(int, -5, 5), 0);
  check_eq(gen_range(int, 3, 9), 3);
  check_eq(gen_range(int, -9, -3), -3);
  check_eq(gen_range(size_t, 10, 20), 10UL);
  unsigned char b[4] = { 1, 2, 3, 4 };
  gen_bytes(b, sizeof(b));
  check(b[0] == 0 && b[1] == 0 && b[2] == 0 && b[3] == 0);
}

TEST(gen, range, r) {
  IGNORE(r);
  int a = gen(int), b = gen(int);
  int lo = a < b ? a : b, hi = a < b ? b : a;
  int x = gen_range(int, lo, hi);
  check(lo <= x && x <= hi);

  size_t n = gen_range(size_t, 0, 64);
  check(n <= 64);
  check_eq(gen_range(int, 7, 7), 7);
  uint8_t y = gen_range(uint8_t, 250, 255);
  check(y >= 250);
}

TEST(gen, deterministic, r) {
  IGNORE(r);
  long xs[16];
  kc__test_stream_init(nullptr, 0, 42);

  range_foreach(size_t i, 0UL, 16UL) {
    xs[i] = gen(long);
  }

  kc__test_stream_init(nullptr, 0, 42);

  range_foreach(size_t i, 0UL, 16UL) {
    check_eq(gen(long), xs[i]);
  }
}

// Bytes given before the seeded ones are drawn first.
TEST(gen, buffer, r) {
  IGNORE(r);
  const unsigned char buf[] = { 1, 2, 3 };
  kc__test_stream_init(buf, sizeof(buf), 0);
  unsigned char b[5];
  gen_bytes(b, sizeof(b));
  check(b[0] == 1 && b[1] == 2 && b[2] == 3 && b[3] == 0 && b[4] == 0);
}

TEST(gen, edges, r) {
  IGNORE(r);
  kc__test_stream_init(nullptr, 0, 1);
  bool min = false, max = false, zero = false, one = false, neg = false;

  for (int k = 0; k < 1000; ++k) {
    int x = gen(int);
    min |= x == INT_MIN, max |= x == INT_MAX;
    zero |= x == 0, one |= x == 1, neg |= x == -1;
  }

  check(min && max && zero && one && neg);

  bool lo = false, hi = false;

  for (int k = 0; k < 1000; ++k) {
    size_t x = gen_range(size_t, 10, 1000000);
    lo |= x == 10, hi |= x == 1000000;
  }

  check(lo && hi);
}

TEST(gen, bad_range, r) {
  IGNORE(r);
#ifndef NDEBUG
  check_dies(IGNORE(gen_range(int, 5, 4)));
  check_dies(IGNORE(gen_range(uint8_t, 0, 256)));
#endif
}

TEST(gen, size_scale, r) {
  IGNORE(r);
  check_eq(kc__gen_scale(64, 0), 0UL);
  check_eq(kc__gen_scale(64, 1), 1UL);
  check_eq(kc__gen_scale(64, 255), 64UL);
  check_eq(kc__gen_scale(255, 51), 51UL);
  check_eq(kc__gen_scale(SIZE_MAX, 255), SIZE_MAX);
  check(kc__gen_scale(SIZE_MAX, 254) < SIZE_MAX);
}

// Sizes stay within the case's scaled maximum.
TEST(gen, size, r) {
  IGNORE(r);
  check(gen_size(1000) <= kc__gen_scale(1000, kc__test_ctx.size));
  check(gen_size(0) == 0);
}

// Sizes grow from 0 in case 0 to 255 halfway.
TEST(gen, size_schedule, r) {
  IGNORE(r);
  check_eq(kc__test_size(0, 100), 0);
  check_eq(kc__test_size(1, 100), 6);
  check_eq(kc__test_size(49, 100), 250);
  check_eq(kc__test_size(50, 100), 255);
  check_eq(kc__test_size(99, 100), 255);
  check_eq(kc__test_size(0, 1), 0);
  check_eq(kc__test_size(1, 2), 255);

  range_foreach(size_t k, 1UL, 100UL) {
    check(kc__test_size(k - 1, 100) <= kc__test_size(k, 100));
  }
}
