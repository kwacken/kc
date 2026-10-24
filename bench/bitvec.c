////////////////////////////////////////////////////////////////////////////////
//
// bitvec.c - Bitvecs against vecs of bool (the baseline): push N bits, get
// each, count the set bits, and visit the set bits, about one in 64.
//
////////////////////////////////////////////////////////////////////////////////

#include <stdint.h>

#include "kc/bench.h"
#include "kc/bitvec.h"
#include "kc/hash.h"
#include "kc/vec.h"

VEC_DECL(bool_vec, bool);

#define SIZES 1000, 1 << 20, 1 << 26

// Bit I of the pattern: set for about one in 64.
static inline bool
bit(size_t i) {
  return (hash_u64(i) & 63) == 0;
}

static struct bool_vec
bools(size_t n) {
  struct bool_vec v = vec_new_w_cap(struct bool_vec, n);

  for (size_t i = 0; i < n; ++i) {
    vec_push(&v, bit(i));
  }

  return v;
}

static struct kc_bitvec
bits(size_t n) {
  struct kc_bitvec b = bitvec_new();
  bitvec_reserve(&b, n);

  for (size_t i = 0; i < n; ++i) {
    bitvec_push(&b, bit(i));
  }

  return b;
}

////////////////////////////////////////////////////////////////////////////////

BENCH_BASELINE(bits_push, bools, b, SIZES) {
  size_t n = bench_param(b);

  bench_time(b) {
    struct bool_vec v = vec_new(struct bool_vec);

    for (size_t i = 0; i < n; ++i) {
      vec_push(&v, i & 1);
    }

    bench_keep(vec_raw(&v));
    vec_destroy(&v);
  }

  bench_ops(b, n);
}

BENCH(bits_push, bitvec, b, SIZES) {
  size_t n = bench_param(b);

  bench_time(b) {
    struct kc_bitvec v = bitvec_new();

    for (size_t i = 0; i < n; ++i) {
      bitvec_push(&v, i & 1);
    }

    bench_keep(vec_raw(&v.words));
    bitvec_destroy(&v);
  }

  bench_ops(b, n);
}

BENCH_BASELINE(bits_get, bools, b, SIZES) {
  struct bool_vec v = bools(bench_param(b));

  bench_time(b) {
    size_t s = 0;

    for (size_t i = 0; i < vec_len(&v); ++i) {
      s += vec_get(&v, i);
    }

    bench_keep(s);
  }

  bench_ops(b, vec_len(&v));
  vec_destroy(&v);
}

BENCH(bits_get, bitvec, b, SIZES) {
  struct kc_bitvec v = bits(bench_param(b));

  bench_time(b) {
    size_t s = 0;

    for (size_t i = 0; i < bitvec_len(&v); ++i) {
      s += bitvec_get(&v, i);
    }

    bench_keep(s);
  }

  bench_ops(b, bitvec_len(&v));
  bitvec_destroy(&v);
}

BENCH_BASELINE(bits_count, bools, b, SIZES) {
  struct bool_vec v = bools(bench_param(b));

  bench_time(b) {
    size_t s = 0;

    vec_foreach(bool* x, &v) {
      s += *x;
    }

    bench_keep(s);
  }

  bench_ops(b, vec_len(&v));
  vec_destroy(&v);
}

BENCH(bits_count, bitvec, b, SIZES) {
  struct kc_bitvec v = bits(bench_param(b));

  bench_time(b) {
    bench_keep(bitvec_count(&v));
  }

  bench_ops(b, bitvec_len(&v));
  bitvec_destroy(&v);
}

BENCH_BASELINE(bits_scan, bools, b, SIZES) {
  struct bool_vec v = bools(bench_param(b));

  bench_time(b) {
    size_t s = 0;

    vec_idx_foreach(bool* x, size_t i, &v) {
      if (*x) {
        s += i;
      }
    }

    bench_keep(s);
  }

  bench_ops(b, vec_len(&v));
  vec_destroy(&v);
}

BENCH(bits_scan, bitvec, b, SIZES) {
  struct kc_bitvec v = bits(bench_param(b));

  bench_time(b) {
    size_t s = 0;

    bitvec_foreach(size_t i, &v) {
      s += i;
    }

    bench_keep(s);
  }

  bench_ops(b, bitvec_len(&v));
  bitvec_destroy(&v);
}
