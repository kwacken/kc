#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// test.h - A minimal test runner.
//
// Tests register themselves and are run by the main emitted in the one
// compilation unit defining KC_TEST_MAIN. Each test runs in a forked process
// with a fresh region, so crashes and contract failures fail only that test.
//
// // test/main.c
// #define KC_TEST_MAIN
// #include "kc/test.h"
//
// // test/vec.c
// TEST(vec, push, r) { ...; check_eq(vec_len(&v), 1); }
//
// Tests are only compiled when KC_TESTING is defined. Forking requires POSIX
// (<unistd.h>, <sys/wait.h>); elsewhere tests run in-process and death tests
// are skipped. Only the KC_TEST_MAIN compilation unit includes system headers.
// Define KC_TEST_NO_FORK to force the in-process fallback.
//
// A test that draws values from its stream (see gen.h) is a property: it runs
// as several cases, each with its own stream and region. Case 0 draws only
// zero bytes; case K draws random bytes from a seed derived from K. The
// stream's first byte is the case's size, which scales gen_size: it grows from
// 0 in case 0 to 255 halfway through the cases. A failing case reports its
// seed and size, and --seed with --size replays exactly that case. The failing
// stream is then shrunk: smaller streams (cut, with bytes deleted, zeroed or
// reduced) are kept while the test still fails the same way, and the smallest
// is reported as a hex --stream, which replays it.
//
// Usage: run_test [-v] [--list] [--no-fork] [--cases N] [--seed S]
//                 [--size N] [--stream HEX] [--base-seed S] [--shrinks N]
//                 [PATTERN...]
//   PATTERN is a suite name or a glob over "suite/name".
//   --cases N      Cases per property (default 100).
//   --seed S       Run one case with seed S; 0 is the zero stream.
//   --size N       The size for --seed, 0 to 255 (default 255).
//   --stream HEX   Run one case on the bytes HEX, then zeros.
//   --base-seed S  Derive the case seeds from S (default 0).
//   --shrinks N    Runs spent shrinking a failure (default 10000; 0 for none).
//
////////////////////////////////////////////////////////////////////////////////

#ifdef KC_TEST_MAIN
#if !defined(KC_TEST_NO_FORK) \
  && __has_include(<unistd.h>) && __has_include(<sys/wait.h>)
#define KC__TEST_FORK
#include <unistd.h>
#include <sys/wait.h>
#if __has_include(<sys/mman.h>)
#include <sys/mman.h>
#endif
#endif
#endif

#include <errno.h>
#include <inttypes.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "prelude.h"
#include "hash.h"
#include "str.h"
#include "list.h"
#include "region.h"
#include "sum.h"

// LeakSanitizer's check, run by a forked case itself (see kc__test_leaked).
#if defined(KC__TEST_FORK) && defined(KC_ASAN) \
  && __has_include(<sanitizer/lsan_interface.h>)
#define KC__TEST_LSAN
#include <sanitizer/lsan_interface.h>
#endif

// Define test NAME in SUITE, given a fresh region REG.
/////
// TEST(vec, push, r) { ... }
#ifdef KC_TESTING
#define KC_TEST(SUITE, NAME, REG)                                     \
  static void kc__test_fn(SUITE, NAME)(kc_region_t REG);              \
  [[gnu::constructor]] static void kc__test_reg(SUITE, NAME)(void) {  \
    static struct kc__test t = {                                      \
      .suite = #SUITE, .name = #NAME, .fun = kc__test_fn(SUITE, NAME) \
    };                                                                \
                                                                      \
    kc_slist_insert(&kc__tests, &t, slist);                           \
  }                                                                   \
                                                                      \
  static void kc__test_fn(SUITE, NAME)(kc_region_t REG)
#else
#define KC_TEST(SUITE, NAME, REG) \
  [[maybe_unused]] static void kc__test_fn(SUITE, NAME)(kc_region_t REG)
#endif

// Check COND holds, continuing the test on failure.
#define kc_check(COND) \
  kc__test_assert(false, COND, "%s", "check(" #COND ")")

// Check COND holds, ending the test on failure.
#define kc_require(COND) \
  kc__test_assert(true, COND, "%s", "require(" #COND ")")

// Check COND holds, with a printf-style message on failure. The text of COND
// is an argument, not part of the format, as it may contain %.
/////
// checkf(x > 3, "x was %d", x);
#define kc_checkf(COND, FMT, ...) \
  kc__test_assert(false, COND, "check(%s): " FMT, #COND __VA_OPT__(,) __VA_ARGS__)

#define kc_requiref(COND, FMT, ...) \
  kc__test_assert(true, COND, "require(%s): " FMT, #COND __VA_OPT__(,) __VA_ARGS__)

// Check A == B, printing both values on failure.
/////
// Supports integers, floating point, pointers, C strings (by content) and
// string_t. Mixed signedness is caught by -Wsign-conversion.
#define kc_check_eq(A, B) \
  kc__test_eq(false, A, B, "check_eq(" #A ", " #B ")")

#define kc_require_eq(A, B) \
  kc__test_eq(true, A, B, "require_eq(" #A ", " #B ")")

// Check that the statements terminate the process, e.g. through a contract.
/////
// check_dies(vec_pop(&empty));
#define kc_check_dies(...)                                                  \
  do {                                                                      \
    if (kc__test_death_begin()) { __VA_ARGS__; kc__test_death_survived(); } \
    kc__test_death_end(__FILE__, __LINE__, "check_dies(" #__VA_ARGS__ ")"); \
  } while (0)

////////////////////////////////////////////////////////////////////////////////
// Private

#define kc__test_fn(SUITE, NAME) kc__test_ ## SUITE ## __ ## NAME
#define kc__test_reg(SUITE, NAME) kc__test_reg_ ## SUITE ## __ ## NAME

#define kc__test_assert(FATAL, COND, ...)                    \
  do {                                                       \
    if (!(COND)) {                                           \
      kc__test_fail(__FILE__, __LINE__, FATAL, __VA_ARGS__); \
    }                                                        \
  } while (0)

#define kc__test_eq(FATAL, A, B, EXPR)                                     \
  _Generic((A),                                                            \
    char: kc__test_eq_i, signed char: kc__test_eq_i, short: kc__test_eq_i, \
    int: kc__test_eq_i, long: kc__test_eq_i, long long: kc__test_eq_i,     \
    bool: kc__test_eq_u, unsigned char: kc__test_eq_u,                     \
    unsigned short: kc__test_eq_u, unsigned: kc__test_eq_u,                \
    unsigned long: kc__test_eq_u, unsigned long long: kc__test_eq_u,       \
    float: kc__test_eq_f, double: kc__test_eq_f,                           \
    char*: kc__test_eq_s, const char*: kc__test_eq_s,                      \
    kc_string_t: kc__test_eq_str,                                          \
    default: kc__test_eq_p)(__FILE__, __LINE__, FATAL, EXPR, (A), (B))

// Exit statuses of a forked test, distinct from exit(1): failed checks, and
// passed after drawing from the stream.
#define KC__TEST_FAILED 101
#define KC__TEST_DREW   102

struct kc__test {
  kc_slist_field_t(struct kc__test) slist;
  const char* suite;
  const char* name;
  void (*fun)(kc_region_t);
};

KC_SLIST_DECL(kc__test_slist, struct kc__test);

// The bytes a test draws: BUF first, then random bytes from SEED, or zeros if
// SEED is 0.
struct kc__test_stream {
  const unsigned char* buf;
  size_t len, pos;
  uint64_t seed, rng;
  size_t draws;
};

// What a case did, kept where a crashed forked case leaves it for the runner:
// the bytes it drew (USED counts past the capacity) and its first failed check.
struct kc__test_rec {
  size_t used;
  const char* file;
  int line;
  unsigned char bytes[1 << 20];
};

struct kc__test_ctx {
  const struct kc__test* test;
  size_t fails;
  bool death; // In a check_dies child.
  jmp_buf jb;
  struct kc__test_stream stream;
  struct kc__test_rec* rec; // Null when not recording.
  size_t idx;               // Case number.
  bool replay;              // Running the one case given by --seed or --stream.
  bool quiet;               // Shrinking: report nothing.
  unsigned char size;       // Scales gen_size; the stream's first byte.
};

// Defined by the KC_TEST_MAIN compilation unit.
extern struct kc__test_slist kc__tests;
extern struct kc__test_ctx kc__test_ctx;

// Death tests: begin returns true in the child, which runs the statements and
// calls survived; end checks the outcome in the parent.
bool
kc__test_death_begin(void);
[[noreturn]] void
kc__test_death_survived(void);
void
kc__test_death_end(const char* file, int line, const char* expr);

////////////////////////////////////////////////////////////////////////////////
// Stream

// Restart the stream with N bytes at BUF, then bytes from SEED.
[[maybe_unused]] static inline void
kc__test_stream_init(const void* buf, size_t n, uint64_t seed) {
  kc_requires_valid_n((const char*) buf, n);
  kc_assigns(kc__test_ctx.stream);

  kc__test_ctx.stream = (struct kc__test_stream) {
    .buf = buf, .len = n, .seed = seed, .rng = seed
  };
}

// Draw N bytes from the stream into OUT.
KC_ACCESS(write_only, 1, 2) [[maybe_unused]] static inline void
kc__test_draw(void* out, size_t n) {
  kc_requires_valid_n((char*) out, n);
  kc_assigns(kc__test_ctx.stream, ((unsigned char*) out)[0]);

  struct kc__test_stream* s = &kc__test_ctx.stream;
  unsigned char* o = out;
  struct kc__test_rec* r = kc__test_ctx.rec;
  ++s->draws;

  while (n--) {
    if (s->pos < s->len) {
      *o = s->buf[s->pos++];
    } else if (s->seed) {
      // SplitMix64: a Weyl sequence through its output function.
      s->rng += 0x9e3779b97f4a7c15ULL;
      *o = (unsigned char) (kc_hash_u64(s->rng) >> 56);
    } else {
      *o = 0;
    }

    if (r && r->used < sizeof(r->bytes)) {
      r->bytes[r->used] = *o;
    }

    if (r) {
      ++r->used;
    }

    ++o;
  }
}

// The size of case K of N: 0 for case 0, growing to 255 halfway.
[[maybe_unused]] static inline unsigned char
kc__test_size(size_t k, size_t n) {
  kc_requires(k < n);
  kc_assigns();
  kc_ensures(k > 0 || kc_result == 0);

  size_t h = (n + 1) / 2;

  if (k >= h) {
    return 255;
  }

  return (unsigned char) ((255 * k + h - 1) / h);
}

// Print the case being run, if it is one case of a property.
[[maybe_unused]] static inline void
kc__test_print_case(bool drew) {
  const struct kc__test_ctx* c = &kc__test_ctx;

  if (c->stream.seed == 0 && c->stream.len > 0) {
    printf(" [--stream ");

    for (size_t i = 0; i < c->stream.len; ++i) {
      printf("%02x", c->stream.buf[i]);
    }

    putchar(']');
  } else if (c->replay) {
    printf(" [--seed 0x%016" PRIx64 " --size %d]", c->stream.seed, c->size);
  } else if (drew || c->idx > 0) {
    printf(" [case %zu: --seed 0x%016" PRIx64 " --size %d]", c->idx,
           c->stream.seed, c->size);
  }
}

////////////////////////////////////////////////////////////////////////////////

[[gnu::format(printf, 4, 5)]] static inline void
kc__test_fail(const char* file, int line, bool fatal, const char* fmt, ...) {
  kc_requires_valid(file, fmt);

  const struct kc__test* t = kc__test_ctx.test;
  struct kc__test_rec* r = kc__test_ctx.rec;

  if (kc__test_ctx.fails++ == 0 && r) {
    r->file = file;
    r->line = line;
  }

  if (!kc__test_ctx.quiet) {
    if (kc__test_ctx.fails == 1) {
      printf("FAIL %s/%s", t->suite, t->name);
      kc__test_print_case(kc__test_ctx.stream.draws > 0);
      putchar('\n');
    }

    printf("  %s:%d: ", file, line);
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
    putchar('\n');

    // Flush now, as a later crash in a forked test would lose the buffer.
    fflush(stdout);
  }

  if (fatal && kc__test_ctx.death) {
    _Exit(KC__TEST_FAILED);
  } else if (fatal) {
    longjmp(kc__test_ctx.jb, 1);
  }
}

[[maybe_unused]] static void
kc__test_eq_i(const char* f, int l, bool fatal, const char* e, intmax_t a,
              intmax_t b) {
  kc_requires_valid(f, e);

  if (a != b) {
    kc__test_fail(f, l, fatal, "%s: %jd vs %jd", e, a, b);
  }
}

[[maybe_unused]] static void
kc__test_eq_u(const char* f, int l, bool fatal, const char* e, uintmax_t a,
              uintmax_t b) {
  kc_requires_valid(f, e);

  if (a != b) {
    kc__test_fail(f, l, fatal, "%s: %ju vs %ju", e, a, b);
  }
}

[[maybe_unused]] static void
kc__test_eq_f(const char* f, int l, bool fatal, const char* e, double a,
              double b) {
  kc_requires_valid(f, e);

  if (a != b) {
    kc__test_fail(f, l, fatal, "%s: %g vs %g", e, a, b);
  }
}

[[maybe_unused]] static void
kc__test_eq_p(const char* f, int l, bool fatal, const char* e, const void* a,
              const void* b) {
  kc_requires_valid(f, e);

  if (a != b) {
    kc__test_fail(f, l, fatal, "%s: %p vs %p", e, a, b);
  }
}

[[maybe_unused]] static void
kc__test_eq_s(const char* f, int l, bool fatal, const char* e, const char* a,
              const char* b) {
  kc_requires_valid(f, e);

  if (a == b || (a && b && !strcmp(a, b))) {
    return;
  }

  kc__test_fail(f, l, fatal, "%s: \"%s\" vs \"%s\"", e, a ? a : "(null)",
                b ? b : "(null)");
}

[[maybe_unused]] static void
kc__test_eq_str(const char* f, int l, bool fatal, const char* e, kc_string_t a,
                kc_string_t b) {
  kc_requires_valid(f, e);

  if (kc_string_eq(a, b)) {
    return;
  }

  kc__test_fail(f, l, fatal,
                "%s: \"" kc_string_fmt "\" vs \"" kc_string_fmt "\"", e,
                kc_string_fmt_arg(a), kc_string_fmt_arg(b));
}

////////////////////////////////////////////////////////////////////////////////
// Runner

#ifdef KC_TEST_MAIN

struct kc__test_slist kc__tests;
struct kc__test_ctx kc__test_ctx;

// Match S against glob PAT, supporting * and ?.
static bool
kc__test_glob(const char* pat, const char* s) {
  kc_requires_valid(pat, s);

  if (*pat == '*') {
    return kc__test_glob(pat + 1, s) || (*s && kc__test_glob(pat, s + 1));
  } else if (*s && (*pat == '?' || *pat == *s)) {
    return kc__test_glob(pat + 1, s + 1);
  }

  return !*pat && !*s;
}

static int
kc__test_cmp(const void* lhs, const void* rhs) {
  kc_requires_valid(lhs, rhs);

  const struct kc__test* a = *kc_cast(const struct kc__test* const*, lhs);
  const struct kc__test* b = *kc_cast(const struct kc__test* const*, rhs);
  int c = strcmp(a->suite, b->suite);
  return c ? c : strcmp(a->name, b->name);
}

static bool
kc__test_match(const struct kc__test* t, char** pats, size_t npats) {
  kc_requires_valid(t, pats);

  char full[256];
  snprintf(full, sizeof(full), "%s/%s", t->suite, t->name);

  char** p;

  kc_array_foreach(p, npats, pats) {
    if (!strcmp(*p, t->suite) || kc__test_glob(*p, full)) {
      return true;
    }
  }

  return npats == 0;
}

// How a test ended. A passed test records whether it drew from its stream.
KC_SUM_DECL(kc__test_outcome, (passed, bool), (failed), (exited, int),
            (signaled, int) );

struct kc__test_opts {
  bool verbose, forked;
  size_t cases, shrinks;
  uint64_t base;
};

// Prepare to run case IDX of test T, on N bytes at BUF then bytes from SEED.
static void
kc__test_begin(const struct kc__test* t, size_t idx, const unsigned char* buf,
               size_t n, uint64_t seed) {
  kc_requires_valid(t);
  kc_requires_valid_n(buf, n);

  kc__test_ctx.test = t;
  kc__test_ctx.fails = 0;
  kc__test_ctx.idx = idx;
  kc__test_stream_init(buf, n, seed);

  if (kc__test_ctx.rec) {
    kc__test_ctx.rec->used = 0;
    kc__test_ctx.rec->file = nullptr;
    kc__test_ctx.rec->line = 0;
  }

  // The size is drawn for the test, which has drawn nothing itself yet.
  kc__test_draw(&kc__test_ctx.size, 1);
  kc__test_ctx.stream.draws = 0;
}

// Run the prepared case in this process.
static struct kc__test_outcome
kc__test_run(void) {
  kc_region_t r = kc_r_create();

  if (setjmp(kc__test_ctx.jb) == 0) {
    kc__test_ctx.test->fun(r);
  }

  kc_r_destroy(r);
  return kc__test_ctx.fails == 0 ? kc_sum_new(struct kc__test_outcome, passed,
                                              kc__test_ctx.stream.draws > 0)
                                 : kc_sum_new(struct kc__test_outcome, failed);
}

// Report the outcome O of the case just run, returning whether it passed.
static bool
kc__test_report(struct kc__test_outcome o) {
  const struct kc__test* t = kc__test_ctx.test;

  if (kc__test_ctx.quiet) {
    return kc_sum_is(&o, passed);
  }

  switch (o.tag) {
  case kc_sum_tag(&o, passed): return true;
  case kc_sum_tag(&o, failed):
    // Failed checks were already reported by the test.
    return false;
  case kc_sum_tag(&o, exited):
    printf("FAIL %s/%s", t->suite, t->name);
    kc__test_print_case(false);
    printf(": exited with status %d\n", o.exited);
    return false;
  case kc_sum_tag(&o, signaled):
    printf("FAIL %s/%s", t->suite, t->name);
    kc__test_print_case(false);
    printf(": killed by signal %d\n", o.signaled);
    return false;
  }

  KC_UNREACHABLE;
}

#ifdef KC__TEST_FORK

// Silence this process; if that fails, its output is just shown.
static void
kc__test_silence(void) {
  bool quiet
    = freopen("/dev/null", "w", stdout) && freopen("/dev/null", "w", stderr);
  KC_IGNORE(quiet);
}

// Wait for child P, a test or death test, and classify how it ended.
static struct kc__test_outcome
kc__test_wait(pid_t p) {
  int status;

  if (waitpid(p, &status, 0) < 0) {
    return kc_sum_new(struct kc__test_outcome, exited, -1);
  } else if (WIFSIGNALED(status)) {
    return kc_sum_new(struct kc__test_outcome, signaled, WTERMSIG(status));
  }

  switch (WEXITSTATUS(status)) {
  case 0: return kc_sum_new(struct kc__test_outcome, passed, false);
  case KC__TEST_DREW: return kc_sum_new(struct kc__test_outcome, passed, true);
  case KC__TEST_FAILED: return kc_sum_new(struct kc__test_outcome, failed);
  default:
    return kc_sum_new(struct kc__test_outcome, exited, WEXITSTATUS(status));
  }
}

// Whether the case just run leaked memory, under LeakSanitizer: a forked
// case ends by _Exit, which skips its check at exit, so it is run here. A
// leak is reported unless shrinking, after LeakSanitizer's own report.
static bool
kc__test_leaked(bool drew) {
  kc_requires_valid(kc__test_ctx.test);
  kc_assigns();

#ifdef KC__TEST_LSAN
  if (__lsan_do_recoverable_leak_check() == 0) {
    return false;
  }

  if (!kc__test_ctx.quiet) {
    const struct kc__test* t = kc__test_ctx.test;

    printf("FAIL %s/%s", t->suite, t->name);
    kc__test_print_case(drew);
    printf(": leaked memory\n");
  }

  return true;
#else
  KC_IGNORE(drew);
  return false;
#endif
}

// Run the prepared case in a child process.
static struct kc__test_outcome
kc__test_run_forked(void) {
  fflush(nullptr);
  pid_t p = fork();

  if (p < 0) {
    perror("fork");
    return kc__test_run();
  } else if (p == 0) {
    if (kc__test_ctx.quiet) {
      kc__test_silence();
    }

    struct kc__test_outcome o = kc__test_run();

    if (kc_sum_is(&o, passed) && kc__test_leaked(o.passed)) {
      o = kc_sum_new(struct kc__test_outcome, failed);
    }

    fflush(nullptr);
    _Exit(!kc_sum_is(&o, passed) ? KC__TEST_FAILED
          : o.passed             ? KC__TEST_DREW
                                 : 0);
  }

  return kc__test_wait(p);
}

static pid_t kc__test_death_pid;

bool
kc__test_death_begin(void) {
  fflush(nullptr);
  kc__test_death_pid = fork();

  if (kc__test_death_pid == 0) {
    // The record is the case's; the expected failure output is silenced.
    kc__test_ctx.death = true;
    kc__test_ctx.rec = nullptr;
    kc__test_silence();
  }

  return kc__test_death_pid == 0;
}

void
kc__test_death_survived(void) {
  _Exit(0);
}

void
kc__test_death_end(const char* file, int line, const char* expr) {
  if (kc__test_death_pid < 0) {
    kc__test_fail(file, line, false, "%s: fork failed", expr);
    return;
  }

  struct kc__test_outcome o = kc__test_wait(kc__test_death_pid);

  if (kc_sum_is(&o, passed)) {
    kc__test_fail(file, line, false, "%s", expr);
  }
}

#else // Without fork, run in-process and skip death tests.

static struct kc__test_outcome
kc__test_run_forked(void) {
  return kc__test_run();
}

bool
kc__test_death_begin(void) {
  return false;
}

void
kc__test_death_survived(void) {
  abort();
}

void
kc__test_death_end(const char* file, int line, const char* expr) {
  printf("  %s:%d: %s skipped, fork unavailable\n", file, line, expr);
}

#endif // KC__TEST_FORK

// Return a record for cases, shared with forked ones so it survives their
// crashes, or null if it cannot be.
static struct kc__test_rec*
kc__test_rec_new(bool forked) {
  static struct kc__test_rec local;
#if defined(KC__TEST_FORK) && defined(MAP_ANONYMOUS)
  if (forked) {
    void* p = mmap(nullptr, sizeof(struct kc__test_rec), PROT_READ | PROT_WRITE,
                   MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? nullptr : p;
  }
#elif defined(KC__TEST_FORK)
  if (forked) {
    return nullptr;
  }
#endif
  KC_IGNORE(forked);
  return &local;
}

// Run case IDX of test T on N bytes at BUF then bytes from SEED, returning its
// outcome.
static struct kc__test_outcome
kc__test_case(const struct kc__test* t, size_t idx, const unsigned char* buf,
              size_t n, uint64_t seed, struct kc__test_opts o) {
  kc_requires_valid(t);
  kc_requires_valid_n(buf, n);

  kc__test_begin(t, idx, buf, n, seed);
  return o.forked ? kc__test_run_forked() : kc__test_run();
}

////////////////////////////////////////////////////////////////////////////////
// Shrinking

// How a case failed, recorded after it ran.
struct kc__test_failure {
  struct kc__test_outcome o;
  const char* file;
  int line;
};

struct kc__test_shrink {
  const struct kc__test* t;
  struct kc__test_opts o;
  struct kc__test_failure want;
  unsigned char* b; // The smallest failing stream so far.
  size_t n, runs;
};

static struct kc__test_failure
kc__test_failure(struct kc__test_outcome o) {
  const struct kc__test_rec* r = kc__test_ctx.rec;
  return (struct kc__test_failure) { o, r->file, r->line };
}

// Check whether A and B failed the same way: the same first failed check,
// exit status or signal.
static bool
kc__test_same(struct kc__test_failure a, struct kc__test_failure b) {
  if (a.o.tag != b.o.tag) {
    return false;
  }

  switch (a.o.tag) {
  case kc_sum_tag(&a.o, passed): return true;
  case kc_sum_tag(&a.o, failed):
    return a.line == b.line && a.file && b.file && !strcmp(a.file, b.file);
  case kc_sum_tag(&a.o, exited): return a.o.exited == b.o.exited;
  case kc_sum_tag(&a.o, signaled): return a.o.signaled == b.o.signaled;
  }

  KC_UNREACHABLE;
}

// Run the test quietly on the M bytes at C; if it fails as wanted, keep the
// bytes it drew as the smallest stream.
static bool
kc__test_try(struct kc__test_shrink* s, const unsigned char* c, size_t m) {
  kc_requires_valid(s);
  kc_requires_valid_n(c, m);

  if (s->runs >= s->o.shrinks) {
    return false;
  }

  ++s->runs;
  kc__test_ctx.quiet = true;
  struct kc__test_outcome r = kc__test_case(s->t, 0, c, m, 0, s->o);
  kc__test_ctx.quiet = false;

  if (kc_sum_is(&r, passed) || !kc__test_same(kc__test_failure(r), s->want)) {
    return false;
  }

  // Bytes past those drawn are unused, and trailing zeros are implicit.
  if (kc__test_ctx.rec->used < m) {
    m = kc__test_ctx.rec->used;
  }

  while (m > 0 && c[m - 1] == 0) {
    --m;
  }

  memmove(s->b, c, m);
  s->n = m;
  return true;
}

// Shrink the stream in S, using C (of S->n bytes) for candidates, until no
// pass makes progress or the runs are spent.
static void
kc__test_shrink(struct kc__test_shrink* s, unsigned char* c) {
  kc_requires_valid(s, c);

  bool progress = true;

  while (progress && s->runs < s->o.shrinks) {
    progress = false;

    // Cut: the shortest failing prefix, by binary search.
    size_t lo = 0, hi = s->n;

    while (lo < hi) {
      size_t mid = lo + (hi - lo) / 2;
      memcpy(c, s->b, mid);

      if (kc__test_try(s, c, mid)) {
        hi = s->n;
        progress = true;
      } else {
        lo = mid + 1;
      }
    }

    // Delete blocks, from the end.
    for (size_t k = 16; k > 0; --k) {
      for (size_t i = s->n; i-- > 0;) {
        if (i + k > s->n) {
          continue;
        }

        memcpy(c, s->b, i);
        memcpy(c + i, s->b + i + k, s->n - i - k);
        progress |= kc__test_try(s, c, s->n - k);
      }
    }

    // Zero blocks.
    for (size_t k = 16; k > 0; k /= 2) {
      for (size_t i = 0; i + k <= s->n; ++i) {
        size_t j = i;

        while (j < i + k && !s->b[j]) {
          ++j;
        }

        if (j == i + k) {
          continue;
        }

        memcpy(c, s->b, s->n);
        memset(c + i, 0, k);
        progress |= kc__test_try(s, c, s->n);
      }
    }

    // Reduce bytes, by binary search.
    for (size_t i = 0; i < s->n; ++i) {
      unsigned blo = 0, bhi = s->b[i];

      while (blo < bhi && i < s->n) {
        unsigned mid = (blo + bhi) / 2;
        memcpy(c, s->b, s->n);
        c[i] = (unsigned char) mid;

        if (kc__test_try(s, c, s->n)) {
          bhi = mid;
          progress = true;
        } else {
          blo = mid + 1;
        }
      }
    }
  }
}

// Shrink the failing case of test T just run, with outcome R, and report the
// smallest stream that fails the same way.
static void
kc__test_minimize(const struct kc__test* t, struct kc__test_outcome r,
                  struct kc__test_opts o) {
  kc_requires_valid(t);

  const struct kc__test_rec* rec = kc__test_ctx.rec;

  if (!rec || o.shrinks == 0) {
    return;
  }

  if (rec->used > sizeof(rec->bytes)) {
    printf("  not shrunk: drew more than %zu bytes\n", sizeof(rec->bytes));
    return;
  }

  size_t n = rec->used;

  while (n > 0 && rec->bytes[n - 1] == 0) {
    --n;
  }

  if (n == 0) {
    return; // The zero stream, already the smallest.
  }

  struct kc__test_shrink s
    = { .t = t, .o = o, .want = kc__test_failure(r), .n = n };
  s.b = kc__sys_check(kc_sys_malloc_array(unsigned char, n));
  unsigned char* c = kc__sys_check(kc_sys_malloc_array(unsigned char, n));
  memcpy(s.b, rec->bytes, n);
  kc__test_shrink(&s, c);

  if (s.runs > 0 && (s.n < n || memcmp(s.b, rec->bytes, n))) {
    fflush(stdout);

    if (kc__test_report(kc__test_case(t, 0, s.b, s.n, 0, o))) {
      printf("  shrunk stream passed: is the test deterministic?\n");
    }

    printf("  shrunk from %zu to %zu bytes in %zu runs\n", n, s.n, s.runs);
  }

  kc_sys_free(c);
  kc_sys_free(s.b);
}

// Run test T, as cases while it draws from its stream, returning whether it
// passed.
static bool
kc__test_cases(const struct kc__test* t, struct kc__test_opts o) {
  kc_requires_valid(t);

  size_t k = 0;
  bool drew = true; // Otherwise an ordinary test, which needs only one run.

  for (; kc_loop_invariant(k <= o.cases), drew && k < o.cases; ++k) {
    // Case 0 is the zero stream, so others must not have seed 0.
    uint64_t s = k == 0 ? 0 : kc_hash_u64(o.base + k);

    if (k > 0 && s == 0) {
      s = 1;
    }

    unsigned char z = kc__test_size(k, o.cases);
    struct kc__test_outcome r = kc__test_case(t, k, &z, k > 0, s, o);

    if (!kc__test_report(r)) {
      kc__test_minimize(t, r, o);
      return false;
    }

    drew = r.passed;
  }

  if (o.verbose && drew) {
    printf("PASS %s/%s (%zu cases)\n", t->suite, t->name, k);
  } else if (o.verbose) {
    printf("PASS %s/%s\n", t->suite, t->name);
  }

  return true;
}

// Parse a number into X, returning whether S held one.
static bool
kc__test_num(const char* s, uint64_t* x) {
  kc_requires_valid(s, x);

  char* end;
  errno = 0;
  unsigned long long n = strtoull(s, &end, 0);
  *x = n;
  return s[0] != '-' && end != s && !*end && errno == 0;
}

// Parse hex S into bytes at B, which holds strlen(S) / 2, returning whether
// S was hex.
static bool
kc__test_hex(const char* s, unsigned char* b) {
  kc_requires_valid(s, b);

  size_t n = strlen(s);

  for (size_t i = 0; i < n; ++i) {
    char c = s[i];
    int d = c >= '0' && c <= '9'   ? c - '0'
            : c >= 'a' && c <= 'f' ? c - 'a' + 10
            : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                   : -1;

    if (d < 0) {
      return false;
    }

    b[i / 2] = (unsigned char) (i % 2 ? b[i / 2] | d : d << 4);
  }

  return n % 2 == 0;
}

int
main(int argc, char** argv) {
  struct kc__test_opts o = { .forked = true, .cases = 100, .shrinks = 10000 };
  bool list = false;
  uint64_t seed = 0, cases = o.cases, shrinks = o.shrinks, size = 255;
  unsigned char* stream = nullptr;
  size_t nstream = 0;
  char** pats = argv + 1;
  size_t npats = 0;

  // A plain loop, as options skip their values by advancing i.
  for (int i = 1; i < argc; ++i) {
    const char* a = argv[i];
    bool ok = true, more = i + 1 < argc;

    if (!strcmp(a, "-v")) {
      o.verbose = true;
    } else if (!strcmp(a, "--list")) {
      list = true;
    } else if (!strcmp(a, "--no-fork")) {
      o.forked = false;
    } else if (more && !strcmp(a, "--cases")) {
      ok = kc__test_num(argv[++i], &cases) && cases > 0 && cases <= SIZE_MAX;
    } else if (more && !strcmp(a, "--seed")) {
      ok = kc__test_num(argv[++i], &seed);
      kc__test_ctx.replay = true;
    } else if (more && !strcmp(a, "--size")) {
      ok = kc__test_num(argv[++i], &size) && size <= 255;
    } else if (more && !strcmp(a, "--stream")) {
      const char* h = argv[++i];
      kc_sys_free(stream);
      nstream = strlen(h) / 2;
      stream = kc__sys_check(kc_sys_malloc_array(unsigned char, nstream + 1));
      ok = kc__test_hex(h, stream);
      kc__test_ctx.replay = true;
    } else if (more && !strcmp(a, "--base-seed")) {
      ok = kc__test_num(argv[++i], &o.base);
    } else if (more && !strcmp(a, "--shrinks")) {
      ok = kc__test_num(argv[++i], &shrinks) && shrinks <= SIZE_MAX;
    } else if (a[0] == '-') {
      ok = false;
    } else {
      pats[npats++] = argv[i];
    }

    if (!ok) {
      fprintf(stderr,
              "usage: %s [-v] [--list] [--no-fork] [--cases N] [--seed S]\n"
              "          [--size N] [--stream HEX] [--base-seed S]\n"
              "          [--shrinks N]\n"
              "          [PATTERN...]\n",
              argv[0]);
      return 2;
    }
  }

  o.cases = (size_t) cases;
  o.shrinks = (size_t) shrinks;
  kc__test_ctx.rec = kc__test_rec_new(o.forked);

  size_t count = kc_slist_len(&kc__tests, slist);
  const struct kc__test** tests
    = kc__sys_check(kc_sys_malloc_array(const struct kc__test*, count));
  const struct kc__test** t = tests;
  struct kc__test* e;

  kc_slist_foreach(e, &kc__tests, slist) {
    *t++ = e;
  }

  qsort(tests, count, sizeof(*tests), kc__test_cmp);

  size_t run = 0, failed = 0;

  kc_array_foreach(t, count, tests) {
    if (!kc__test_match(*t, pats, npats)) {
      continue;
    }

    ++run;

    if (list) {
      printf("%s/%s\n", (*t)->suite, (*t)->name);
    } else if (kc__test_ctx.replay) {
      struct kc__test_outcome r
        = stream
            ? kc__test_case(*t, 0, stream, nstream, 0, o)
            : kc__test_case(*t, 0, &(unsigned char) { (unsigned char) size }, 1,
                            seed, o);

      if (!kc__test_report(r)) {
        ++failed;
      } else if (o.verbose) {
        printf("PASS %s/%s\n", (*t)->suite, (*t)->name);
      }
    } else if (!kc__test_cases(*t, o)) {
      ++failed;
    }
  }

  kc_sys_free(tests);
  kc_sys_free(stream);

  if (run == 0) {
    fprintf(stderr, "No tests matched.\n");
    return 1;
  }

  if (!list) {
    printf("%zu passed, %zu failed\n", run - failed, failed);
  }

  return failed ? 1 : 0;
}

#endif // KC_TEST_MAIN

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_TEST)
#define TEST       KC_TEST
#define check      kc_check
#define require    kc_require
#define checkf     kc_checkf
#define requiref   kc_requiref
#define check_eq   kc_check_eq
#define require_eq kc_require_eq
#define check_dies kc_check_dies
#endif
