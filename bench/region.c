////////////////////////////////////////////////////////////////////////////////
//
// region.c - Region allocation against malloc and free.
//
////////////////////////////////////////////////////////////////////////////////

#include <stdlib.h>

#include "kc/bench.h"
#include "kc/region.h"

// N allocations of SIZE bytes, then freeing them all.
static void
libc(struct kc_bench* b, size_t size) {
  size_t n = bench_param(b);
  void** ps = kc__sys_check(sys_malloc_array(void*, n));

  bench_time(b) {
    range_foreach(size_t i, 0UL, n) {
      ps[i] = malloc(size);
      bench_keep(ps[i]);
    }

    range_foreach(size_t i, 0UL, n) {
      free(ps[i]);
    }
  }

  bench_ops(b, n);
  sys_free(ps);
}

static void
region(struct kc_bench* b, size_t size) {
  size_t n = bench_param(b);

  bench_time(b) {
    region_t r = r_create();

    for (size_t i = 0; i < n; ++i) {
      bench_keep(r_malloc_bytes(r, size));
    }

    r_destroy(r);
  }

  bench_ops(b, n);
}

////////////////////////////////////////////////////////////////////////////////
// Small allocations, many to a block.

BENCH_BASELINE(alloc_small, libc, b, 100, 10000, 1000000) {
  libc(b, 32);
}

BENCH(alloc_small, region, b, 100, 10000, 1000000) {
  region(b, 32);
}

////////////////////////////////////////////////////////////////////////////////
// Large allocations, each leaving too little of its block for the next.

BENCH_BASELINE(alloc_large, libc, b, 100, 1000, 10000) {
  libc(b, 1500);
}

BENCH(alloc_large, region, b, 100, 1000, 10000) {
  region(b, 1500);
}
