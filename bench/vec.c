////////////////////////////////////////////////////////////////////////////////
//
// vec.c - Vec operations against the same code written by hand.
//
////////////////////////////////////////////////////////////////////////////////

#include <stdlib.h>

#include "kc/bench.h"
#include "kc/vec.h"

VEC_DECL(int_vec, int);
VEC_DECL(char_vec, char);

// Push N values onto a hand-grown array, doubling from 8.
#define HAND_PUSH(T, N)                                  \
  do {                                                   \
    T* a = nullptr;                                      \
    size_t len = 0, cap = 0;                             \
                                                         \
    for (size_t i = 0; i < (N); ++i) {                   \
      if (len == cap) {                                  \
        cap = cap ? cap * 2 : 8;                         \
        a = kc__sys_check(realloc(a, cap * sizeof(*a))); \
      }                                                  \
                                                         \
      a[len++] = (T) i;                                  \
    }                                                    \
                                                         \
    bench_keep(a);                                       \
    free(a);                                             \
  } while (0)

////////////////////////////////////////////////////////////////////////////////
// Push

BENCH_BASELINE(push_int, hand, b, 1000, 100000, 10000000) {
  bench_time(b) {
    HAND_PUSH(int, bench_param(b));
  }

  bench_ops(b, bench_param(b));
}

BENCH(push_int, vec, b, 1000, 100000, 10000000) {
  size_t n = bench_param(b);

  bench_time(b) {
    struct int_vec v = vec_new_w_cap(struct int_vec, 0);

    for (size_t i = 0; i < n; ++i) {
      vec_push(&v, (int) i);
    }

    bench_keep(vec_raw(&v));
    vec_destroy(&v);
  }

  bench_ops(b, n);
}

BENCH(push_int, vec_reserved, b, 1000, 100000, 10000000) {
  size_t n = bench_param(b);

  bench_time(b) {
    struct int_vec v = vec_new_w_cap(struct int_vec, n);

    for (size_t i = 0; i < n; ++i) {
      vec_push(&v, (int) i);
    }

    bench_keep(vec_raw(&v));
    vec_destroy(&v);
  }

  bench_ops(b, n);
}

// A char store may alias the vec's fields.
BENCH_BASELINE(push_char, hand, b, 1000, 100000, 10000000) {
  bench_time(b) {
    HAND_PUSH(char, bench_param(b));
  }

  bench_ops(b, bench_param(b));
}

BENCH(push_char, vec, b, 1000, 100000, 10000000) {
  size_t n = bench_param(b);

  bench_time(b) {
    struct char_vec v = vec_new_w_cap(struct char_vec, 0);

    for (size_t i = 0; i < n; ++i) {
      vec_push(&v, (char) i);
    }

    bench_keep(vec_raw(&v));
    vec_destroy(&v);
  }

  bench_ops(b, n);
}

////////////////////////////////////////////////////////////////////////////////
// Iterate

static struct int_vec
iota(size_t n) {
  struct int_vec v = vec_new_w_cap(struct int_vec, n);

  for (size_t i = 0; i < n; ++i) {
    vec_push(&v, (int) i);
  }

  return v;
}

BENCH_BASELINE(sum, hand, b, 1000, 100000, 10000000) {
  struct int_vec v = iota(bench_param(b));
  const int* a = vec_raw(&v);
  size_t n = vec_len(&v);

  bench_time(b) {
    int s = 0;

    for (size_t i = 0; i < n; ++i) {
      s += a[i];
    }

    bench_keep(s);
  }

  bench_ops(b, n);
  vec_destroy(&v);
}

BENCH(sum, foreach, b, 1000, 100000, 10000000) {
  struct int_vec v = iota(bench_param(b));

  bench_time(b) {
    int s = 0;

    vec_foreach(int* x, &v) {
      s += *x;
    }

    bench_keep(s);
  }

  bench_ops(b, vec_len(&v));
  vec_destroy(&v);
}

BENCH(sum, get, b, 1000, 100000, 10000000) {
  struct int_vec v = iota(bench_param(b));

  bench_time(b) {
    int s = 0;

    for (size_t i = 0; i < vec_len(&v); ++i) {
      s += vec_get(&v, i);
    }

    bench_keep(s);
  }

  bench_ops(b, vec_len(&v));
  vec_destroy(&v);
}

////////////////////////////////////////////////////////////////////////////////
// Pop

BENCH_BASELINE(pop, hand, b, 1000, 100000, 10000000) {
  struct int_vec v = iota(bench_param(b));
  int* a = vec_raw(&v);
  size_t n = vec_len(&v);

  bench_time(b) {
    int s = 0;

    for (size_t len = n; len > 0;) {
      s += a[--len];
    }

    bench_keep(s);
  }

  bench_ops(b, n);
  vec_destroy(&v);
}

BENCH(pop, vec, b, 1000, 100000, 10000000) {
  struct int_vec v = iota(bench_param(b));
  size_t n = vec_len(&v);

  bench_time(b) {
    int s = 0;

    while (vec_len(&v) > 0) {
      s += vec_pop(&v);
    }

    bench_keep(s);
  }

  bench_ops(b, n);
  vec_destroy(&v);
}
