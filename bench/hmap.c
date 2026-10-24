////////////////////////////////////////////////////////////////////////////////
//
// hmap.c - Hash tables of uint64_t to uint64_t.
//
// Compared, behind the same inline functions:
//   - hmap:      hmap.h with its default hash (the baseline).
//   - verstable: Verstable, when its header is on the include path (make
//                bench adds ~/src/Verstable).
//
// Each runs with N keys, random 64-bit values, for: insert into an empty
// table; get present keys; get absent keys; erase every key; iterate; and
// churn, inserting a new key and erasing the oldest N times at a steady N;
// and churn near the maximum load (830, 53700 and 3440000 keys, just under
// 7/8 of 64, 4096 and 262144 groups of 15), where groups overflow and the
// rehash policy runs, reporting bytes per entry after.
// Insert reports the table's bytes per entry (B/entry) for N keys.
//
////////////////////////////////////////////////////////////////////////////////

#include <stdint.h>
#include <stdlib.h>

#include "kc/bench.h"
#include "kc/hash.h"
#include "kc/hmap.h"

////////////////////////////////////////////////////////////////////////////////
// Adaptors: init, put, get (0 if absent), del, sum of values, bytes, free.

HMAP_DECL(u64_map, uint64_t, uint64_t);
typedef struct u64_map hmap_t;

static inline void
hmap_init(hmap_t* t) {
  *t = u64_map_new();
}

static inline void
hmap_put(hmap_t* t, uint64_t k, uint64_t v) {
  bench_keep(u64_map_set(t, k, v).tag);
}

static inline uint64_t
hmap_find(hmap_t* t, uint64_t k) {
  uint64_t* v = u64_map_get(t, k);
  return v ? *v : 0;
}

static inline bool
hmap_del(hmap_t* t, uint64_t k) {
  struct u64_map_del d = u64_map_del(t, k);
  return sum_is(&d, removed);
}

static inline uint64_t
hmap_sum(hmap_t* t) {
  uint64_t s = 0;

  hmap_foreach(auto e, t) {
    s += e->val;
  }

  return s;
}

static inline size_t
hmap_bytes(hmap_t* t) {
  return u64_map_stats(t).bytes;
}

static inline void
hmap_free(hmap_t* t) {
  u64_map_destroy(t);
}

#if __has_include(<verstable.h>)
#define KC_BENCH_VERSTABLE
#define NAME    verstable
#define KEY_TY  uint64_t
#define VAL_TY  uint64_t
#define HASH_FN vt_hash_integer
#define CMPR_FN vt_cmpr_integer
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wcast-align"
#include <verstable.h>
#pragma GCC diagnostic pop

static inline void
verstable_put(verstable* t, uint64_t k, uint64_t v) {
  bench_keep(verstable_insert(t, k, v).data);
}

static inline uint64_t
verstable_find(verstable* t, uint64_t k) {
  verstable_itr i = verstable_get(t, k);
  return verstable_is_end(i) ? 0 : i.data->val;
}

static inline bool
verstable_del(verstable* t, uint64_t k) {
  return verstable_erase(t, k);
}

static inline uint64_t
verstable_sum(verstable* t) {
  uint64_t s = 0;

  for (verstable_itr i = verstable_first(t); !verstable_is_end(i);
       i = verstable_next(i)) {
    s += i.data->val;
  }

  return s;
}

static inline size_t
verstable_bytes(verstable* t) {
  return verstable_total_alloc_size(t);
}

static inline void
verstable_free(verstable* t) {
  verstable_cleanup(t);
}

typedef verstable verstable_t;
#endif

////////////////////////////////////////////////////////////////////////////////
// Workloads

// Keys K_i = hash_u64(SEED + i): present keys from one seed, absent from
// another.
static uint64_t*
keys(size_t n, uint64_t seed) {
  uint64_t* k = kc__sys_check(sys_malloc_array(uint64_t, n));

  for (size_t i = 0; i < n; ++i) {
    k[i] = hash_u64(seed + i);
  }

  return k;
}

// Check a workload's result, outside its timed block.
#define CHECK(C) \
  if (!(C)) kc_panicf("Wrong result: %s", #C)

// The table M, T, of N keys from K, with values 1 to N.
#define BUILD(M, T, K, N) \
  M##_t T;                \
  M##_init(&T);           \
                          \
  for (size_t i = 0; i < (N); ++i) M##_put(&T, (K)[i], i + 1)

#define HMAP_BENCHES(M, DEF)                                        \
  DEF(hmap_insert, M, b, 1000, 65536, 4194304) {                    \
    size_t n = bench_param(b);                                      \
    uint64_t* k = keys(n, 1);                                       \
    M##_t t;                                                        \
                                                                    \
    bench_time(b) {                                                 \
      M##_init(&t);                                                 \
                                                                    \
      for (size_t i = 0; i < n; ++i) {                              \
        M##_put(&t, k[i], i + 1);                                   \
      }                                                             \
    }                                                               \
                                                                    \
    bench_ops(b, n);                                                \
    bench_value(b, "B/entry", (double) M##_bytes(&t) / (double) n); \
    M##_free(&t);                                                   \
    sys_free(k);                                                    \
  }                                                                 \
                                                                    \
  DEF(hmap_hit, M, b, 1000, 65536, 4194304) {                       \
    size_t n = bench_param(b);                                      \
    uint64_t* k = keys(n, 1);                                       \
    BUILD(M, t, k, n);                                              \
    uint64_t s = 0;                                                 \
                                                                    \
    bench_time(b) {                                                 \
      s = 0;                                                        \
                                                                    \
      for (size_t i = 0; i < n; ++i) {                              \
        s += M##_find(&t, k[i]);                                    \
      }                                                             \
                                                                    \
      bench_keep(s);                                                \
    }                                                               \
                                                                    \
    CHECK(s == n * (n + 1) / 2);                                    \
    bench_ops(b, n);                                                \
    M##_free(&t);                                                   \
    sys_free(k);                                                    \
  }                                                                 \
                                                                    \
  DEF(hmap_miss, M, b, 1000, 65536, 4194304) {                      \
    size_t n = bench_param(b);                                      \
    uint64_t* k = keys(n, 1);                                       \
    uint64_t* a = keys(n, 1ULL << 40);                              \
    BUILD(M, t, k, n);                                              \
    uint64_t s = 0;                                                 \
                                                                    \
    bench_time(b) {                                                 \
      s = 0;                                                        \
                                                                    \
      for (size_t i = 0; i < n; ++i) {                              \
        s += M##_find(&t, a[i]);                                    \
      }                                                             \
                                                                    \
      bench_keep(s);                                                \
    }                                                               \
                                                                    \
    CHECK(s == 0);                                                  \
    bench_ops(b, n);                                                \
    M##_free(&t);                                                   \
    sys_free(a);                                                    \
    sys_free(k);                                                    \
  }                                                                 \
                                                                    \
  DEF(hmap_erase, M, b, 1000, 65536, 4194304) {                     \
    size_t n = bench_param(b);                                      \
    uint64_t* k = keys(n, 1);                                       \
    BUILD(M, t, k, n);                                              \
    size_t d = 0;                                                   \
                                                                    \
    bench_time(b) {                                                 \
      for (size_t i = 0; i < n; ++i) {                              \
        d += M##_del(&t, k[i]);                                     \
      }                                                             \
    }                                                               \
                                                                    \
    CHECK(d == n);                                                  \
    bench_ops(b, n);                                                \
    M##_free(&t);                                                   \
    sys_free(k);                                                    \
  }                                                                 \
                                                                    \
  DEF(hmap_iter, M, b, 1000, 65536, 4194304) {                      \
    size_t n = bench_param(b);                                      \
    uint64_t* k = keys(n, 1);                                       \
    BUILD(M, t, k, n);                                              \
    uint64_t s = 0;                                                 \
                                                                    \
    bench_time(b) {                                                 \
      s = M##_sum(&t);                                              \
    }                                                               \
                                                                    \
    CHECK(s == n * (n + 1) / 2);                                    \
    bench_ops(b, n);                                                \
    M##_free(&t);                                                   \
    sys_free(k);                                                    \
  }                                                                 \
                                                                    \
  DEF(hmap_churn, M, b, 1000, 65536, 4194304) {                     \
    size_t n = bench_param(b);                                      \
    uint64_t* k = keys(2 * n, 1);                                   \
    BUILD(M, t, k, n);                                              \
    size_t d = 0;                                                   \
                                                                    \
    bench_time(b) {                                                 \
      for (size_t i = 0; i < n; ++i) {                              \
        M##_put(&t, k[n + i], i + 1);                               \
        d += M##_del(&t, k[i]);                                     \
      }                                                             \
    }                                                               \
                                                                    \
    CHECK(d == n);                                                  \
    bench_ops(b, n);                                                \
    M##_free(&t);                                                   \
    sys_free(k);                                                    \
  }                                                                 \
                                                                    \
  DEF(hmap_churn_full, M, b, 830, 53700, 3440000) {                 \
    size_t n = bench_param(b);                                      \
    uint64_t* k = keys(2 * n, 1);                                   \
    BUILD(M, t, k, n);                                              \
    size_t d = 0;                                                   \
                                                                    \
    bench_time(b) {                                                 \
      for (size_t i = 0; i < n; ++i) {                              \
        M##_put(&t, k[n + i], i + 1);                               \
        d += M##_del(&t, k[i]);                                     \
      }                                                             \
    }                                                               \
                                                                    \
    CHECK(d == n);                                                  \
    bench_ops(b, n);                                                \
    bench_value(b, "B/entry", (double) M##_bytes(&t) / (double) n); \
    M##_free(&t);                                                   \
    sys_free(k);                                                    \
  }

HMAP_BENCHES(hmap, BENCH_BASELINE)
#ifdef KC_BENCH_VERSTABLE
HMAP_BENCHES(verstable, BENCH)
#endif
