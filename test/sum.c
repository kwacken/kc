#include "kc/test.h"
#include "kc/sum.h"

SUM_DECL(shape, (circle, double), (rect, struct { double w, h; }), (empty));

// Shares variant names with shape.
SUM_DECL(result, (ok), (circle, int) );

// Variant names which are also kc aliases.
SUM_DECL(aliased, (new), (max, int) );

static double
area(struct shape s) {
  switch (s.tag) {
  case sum_tag(&s, circle): return 3 * s.circle * s.circle;
  case sum_tag(&s, rect): return s.rect.w * s.rect.h;
  case sum_tag(&s, empty): return 0;
  }

  UNREACHABLE;
}

TEST(sum, new, r) {
  IGNORE(r);
  struct shape s = sum_new(struct shape, rect, .w = 2, .h = 3);
  check_eq(area(s), 6.0);
  check_eq(area(sum_new(struct shape, circle, 1)), 3.0);
  check_eq(area(sum_new(struct shape, empty)), 0.0);
}

TEST(sum, tags, r) {
  IGNORE(r);
  struct shape s = {};
  check_eq(sum_tag(&s, circle), 0UL);
  check_eq(sum_tag(&s, rect), 1UL);
  check_eq(sum_tag(&s, empty), 2UL);

  struct result x = {};
  check_eq(sum_tag(&x, circle), 1UL);
}

TEST(sum, zero_is_first, r) {
  IGNORE(r);
  struct result x = {};
  check(sum_is(&x, ok));
  check(!sum_is(&x, circle));
}

TEST(sum, set_get, r) {
  IGNORE(r);
  struct shape s = {};
  sum_set(&s, rect, .w = 1, .h = 4);
  require(sum_is(&s, rect));
  check_eq(sum_get(&s, rect)->h, 4.0);
  sum_set(&s, empty);
  check(sum_is(&s, empty));
#ifndef NDEBUG
  check_dies(IGNORE(sum_get(&s, circle)));
#endif
}

TEST(sum, aliased_names, r) {
  IGNORE(r);
  struct aliased a = sum_new(struct aliased, max, 3);
  require(sum_is(&a, max));
  check_eq(*sum_get(&a, max), 3);
  check(sum_is(&(struct aliased){}, new));
}

// Markers take no space by default.
static_assert(sizeof(struct result) == sizeof(int) * 2);
SUM_DECL(flag, (off), (on));
static_assert(sizeof(struct flag) == 1);

static int
inc(int x) {
  return x + 1;
}

// Regression: payloads whose declarators wrap the name did not compile.
SUM_DECL(blob, (none), (buf, char[8]), (fn, int (*)(int)));

TEST(sum, declarator_payloads, r) {
  IGNORE(r);
  struct blob b = sum_new(struct blob, fn, inc);
  require(sum_is(&b, fn));
  check_eq(b.fn(1), 2);

  sum_set(&b, buf);
  memcpy(b.buf, "abc", 4);
  check_eq(sum_get(&b, buf)[0][1], 'b');
  check_eq(sizeof(b.buf), 8UL);
}

TEST(sum, valid, r) {
  IGNORE(r);
  struct shape s = {};
  check(sum_valid(&s));
  s = sum_new(struct shape, empty);
  check(sum_valid(&s));

  // Corrupt: a tag past the three variants.
  s.tag = (typeof(s.tag)) 3;
  check(!sum_valid(&s));
#ifndef NDEBUG
  check_dies(IGNORE(sum_is(&s, empty)));
#endif
}
