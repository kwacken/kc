#include "kc/test.h"
#include "kc/vec.h"

// range_foreach_rev visits exactly range_foreach's values, in reverse.
TEST(iter, range_rev, r) {
  IGNORE(r);
  int out[8];
  size_t n = 0;
  int i;

  range_foreach_rev(i, 2, 5) {
    out[n++] = i;
  }

  require_eq(n, 3UL);
  check_eq(out[0], 4);
  check_eq(out[2], 2);

  // Unsigned down to zero must not wrap.
  unsigned u;
  n = 0;

  range_foreach_rev(u, 0u, 3u) {
    IGNORE(u);
    ++n;
  }

  check_eq(n, 3UL);
}

TEST(iter, array_rev, r) {
  IGNORE(r);
  int xs[] = { 1, 2, 3 };
  int out[3];
  size_t n = 0;
  int* x;

  array_foreach_rev(x, array_len(xs), xs) {
    out[n++] = *x;
  }

  require_eq(n, 3UL);
  check_eq(out[0], 3);
  check_eq(out[2], 1);

  n = 0;

  array_foreach_rev(x, 0, xs) {
    ++n;
  }

  check_eq(n, 0UL);
}

// Regression: the index started at LEN while the pointer started at LEN - 1.
TEST(iter, array_idx_rev, r) {
  IGNORE(r);
  int xs[] = { 10, 20, 30 };
  int* x;
  size_t i, n = 0;

  array_idx_foreach_rev(x, i, array_len(xs), xs) {
    require(i < array_len(xs));
    check_eq(*x, xs[i]);
    ++n;
  }

  check_eq(n, 3UL);
}

// Regression: ptr_iter_rev_pop returned the one-past-end pointer first.
TEST(iter, ptr_iter_rev, r) {
  IGNORE(r);
  int xs[] = { 1, 2, 3 };
  ptr_iter_t(int) it;
  ptr_iter_init(&it, xs, xs + 3);
  check_eq(ptr_iter_rev_pop(&it), &xs[2]);
  check_eq(ptr_iter_pop(&it), &xs[0]);
  check_eq(ptr_iter_len(&it), 1UL);

  ptr_iter_init(&it, xs, xs + 3);
  int out[3];
  size_t n = 0;
  int* x;

  ptr_iter_foreach_rev(x, &it) {
    out[n++] = *x;
  }

  require_eq(n, 3UL);
  check_eq(out[0], 3);
  check_eq(out[2], 1);
}

////////////////////////////////////////////////////////////////////////////////
// Loop variables may be declared by the loop.

TEST(iter, declare, r) {
  IGNORE(r);
  int xs[] = { 1, 2, 3 };
  int sum = 0;

  array_foreach(int* x, 3, xs) {
    sum += *x;
  }

  array_foreach(auto x, 3, xs) {
    sum += *x;
  }

  check_eq(sum, 12);

  size_t n = 0;

  range_foreach(size_t i, 0UL, 3UL) {
    n += i;
  }

  range_foreach_rev(auto i, 0UL, 3UL) {
    n += i;
  }

  check_eq(n, 6UL);

  array_idx_foreach(auto x, size_t i, 3, xs) {
    check_eq(*x, xs[i]);
  }

  array_idx_foreach_rev(auto x, size_t i, 3, xs) {
    check_eq(*x, xs[i]);
  }

  ptr_iter_t(int) it;
  ptr_iter_init(&it, xs, xs + 3);

  ptr_iter_foreach(int* x, &it) {
    sum -= *x;
  }

  ptr_iter_init(&it, xs, xs + 3);

  ptr_iter_foreach_rev(auto x, &it) {
    sum -= *x;
  }

  check_eq(sum, 0);
}

// break leaves the whole loop and continue moves to the next element, for
// every form; each loop sees 1, 2, skips 3 and stops at 4 (or the reverse).
TEST(iter, break_continue, r) {
  IGNORE(r);
  int xs[] = { 1, 2, 3, 4, 5 };
  int seen;

#define KC__T_BODY(X) \
  if ((X) == 3) {     \
    continue;         \
  }                   \
                      \
  if ((X) == 4) {     \
    break;            \
  }                   \
                      \
  seen += (X);

  seen = 0;

  array_foreach(auto x, 5, xs) {
    KC__T_BODY(*x)
  }

  check_eq(seen, 3);

  seen = 0;

  range_foreach(int i, 1, 6) {
    KC__T_BODY(i)
  }

  check_eq(seen, 3);

  seen = 0;

  array_idx_foreach(auto x, size_t i, 5, xs) {
    IGNORE(i);
    KC__T_BODY(*x)
  }

  check_eq(seen, 3);

  ptr_iter_t(int) it;
  ptr_iter_init(&it, xs, xs + 5);
  seen = 0;

  ptr_iter_foreach(auto x, &it) {
    KC__T_BODY(*x)
  }

  check_eq(seen, 3);

  // Reverse: 5 is seen, 4 breaks.
  seen = 0;

  array_foreach_rev(auto x, 5, xs) {
    KC__T_BODY(*x)
  }

  check_eq(seen, 5);

  seen = 0;

  range_foreach_rev(int i, 1, 6) {
    KC__T_BODY(i)
  }

  check_eq(seen, 5);

  seen = 0;

  array_idx_foreach_rev(auto x, size_t i, 5, xs) {
    IGNORE(i);
    KC__T_BODY(*x)
  }

  check_eq(seen, 5);

  ptr_iter_init(&it, xs, xs + 5);
  seen = 0;

  ptr_iter_foreach_rev(auto x, &it) {
    KC__T_BODY(*x)
  }

  check_eq(seen, 5);
#undef KC__T_BODY
}

TEST(iter, nested, r) {
  IGNORE(r);
  int xs[] = { 1, 2, 3 };
  int pairs = 0;

  array_foreach(auto x, 3, xs) {
    array_foreach(auto y, 3, xs) {
      if (*y > *x) {
        break;
      }

      ++pairs;
    }
  }

  check_eq(pairs, 6);
}

TEST(iter, empty, r) {
  IGNORE(r);
  int xs[1];
  size_t n = 0;

  array_foreach(auto x, 0, xs) {
    IGNORE(x);
    ++n;
  }

  array_foreach_rev(auto x, 0, xs) {
    IGNORE(x);
    ++n;
  }

  range_foreach(size_t i, 3UL, 3UL) {
    IGNORE(i);
    ++n;
  }

  range_foreach_rev(size_t i, 3UL, 3UL) {
    IGNORE(i);
    ++n;
  }

  check_eq(n, 0UL);
}

TEST(iter, ptr_iter_reversed, r) {
  IGNORE(r);
#ifndef NDEBUG
  int xs[3];
  ptr_iter_t(int) it;
  check_dies(ptr_iter_init(&it, xs + 3, xs));
#endif
}

TEST(iter, ptr_iter_valid, r) {
  IGNORE(r);
  int xs[3];
  ptr_iter_t(int) it;
  ptr_iter_init(&it, xs, xs + 3);
  check(ptr_iter_valid(&it));
  it.start = xs + 3;
  it.end = xs;
  check(!ptr_iter_valid(&it));
}

VEC_DECL(int_vec, int);

static int
sum_const(const struct int_vec* v) {
  int s = 0;

  vec_foreach(const int* x, v) {
    s += *x;
  }

  vec_foreach_rev(const int* x, v) {
    s += *x;
  }

  return s;
}

// Regression: through a const pointer, GCC typed the loop pointer as the
// member's const pointer (folding &p[0] to p), so it could not advance.
TEST(iter, const_container, r) {
  IGNORE(r);
  struct int_vec v = vec_new(struct int_vec);

  range_foreach(int i, 1, 5) {
    vec_push(&v, i);
  }

  check_eq(sum_const(&v), 20);
  vec_destroy(&v);
}
