#include <stdint.h>

#include "kc/gen.h"
#include "kc/test.h"

struct coord {
  int x, y;
};

// Regression: array_elem_sizeof used parray_elem_typeof.
static_assert(array_elem_sizeof(array(double, 5)) == sizeof(double));

// Types are used through typeof, so declarator types work, and const applies
// to the pointee even when it is a pointer.
static_assert(_Generic((pointer(void (*)(void))){},
                void (**)(void): true,
                default: false));
static_assert(_Generic((const_pointer(int)){},
                const int*: true,
                default: false));
static_assert(_Generic((const_pointer(int*)){},
                int* const*: true,
                default: false));
static_assert(sizeof(array(void (*)(void), 3)) == 3 * sizeof(void (*)(void)));
static_assert(is_pointer(struct coord*) && is_pointer(void (*)(void))
              && is_pointer(const char*));
static_assert(!is_pointer(int) && !is_pointer(struct coord)
              && !is_pointer(uintptr_t));

// Regression: containerof cast to TYPE rather than a pointer to TYPE.
TEST(type, containerof, r) {
  IGNORE(r);
  struct coord c = { 1, 2 };
  check_eq(containerof(&c.y, struct coord, y), &c);
}

// Regression: calloc was called with one argument.
TEST(util, calloc, r) {
  IGNORE(r);
  int* x = sys_calloc(int);
  int* xs = sys_calloc_array(int, 16);
  require(x != nullptr && xs != nullptr);
  check_eq(*x, 0);
  int* e;

  array_foreach(e, 16, xs) {
    check_eq(*e, 0);
  }

  sys_free(x);
  sys_free(xs);
}

// Regression: B was converted to the type of A.
TEST(util, max_min_types, r) {
  IGNORE(r);
  check_eq(max(1, 2.5), 2.5);
  check_eq(min(2.5, 1), 1.0);
}

// Regression: sizeof(TYPE) * COUNT wrapped around to a small allocation.
TEST(util, alloc_overflow, r) {
  IGNORE(r);
  volatile size_t n = SIZE_MAX / sizeof(int) + 2;
  int* xs = sys_malloc_array(int, n);
  check_eq(xs, nullptr);
  sys_free(xs);
  xs = sys_realloc_array(int, nullptr, n);
  check_eq(xs, nullptr);
  sys_free(xs);
}

TEST(util, load_le, r) {
  IGNORE(r);
  const unsigned char b[9] = { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
  check_eq(load_le64(b + 1), 0x0807060504030201ULL);
  check_eq(load_le32(b + 1), 0x04030201U);
}

TEST(util, mul_wide, r) {
  IGNORE(r);
  uint64_t hi, lo = mul_wide(UINT64_MAX, UINT64_MAX, &hi);
  check(hi == UINT64_MAX - 1 && lo == 1);
  uint64_t a = gen(uint64_t), b = gen(uint64_t);
  lo = mul_wide(a, b, &hi);
  check_eq(lo, a * b);
#ifdef __SIZEOF_INT128__
  check_eq(hi, (uint64_t) ((unsigned __int128) a * b >> 64));
#endif
}

// Zero bytes are marked exactly, including next to 0x01 and 0x80, where the
// common (x - 0x01..) & ~x trick marks bytes falsely.
TEST(util, zero_bytes, r) {
  IGNORE(r);
  static const unsigned char vals[] = { 0, 1, 0x7f, 0x80, 0xff };
  unsigned char b[8];

  range_foreach(size_t i, 0UL, 8UL) {
    b[i] = gen_bool() ? vals[gen_range(size_t, 0, kc_array_len(vals) - 1)]
                      : gen(unsigned char);
  }

  uint64_t x = load_le64(b), z = zero_bytes(x);
  uint8_t m = 0;

  range_foreach(size_t i, 0UL, 8UL) {
    check_eq((z >> (8 * i)) & 0xff, b[i] == 0 ? 0x80UL : 0UL);
    m |= (uint8_t) ((b[i] == 0) << i);
  }

  check_eq(byte_mask(z), m);
}

// The words holding N bits, and the bits past N in the last of them.
TEST(util, words64, r) {
  IGNORE(r);
  check(words64(0) == 0 && words64(1) == 1 && words64(64) == 1);
  check(words64(65) == 2 && words64(SIZE_MAX) == SIZE_MAX / 64 + 1);
  check(tail64(0) == 0 && tail64(64) == 0 && tail64(1) == ~(uint64_t) 1);
  check_eq(tail64(127), (uint64_t) 1 << 63);

  // The tail is exactly the bits of the last word at or past N.
  size_t n = gen_range(size_t, 1, 1UL << 20), w = words64(n);
  check(w * 64 >= n && w * 64 - n < 64);

  range_foreach(unsigned i, 0U, 64U) {
    check_eq(tail64(n) >> i & 1, (uint64_t) ((w - 1) * 64 + i >= n));
  }
}

// The least power of two at or above any size_t that has one.
TEST(util, next_pow2, r) {
  IGNORE(r);
  check(next_pow2(0) == 1 && next_pow2(1) == 1 && next_pow2(2) == 2);
  check(next_pow2(1500) == 2048 && next_pow2(2048) == 2048);
  check_eq(next_pow2(SIZE_MAX / 2 + 1), SIZE_MAX / 2 + 1);

  size_t x = gen_range(size_t, 1, SIZE_MAX / 2 + 1), p = next_pow2(x);
  check(is_pow2(p) && p >= x && (p == 1 || p / 2 < x));

#ifndef NDEBUG
  check_dies(IGNORE(next_pow2(SIZE_MAX / 2 + 2)));
#endif
}
