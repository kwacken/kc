#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// bench.h - A minimal benchmark runner.
//
// Benchmarks register themselves like tests (test.h) and are run by the main
// emitted in the one compilation unit defining KC_BENCH_MAIN. A benchmark runs
// once per parameter, given by bench_param; only its bench_time blocks are
// measured, and results are reported per operation (bench_ops).
//
// // bench/vec.c
// BENCH(vec, push, b, 1000, 1000000) {
//   size_t n = bench_param(b);
//   struct int_vec v = vec_new(struct int_vec);
//   bench_time(b) {
//     range_foreach(size_t i, 0UL, n) vec_push(&v, (int) i);
//   }
//   bench_ops(b, n);
//   vec_destroy(&v);
// }
//
// Each benchmark runs for several epochs; an epoch repeats it until its timed
// blocks have taken the target time. The median over epochs is reported for:
//   - ns:    wall time.
//   - cyc, ins, brm, l1m, cm: cycles, instructions, branch misses, L1 data read
//     misses and cache misses, from Linux perf events where available.
//   - alc, B: allocations and bytes requested, when the binary is linked with
//     -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc and KC_BENCH_WRAP.
//
// A benchmark may also report one value it computes itself, such as bytes per
// entry, with bench_value; its median is shown after the counters.
//
// A suite's BENCH_BASELINE is compared with each other benchmark in the suite
// with the same parameter: their epochs alternate, and the ratio of their
// medians is reported with a 99% confidence interval, marked * when the
// interval excludes 1. The ratio is of cycles where available, else of time.
//
// Usage: run_bench [--list] [--epochs N] [--time MS] [PATTERN...]
//   PATTERN is a suite name or a glob over "suite/name".
//   --epochs N  Epochs per benchmark (default 10).
//   --time MS   Target time of an epoch's timed blocks (default 20).
//
////////////////////////////////////////////////////////////////////////////////

#ifdef KC_BENCH_MAIN
#if __has_include(<linux/perf_event.h>) && __has_include(<sys/syscall.h>) \
  && __has_include(<unistd.h>)
#define KC__BENCH_PERF
#include <linux/perf_event.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
#endif

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "prelude.h"
#include "list.h"

// Define benchmark NAME in SUITE, given B, run once per parameter.
/////
// BENCH(vec, push, b, 1000, 1000000) { ... bench_param(b) ... }
#define KC_BENCH(SUITE, NAME, B, ...) \
  KC__BENCH(SUITE, NAME, B, false, __VA_ARGS__)

// Define the benchmark of SUITE the others are compared with.
#define KC_BENCH_BASELINE(SUITE, NAME, B, ...) \
  KC__BENCH(SUITE, NAME, B, true, __VA_ARGS__)

// The parameter of this run (0 if the benchmark has none).
#define kc_bench_param(B) ((size_t) (B)->param)

// Measure the block. It must not be left by break, return or goto.
/////
// bench_time(b) { work(); }
#define kc_bench_time(B)                               \
  for (bool kc__bt_k = kc__bench_start((B)); kc__bt_k; \
       kc__bt_k = kc__bench_stop((B)))

// Count N operations done by the timed blocks; without it, each timed block
// is one operation.
#define kc_bench_ops(B, N) ((void) ((B)->ops += (size_t) (N)))

// Keep the value X, so the work computing it is not optimized away.
#define kc_bench_keep(X)                                 \
  do {                                                   \
    auto kc__bk_x = (X);                                 \
    __asm__ volatile("" : : "r,m"(kc__bk_x) : "memory"); \
  } while (0)

// Report X as the value NAME of this run, e.g. a structure's bytes per entry.
#define kc_bench_value(B, NAME, X) \
  ((void) ((B)->vname = (NAME), (B)->value = (double) (X)))

// Make all memory appear read and written, so stores are not optimized away.
#define kc_bench_clobber() __asm__ volatile("" : : : "memory")

////////////////////////////////////////////////////////////////////////////////
// Private

#define kc__bench_fn(SUITE, NAME)  kc__bench_ ## SUITE ## __ ## NAME
#define kc__bench_reg(SUITE, NAME) kc__bench_reg_ ## SUITE ## __ ## NAME

// The parameters are listed with a trailing 0, which is the only one when
// there are none.
#define KC__BENCH(SUITE, NAME, B, BASE, ...)                            \
  static void kc__bench_fn(SUITE, NAME)(struct kc_bench * B);           \
  [[gnu::constructor]] static void kc__bench_reg(SUITE, NAME)(void) {   \
    static const size_t ps[] = { __VA_ARGS__ __VA_OPT__(, ) 0 };        \
    static struct kc__bench e = {                                       \
      .suite = #SUITE, .name = #NAME, .fun = kc__bench_fn(SUITE, NAME), \
      .params = ps, .nparams = kc_array_len(ps) - (0 __VA_OPT__(+1)),   \
      .baseline = BASE                                                  \
    };                                                                  \
                                                                        \
    kc_slist_insert(&kc__benches, &e, slist);                           \
  }                                                                     \
                                                                        \
  static void kc__bench_fn(SUITE, NAME)(struct kc_bench * B)

// Counters: wall time, perf events, then allocations.
enum {
  KC__BENCH_NS,
  KC__BENCH_CYC,
  KC__BENCH_INS,
  KC__BENCH_BRM,
  KC__BENCH_L1M,
  KC__BENCH_CM,
  KC__BENCH_ALC,
  KC__BENCH_BYTES,
  KC__BENCH_COUNTERS
};

// A run of a benchmark with one parameter, accumulating its timed blocks.
struct kc_bench {
  size_t param;
  size_t ops, blocks;
  const char* vname;
  double value;
  uint64_t acc[KC__BENCH_COUNTERS];
  uint64_t start[KC__BENCH_COUNTERS];
};

struct kc__bench {
  kc_slist_field_t(struct kc__bench) slist;
  const char* suite;
  const char* name;
  void (*fun)(struct kc_bench*);
  const size_t* params;
  size_t nparams;
  bool baseline;
};

KC_SLIST_DECL(kc__bench_slist, struct kc__bench);

// Defined by the KC_BENCH_MAIN compilation unit.
extern struct kc__bench_slist kc__benches;

// Start and stop measuring a timed block; start returns true, stop false.
bool
kc__bench_start(struct kc_bench* b);
bool
kc__bench_stop(struct kc_bench* b);

////////////////////////////////////////////////////////////////////////////////
// Runner

#ifdef KC_BENCH_MAIN

struct kc__bench_slist kc__benches;

static const char* const kc__bench_names[KC__BENCH_COUNTERS]
  = { "ns", "cyc", "ins", "brm", "l1m", "cm", "alc", "B" };

// Whether each counter is measured.
static bool kc__bench_on[KC__BENCH_COUNTERS] = { [KC__BENCH_NS] = true };

////////////////////////////////////////////////////////////////////////////////
// Allocation counters

static uint64_t kc__bench_allocs, kc__bench_bytes;

#ifdef KC_BENCH_WRAP

void*
__real_malloc(size_t n);
void*
__real_calloc(size_t n, size_t size);
void*
__real_realloc(void* p, size_t n);

void*
__wrap_malloc(size_t n) {
  ++kc__bench_allocs;
  kc__bench_bytes += n;
  return __real_malloc(n);
}

void*
__wrap_calloc(size_t n, size_t size) {
  ++kc__bench_allocs;
  kc__bench_bytes += (uint64_t) n * size;
  return __real_calloc(n, size);
}

void*
__wrap_realloc(void* p, size_t n) {
  ++kc__bench_allocs;
  kc__bench_bytes += n;
  return __real_realloc(p, n);
}

#endif // KC_BENCH_WRAP

////////////////////////////////////////////////////////////////////////////////
// Perf events

#ifdef KC__BENCH_PERF

// The group leader's descriptor, and the counter of each value it reads.
static int kc__bench_fd = -1;
static size_t kc__bench_nperf;
static int kc__bench_perf_ctr[KC__BENCH_COUNTERS];

// Open counter C for event TYPE and CONFIG in the group, if it is supported.
static void
kc__bench_perf_open(int c, uint32_t type, uint64_t config) {
  struct perf_event_attr a = {
    .type = type,
    .size = sizeof(a),
    .config = config,
    .read_format = PERF_FORMAT_GROUP,
    .exclude_kernel = 1,
    .exclude_hv = 1,
  };

  long fd = syscall(SYS_perf_event_open, &a, 0, -1, kc__bench_fd, 0);

  if (fd < 0) {
    return;
  }

  if (kc__bench_fd < 0) {
    kc__bench_fd = (int) fd;
  }

  kc__bench_on[c] = true;
  kc__bench_perf_ctr[kc__bench_nperf++] = c;
}

static void
kc__bench_perf_init(void) {
  kc__bench_perf_open(KC__BENCH_CYC, PERF_TYPE_HARDWARE,
                      PERF_COUNT_HW_CPU_CYCLES);

  if (kc__bench_fd < 0) {
    return;
  }

  kc__bench_perf_open(KC__BENCH_INS, PERF_TYPE_HARDWARE,
                      PERF_COUNT_HW_INSTRUCTIONS);
  kc__bench_perf_open(KC__BENCH_BRM, PERF_TYPE_HARDWARE,
                      PERF_COUNT_HW_BRANCH_MISSES);
  kc__bench_perf_open(KC__BENCH_L1M, PERF_TYPE_HW_CACHE,
                      PERF_COUNT_HW_CACHE_L1D
                        | (PERF_COUNT_HW_CACHE_OP_READ << 8)
                        | (PERF_COUNT_HW_CACHE_RESULT_MISS << 16));
  kc__bench_perf_open(KC__BENCH_CM, PERF_TYPE_HARDWARE,
                      PERF_COUNT_HW_CACHE_MISSES);
}

// Read the perf counters into V.
static void
kc__bench_perf_read(uint64_t* v) {
  kc_requires_valid(v);

  uint64_t buf[1 + KC__BENCH_COUNTERS];

  if (kc__bench_fd < 0 || read(kc__bench_fd, buf, sizeof(buf)) < 0) {
    return;
  }

  for (size_t i = 0; i < buf[0] && i < kc__bench_nperf; ++i) {
    v[kc__bench_perf_ctr[i]] = buf[1 + i];
  }
}

#else

static void
kc__bench_perf_init(void) {
}

static void
kc__bench_perf_read(uint64_t* v) {
  kc_requires_valid(v);
}

#endif // KC__BENCH_PERF

////////////////////////////////////////////////////////////////////////////////
// Measurement

static uint64_t
kc__bench_now(void) {
  struct timespec t;
#ifdef CLOCK_MONOTONIC
  clock_gettime(CLOCK_MONOTONIC, &t);
#else
  timespec_get(&t, TIME_UTC);
#endif
  return (uint64_t) t.tv_sec * 1000000000 + (uint64_t) t.tv_nsec;
}

// Read every counter into V; time last, so it excludes reading the others.
static void
kc__bench_read(uint64_t* v) {
  kc_requires_valid(v);

  kc__bench_perf_read(v);
  v[KC__BENCH_ALC] = kc__bench_allocs;
  v[KC__BENCH_BYTES] = kc__bench_bytes;
  v[KC__BENCH_NS] = kc__bench_now();
}

bool
kc__bench_start(struct kc_bench* b) {
  kc_requires_valid(b);

  kc__bench_read(b->start);
  return true;
}

bool
kc__bench_stop(struct kc_bench* b) {
  kc_requires_valid(b);

  uint64_t v[KC__BENCH_COUNTERS] = {};
  v[KC__BENCH_NS] = kc__bench_now();
  kc__bench_perf_read(v);
  v[KC__BENCH_ALC] = kc__bench_allocs;
  v[KC__BENCH_BYTES] = kc__bench_bytes;

  for (size_t c = 0; c < KC__BENCH_COUNTERS; ++c) {
    b->acc[c] += v[c] - b->start[c];
  }

  ++b->blocks;
  return false;
}

// Run E with parameter P for an epoch of TARGET ns of timed blocks, storing
// each counter per operation in OUT, then its value, if it reports one under
// *VNAME.
static void
kc__bench_epoch(const struct kc__bench* e, size_t p, uint64_t target,
                double* out, const char** vname) {
  kc_requires_valid(e, out, vname);

  struct kc_bench b = { .param = p };

  // Stop also if setup dominates, at ten times the target in all.
  uint64_t end = kc__bench_now() + 10 * target;

  do {
    e->fun(&b);

    if (b.blocks == 0) {
      kc_panicf("Benchmark %s/%s has no bench_time block", e->suite, e->name);
    }
  } while (b.acc[KC__BENCH_NS] < target && kc__bench_now() < end);

  size_t ops = b.ops ? b.ops : b.blocks;

  for (size_t c = 0; c < KC__BENCH_COUNTERS; ++c) {
    out[c] = (double) b.acc[c] / (double) ops;
  }

  out[KC__BENCH_COUNTERS] = b.value;
  *vname = b.vname;
}

////////////////////////////////////////////////////////////////////////////////
// Statistics

static int
kc__bench_cmp(const void* lhs, const void* rhs) {
  kc_requires_valid(lhs, rhs);

  double a = *(const double*) lhs, b = *(const double*) rhs;
  return (a > b) - (a < b);
}

// The median of the N values at X, which are reordered.
static double
kc__bench_median(double* x, size_t n) {
  kc_requires_valid(x);

  qsort(x, n, sizeof(*x), kc__bench_cmp);
  return n % 2 ? x[n / 2] : (x[n / 2 - 1] + x[n / 2]) / 2;
}

// Two-sided 99% quantiles of Student's t with 1 to 30 degrees of freedom.
static const double kc__bench_t99[] = {
  63.657, 9.925, 5.841, 4.604, 4.032, 3.707, 3.499, 3.355, 3.250, 3.169,
  3.106,  3.055, 3.012, 2.977, 2.947, 2.921, 2.898, 2.878, 2.861, 2.845,
  2.831,  2.819, 2.807, 2.797, 2.787, 2.779, 2.771, 2.763, 2.756, 2.750,
};

// Print the ratio of paired values A over B (N each), with a 99% confidence
// interval from the mean and deviation of their logarithms.
static void
kc__bench_ratio(const double* a, const double* b, size_t n) {
  kc_requires_valid(a, b);

  double s = 0, ss = 0;

  for (size_t i = 0; i < n; ++i) {
    double d = log(a[i] / b[i]);
    s += d;
    ss += d * d;
  }

  double m = s / (double) n;

  if (n < 2) {
    printf("  %.3fx", exp(m));
    return;
  }

  double sd = sqrt(fmax(0, (ss - s * m) / (double) (n - 1)));
  double t
    = n - 1 <= kc_array_len(kc__bench_t99) ? kc__bench_t99[n - 2] : 2.576;
  double h = t * sd / sqrt((double) n);
  bool sig = m - h > 0 || m + h < 0;
  printf("  %.3fx [%.3f, %.3f]%s", exp(m), exp(m - h), exp(m + h),
         sig ? " *" : "");
}

////////////////////////////////////////////////////////////////////////////////
// Running

// Match S against glob PAT, supporting * and ?.
static bool
kc__bench_glob(const char* pat, const char* s) {
  kc_requires_valid(pat, s);

  if (*pat == '*') {
    return kc__bench_glob(pat + 1, s) || (*s && kc__bench_glob(pat, s + 1));
  } else if (*s && (*pat == '?' || *pat == *s)) {
    return kc__bench_glob(pat + 1, s + 1);
  }

  return !*pat && !*s;
}

static bool
kc__bench_match(const struct kc__bench* e, char** pats, size_t npats) {
  kc_requires_valid(e, pats);

  char full[256];
  snprintf(full, sizeof(full), "%s/%s", e->suite, e->name);

  for (size_t i = 0; i < npats; ++i) {
    if (!strcmp(pats[i], e->suite) || kc__bench_glob(pats[i], full)) {
      return true;
    }
  }

  return npats == 0;
}

// Order by suite, the baseline first, then by name.
static int
kc__bench_order(const void* lhs, const void* rhs) {
  kc_requires_valid(lhs, rhs);

  const struct kc__bench* a = *kc_cast(const struct kc__bench* const*, lhs);
  const struct kc__bench* b = *kc_cast(const struct kc__bench* const*, rhs);
  int c = strcmp(a->suite, b->suite);

  if (c) {
    return c;
  }

  if (a->baseline != b->baseline) {
    return a->baseline ? -1 : 1;
  }

  return strcmp(a->name, b->name);
}

static bool
kc__bench_has(const struct kc__bench* e, size_t p) {
  kc_requires_valid(e);

  for (size_t i = 0; i < e->nparams; ++i) {
    if (e->params[i] == p) {
      return true;
    }
  }

  return false;
}

struct kc__bench_opts {
  size_t epochs;
  uint64_t target;
};

// Run the N benchmarks G, all with parameter P, alternating their epochs, and
// report them.
static void
kc__bench_group(const struct kc__bench** g, size_t n, size_t p,
                struct kc__bench_opts o) {
  kc_requires_valid(g);

  // The counters, then the benchmark's value.
  const size_t nc = KC__BENCH_COUNTERS + 1, ne = o.epochs;

  // Each benchmark's counters, by epoch: r[(i * nc + c) * ne + k].
  double* r = kc__sys_check(kc_sys_malloc_array(double, n * nc * ne));
  double* v = kc__sys_check(kc_sys_malloc_array(double, nc));
  const char** vn = kc__sys_check(kc_sys_malloc_array(const char*, n));

  for (size_t i = 0; i < n; ++i) {
    kc__bench_epoch(g[i], p, o.target, v, &vn[i]); // Warm up.
  }

  for (size_t k = 0; k < ne; ++k) {
    for (size_t i = 0; i < n; ++i) {
      kc__bench_epoch(g[i], p, o.target, v, &vn[i]);

      for (size_t c = 0; c < nc; ++c) {
        r[(i * nc + c) * ne + k] = v[c];
      }
    }
  }

  // Compare on cycles if measured, else time.
  size_t cmp = kc__bench_on[KC__BENCH_CYC] ? KC__BENCH_CYC : KC__BENCH_NS;
  double* base = g[0]->baseline ? r + cmp * ne : nullptr;
  double* m = kc__sys_check(kc_sys_malloc_array(double, ne));

  for (size_t i = 0; i < n; ++i) {
    char full[256];
    snprintf(full, sizeof(full), "%s/%s", g[i]->suite, g[i]->name);
    printf("%-32s %10zu", full, p);

    for (size_t c = 0; c < KC__BENCH_COUNTERS; ++c) {
      if (!kc__bench_on[c]) {
        continue;
      }

      memcpy(m, r + (i * nc + c) * ne, ne * sizeof(*m));
      printf(" %9.4g", kc__bench_median(m, ne));
    }

    if (base && i > 0) {
      kc__bench_ratio(r + (i * nc + cmp) * ne, base, ne);
    }

    if (vn[i]) {
      memcpy(m, r + (i * nc + KC__BENCH_COUNTERS) * ne, ne * sizeof(*m));
      printf("  %s=%.4g", vn[i], kc__bench_median(m, ne));
    }

    putchar('\n');
  }

  fflush(stdout);
  kc_sys_free(vn);
  kc_sys_free(m);
  kc_sys_free(v);
  kc_sys_free(r);
}

int
main(int argc, char** argv) {
  struct kc__bench_opts o = { .epochs = 10, .target = 20000000 };
  bool list = false;
  char** pats = argv + 1;
  size_t npats = 0;

  for (int i = 1; i < argc; ++i) {
    const char* a = argv[i];
    bool ok = true, more = i + 1 < argc;

    if (!strcmp(a, "--list")) {
      list = true;
    } else if (more && !strcmp(a, "--epochs")) {
      long n = strtol(argv[++i], nullptr, 10);
      o.epochs = (size_t) n;
      ok = n > 0;
    } else if (more && !strcmp(a, "--time")) {
      long n = strtol(argv[++i], nullptr, 10);
      o.target = (uint64_t) n * 1000000;
      ok = n > 0;
    } else if (a[0] == '-') {
      ok = false;
    } else {
      pats[npats++] = argv[i];
    }

    if (!ok) {
      fprintf(stderr,
              "usage: %s [--list] [--epochs N] [--time MS] "
              "[PATTERN...]\n",
              argv[0]);
      return 2;
    }
  }

  size_t count = kc_slist_len(&kc__benches, slist), n = 0;
  const struct kc__bench** es
    = kc__sys_check(kc_sys_malloc_array(const struct kc__bench*, count));
  const struct kc__bench** g
    = kc__sys_check(kc_sys_malloc_array(const struct kc__bench*, count));

  kc_slist_foreach(struct kc__bench* e, &kc__benches, slist) {
    if (kc__bench_match(e, pats, npats)) {
      es[n++] = e;
    }
  }

  qsort(es, n, sizeof(*es), kc__bench_order);

  if (n == 0) {
    fprintf(stderr, "No benchmarks matched.\n");
    return 1;
  }

  if (!list) {
    kc__bench_perf_init();
#ifdef KC_BENCH_WRAP
    kc__bench_on[KC__BENCH_ALC] = kc__bench_on[KC__BENCH_BYTES] = true;
#endif
    printf("%-32s %10s", "per op", "param");

    for (size_t c = 0; c < KC__BENCH_COUNTERS; ++c) {
      if (kc__bench_on[c]) {
        printf(" %9s", kc__bench_names[c]);
      }
    }

    printf("  vs baseline\n");
  }

  // Each benchmark's parameters, grouped with the others in its suite having
  // the same parameter, unless an earlier one already ran that group.
  for (size_t i = 0; i < n; ++i) {
    if (list) {
      printf("%s/%s\n", es[i]->suite, es[i]->name);
      continue;
    }

    for (size_t j = 0; j < es[i]->nparams; ++j) {
      size_t p = es[i]->params[j], ng = 0;
      bool done = false;

      for (size_t k = 0; k < n; ++k) {
        if (strcmp(es[k]->suite, es[i]->suite) || !kc__bench_has(es[k], p)) {
          continue;
        } else if (k < i) {
          done = true;
        }

        g[ng++] = es[k];
      }

      if (!done) {
        kc__bench_group(g, ng, p, o);
      }
    }
  }

  kc_sys_free(g);
  kc_sys_free(es);
  return 0;
}

#endif // KC_BENCH_MAIN

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_BENCH)
#define BENCH          KC_BENCH
#define BENCH_BASELINE KC_BENCH_BASELINE
#define bench_param    kc_bench_param
#define bench_time     kc_bench_time
#define bench_ops      kc_bench_ops
#define bench_keep     kc_bench_keep
#define bench_value    kc_bench_value
#define bench_clobber  kc_bench_clobber
#endif
