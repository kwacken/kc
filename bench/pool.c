////////////////////////////////////////////////////////////////////////////////
//
// pool.c - Pools of 32-byte objects against malloc and free (the baseline),
// a minimal free-list pool, regions, and glibc's obstacks where found.
//
// Run under another allocator (LD_PRELOAD=/usr/lib/libmimalloc.so make bench)
// to compare it as libc.
//
// With N objects live:
//   - cycle: allocate N, then free them in order (a region or an obstack
//     frees them at once).
//   - churn: free a random live object and allocate another, N times.
//   - walk: after 2N churns, read every live object through the program's
//     pointers, reporting cycles and misses per object for their locality,
//     and bytes per object (B/obj) where known.
//   - phase: free a random half of the objects, then allocate as many again,
//     in rounds; with bytes per object held from malloc (glibc).
//   - scatter: after phases, read every live object through the program's
//     pointers (and through pool_foreach, in address order).
//   - drain: allocate N, then free 90% of them, at random or the oldest first;
//     with the share of bytes still held from malloc (glibc).
//
////////////////////////////////////////////////////////////////////////////////

#include <stdint.h>
#include <stdlib.h>

#ifdef __GLIBC__
#include <malloc.h>
#endif

#include "kc/bench.h"
#include "kc/hash.h"
#include "kc/pool.h"
#include "kc/region.h"

#define SIZES 1000, 65536, 1 << 20

struct obj {
  uint64_t a, b, c, d;
};

////////////////////////////////////////////////////////////////////////////////
// Allocators: init, alloc, free, fini, and bytes held (0 if unknown).

typedef int libc_t;

static inline void
libc_init(libc_t* s) {
  IGNORE(s);
}

static inline struct obj*
libc_alloc(libc_t* s) {
  IGNORE(s);
  return kc__sys_check(malloc(sizeof(struct obj)));
}

static inline void
libc_free(libc_t* s, struct obj* x) {
  IGNORE(s);
  free(x);
}

static inline void
libc_fini(libc_t* s) {
  IGNORE(s);
}

static inline size_t
libc_bytes(libc_t* s) {
  IGNORE(s);
  return 0;
}

POOL_DECL(obj_pool, struct obj);
typedef struct obj_pool pool_t;

static inline void
pool_init(pool_t* s) {
  *s = obj_pool_new();
}

static inline struct obj*
pool_alloc(pool_t* s) {
  return obj_pool_alloc(*s);
}

static inline void
pool_free(pool_t* s, struct obj* x) {
  obj_pool_free(*s, x);
}

static inline void
pool_fini(pool_t* s) {
  obj_pool_destroy(*s);
}

static inline size_t
pool_bytes(pool_t* s) {
  return obj_pool_stats(*s).bytes;
}

// The least pool: a free list through freed slots, carved from 64 KiB blocks
// linked through their first slot, without checks.
enum { FL_BLOCK = 1 << 16 };

typedef struct {
  void *free, *blocks;
  unsigned char *cur, *end;
  size_t n;
} freelist_t;

static inline void
freelist_init(freelist_t* s) {
  *s = (freelist_t){};
}

static inline struct obj*
freelist_alloc(freelist_t* s) {
  if (s->free) {
    void* p = s->free;
    s->free = *(void**) p;
    return p;
  }

  if (s->cur == s->end) {
    void* m = kc__sys_check(malloc(FL_BLOCK));
    unsigned char* b = m;

    *(void**) m = s->blocks;
    s->blocks = m;
    s->cur = b + sizeof(struct obj);
    s->end = b + FL_BLOCK / sizeof(struct obj) * sizeof(struct obj);
    ++s->n;
  }

  void* p = s->cur;
  s->cur += sizeof(struct obj);
  return p;
}

static inline void
freelist_free(freelist_t* s, struct obj* x) {
  *(void**) x = s->free;
  s->free = x;
}

static inline void
freelist_fini(freelist_t* s) {
  while (s->blocks) {
    void* b = s->blocks;
    s->blocks = *(void**) b;
    free(b);
  }
}

static inline size_t
freelist_bytes(freelist_t* s) {
  return s->n * FL_BLOCK;
}

////////////////////////////////////////////////////////////////////////////////
// Workloads

// Random indices below N, the same for every allocator.
static size_t*
picks(size_t n, size_t count) {
  size_t* r = kc__sys_check(sys_malloc_array(size_t, count));

  for (size_t i = 0; i < count; ++i) {
    r[i] = hash_u64(i) % n;
  }

  return r;
}

#define CYCLE(A, DEF)                                                  \
  DEF(pool_cycle, A, b, SIZES) {                                       \
    size_t n = bench_param(b);                                         \
    struct obj** xs = kc__sys_check(sys_malloc_array(struct obj*, n)); \
                                                                       \
    bench_time(b) {                                                    \
      A##_t s;                                                         \
                                                                       \
      A##_init(&s);                                                    \
                                                                       \
      for (size_t i = 0; i < n; ++i) {                                 \
        xs[i] = A##_alloc(&s);                                         \
        xs[i]->a = i;                                                  \
      }                                                                \
                                                                       \
      for (size_t i = 0; i < n; ++i) {                                 \
        A##_free(&s, xs[i]);                                           \
      }                                                                \
                                                                       \
      A##_fini(&s);                                                    \
    }                                                                  \
                                                                       \
    bench_ops(b, n);                                                   \
    sys_free(xs);                                                      \
  }

// N live objects in XS, churned C times by the picks R.
#define CHURN(A, S, XS, N, R, C)     \
  for (size_t k = 0; k < (C); ++k) { \
    size_t j = (R)[k];               \
                                     \
    A##_free((S), (XS)[j]);          \
    (XS)[j] = A##_alloc((S));        \
    (XS)[j]->a = j;                  \
  }

#define FILL(A, S, XS, N)            \
  for (size_t i = 0; i < (N); ++i) { \
    (XS)[i] = A##_alloc((S));        \
    (XS)[i]->a = i;                  \
  }

#define CHURN_WALK(A, DEF)                                             \
  DEF(pool_churn, A, b, SIZES) {                                       \
    size_t n = bench_param(b);                                         \
    struct obj** xs = kc__sys_check(sys_malloc_array(struct obj*, n)); \
    size_t* r = picks(n, n);                                           \
    A##_t s;                                                           \
                                                                       \
    A##_init(&s);                                                      \
    FILL(A, &s, xs, n);                                                \
                                                                       \
    bench_time(b) {                                                    \
      CHURN(A, &s, xs, n, r, n);                                       \
    }                                                                  \
                                                                       \
    bench_ops(b, n);                                                   \
    A##_fini(&s);                                                      \
    sys_free(r);                                                       \
    sys_free(xs);                                                      \
  }                                                                    \
                                                                       \
  DEF(pool_walk, A, b, SIZES) {                                        \
    size_t n = bench_param(b);                                         \
    struct obj** xs = kc__sys_check(sys_malloc_array(struct obj*, n)); \
    size_t* r = picks(n, 2 * n);                                       \
    A##_t s;                                                           \
                                                                       \
    A##_init(&s);                                                      \
    FILL(A, &s, xs, n);                                                \
    CHURN(A, &s, xs, n, r, 2 * n);                                     \
                                                                       \
    uint64_t sum = 0;                                                  \
                                                                       \
    bench_time(b) {                                                    \
      sum = 0;                                                         \
                                                                       \
      for (size_t i = 0; i < n; ++i) {                                 \
        sum += xs[i]->a;                                               \
      }                                                                \
                                                                       \
      bench_keep(sum);                                                 \
    }                                                                  \
                                                                       \
    if (sum != (uint64_t) n * (n - 1) / 2) {                           \
      kc_panicf("Wrong sum");                                          \
    }                                                                  \
                                                                       \
    bench_ops(b, n);                                                   \
    bench_value(b, "B/obj", (double) A##_bytes(&s) / (double) n);      \
    A##_fini(&s);                                                      \
    sys_free(r);                                                       \
    sys_free(xs);                                                      \
  }

// Bytes held from malloc, if known.
static size_t
held(void) {
#ifdef __GLIBC__
  struct mallinfo2 m = mallinfo2();

  return m.uordblks + m.hblkhd;
#else
  return 0;
#endif
}

// A random permutation of the indices below N, from SEED.
static size_t*
shuffled(size_t n, uint64_t seed) {
  size_t* p = kc__sys_check(sys_malloc_array(size_t, n));

  for (size_t i = 0; i < n; ++i) {
    p[i] = i;
  }

  for (size_t i = n - 1; i > 0; --i) {
    size_t j = hash_u64(seed ^ i) % (i + 1), x = p[i];

    p[i] = p[j];
    p[j] = x;
  }

  return p;
}

enum { ROUNDS = 4 };

// Free the half of the N objects in XS first in the permutation P, then
// allocate as many again.
#define PHASE(A, S, XS, N, P)              \
  do {                                     \
    for (size_t i = 0; i < (N) / 2; ++i) { \
      A##_free((S), (XS)[(P)[i]]);         \
    }                                      \
                                           \
    for (size_t i = 0; i < (N) / 2; ++i) { \
      size_t j = (P)[i];                   \
                                           \
      (XS)[j] = A##_alloc((S));            \
      (XS)[j]->a = j;                      \
    }                                      \
  } while (0)

#define PHASES(A, DEF)                                                 \
  DEF(pool_phase, A, b, SIZES) {                                       \
    size_t n = bench_param(b);                                         \
    struct obj** xs = kc__sys_check(sys_malloc_array(struct obj*, n)); \
    size_t* ps[ROUNDS];                                                \
                                                                       \
    for (size_t k = 0; k < ROUNDS; ++k) {                              \
      ps[k] = shuffled(n, k);                                          \
    }                                                                  \
                                                                       \
    size_t h = held(), k = 0;                                          \
    A##_t s;                                                           \
                                                                       \
    A##_init(&s);                                                      \
    FILL(A, &s, xs, n);                                                \
                                                                       \
    bench_time(b) {                                                    \
      size_t* p = ps[k++ % ROUNDS];                                    \
                                                                       \
      PHASE(A, &s, xs, n, p);                                          \
    }                                                                  \
                                                                       \
    bench_ops(b, n);                                                   \
    bench_value(b, "B/obj", (double) (held() - h) / (double) n);       \
    A##_fini(&s);                                                      \
                                                                       \
    for (size_t k = 0; k < ROUNDS; ++k) {                              \
      sys_free(ps[k]);                                                 \
    }                                                                  \
                                                                       \
    sys_free(xs);                                                      \
  }                                                                    \
                                                                       \
  DEF(pool_scatter, A, b, SIZES) {                                     \
    size_t n = bench_param(b);                                         \
    struct obj** xs = kc__sys_check(sys_malloc_array(struct obj*, n)); \
    A##_t s;                                                           \
                                                                       \
    A##_init(&s);                                                      \
    FILL(A, &s, xs, n);                                                \
                                                                       \
    for (size_t k = 0; k < ROUNDS; ++k) {                              \
      size_t* p = shuffled(n, k);                                      \
                                                                       \
      PHASE(A, &s, xs, n, p);                                          \
      sys_free(p);                                                     \
    }                                                                  \
                                                                       \
    uint64_t sum = 0;                                                  \
                                                                       \
    bench_time(b) {                                                    \
      sum = 0;                                                         \
                                                                       \
      for (size_t i = 0; i < n; ++i) {                                 \
        sum += xs[i]->a;                                               \
      }                                                                \
                                                                       \
      bench_keep(sum);                                                 \
    }                                                                  \
                                                                       \
    if (sum != (uint64_t) n * (n - 1) / 2) {                           \
      kc_panicf("Wrong sum");                                          \
    }                                                                  \
                                                                       \
    bench_ops(b, n);                                                   \
    A##_fini(&s);                                                      \
    sys_free(xs);                                                      \
  }

// Allocate N, then free 90% of them in the order P (or oldest first if
// null), reporting the bytes held after as a share of those held before.
#define DRAIN(A, DEF, NAME, RANDOM)                                     \
  DEF(NAME, A, b, SIZES) {                                              \
    size_t n = bench_param(b), m = n - n / 10;                          \
    struct obj** xs = kc__sys_check(sys_malloc_array(struct obj*, n));  \
    size_t* p = shuffled(n, 7);                                         \
    size_t h = held(), full = 0, left = 0;                              \
                                                                        \
    bench_time(b) {                                                     \
      A##_t s;                                                          \
                                                                        \
      A##_init(&s);                                                     \
      FILL(A, &s, xs, n);                                               \
      full = held() - h;                                                \
                                                                        \
      for (size_t i = 0; i < m; ++i) {                                  \
        A##_free(&s, xs[(RANDOM) ? p[i] : i]);                          \
      }                                                                 \
                                                                        \
      left = held() - h;                                                \
      A##_fini(&s);                                                     \
    }                                                                   \
                                                                        \
    bench_ops(b, n);                                                    \
    bench_value(b, "kept", (double) left / (double) kc_max(full, 1UL)); \
    sys_free(p);                                                        \
    sys_free(xs);                                                       \
  }

#define DRAINS(A, DEF)                   \
  DRAIN(A, DEF, pool_drain_random, true) \
  DRAIN(A, DEF, pool_drain_oldest, false)

CYCLE(libc, BENCH_BASELINE)
CYCLE(pool, BENCH)
CYCLE(freelist, BENCH)

CHURN_WALK(libc, BENCH_BASELINE)
CHURN_WALK(pool, BENCH)
CHURN_WALK(freelist, BENCH)

// A region allocates, and frees everything at once.
BENCH(pool_cycle, region, b, SIZES) {
  size_t n = bench_param(b);
  struct obj** xs = kc__sys_check(sys_malloc_array(struct obj*, n));

  bench_time(b) {
    region_t r = r_create();

    for (size_t i = 0; i < n; ++i) {
      xs[i] = r_malloc(r, struct obj);
      xs[i]->a = i;
    }

    r_destroy(r);
  }

  bench_ops(b, n);
  sys_free(xs);
}

#if __has_include(<obstack.h>)
#include <obstack.h>

#define obstack_chunk_alloc malloc
#define obstack_chunk_free  free

// An obstack allocates, and frees everything at once.
BENCH(pool_cycle, obstack, b, SIZES) {
  size_t n = bench_param(b);
  struct obj** xs = kc__sys_check(sys_malloc_array(struct obj*, n));

  bench_time(b) {
    struct obstack o;

    obstack_init(&o);

    for (size_t i = 0; i < n; ++i) {
      xs[i] = obstack_alloc(&o, sizeof(struct obj));
      xs[i]->a = i;
    }

    obstack_free(&o, nullptr);
  }

  bench_ops(b, n);
  sys_free(xs);
}
#endif

PHASES(libc, BENCH_BASELINE)
PHASES(pool, BENCH)
PHASES(freelist, BENCH)

DRAINS(libc, BENCH_BASELINE)
DRAINS(pool, BENCH)
DRAINS(freelist, BENCH)

// After phases, the live objects through pool_foreach, in address order.
BENCH(pool_scatter, foreach, b, SIZES) {
  size_t n = bench_param(b);
  struct obj** xs = kc__sys_check(sys_malloc_array(struct obj*, n));
  pool_t s;

  pool_init(&s);
  FILL(pool, &s, xs, n);

  for (size_t k = 0; k < ROUNDS; ++k) {
    size_t* p = shuffled(n, k);

    PHASE(pool, &s, xs, n, p);
    sys_free(p);
  }

  uint64_t sum = 0;

  bench_time(b) {
    sum = 0;

    pool_foreach(struct obj* x, s) {
      sum += x->a;
    }

    bench_keep(sum);
  }

  if (sum != (uint64_t) n * (n - 1) / 2) {
    kc_panicf("Wrong sum");
  }

  bench_ops(b, n);
  pool_fini(&s);
  sys_free(xs);
}
