#include "kc/test.h"
#include "kc/error.h"

ERROR_DECL(perr, (eof), (bad, char) );
RESULT_DECL(pint, int, (overflow), (empty));

static struct pint
digit(char c) {
  if (c == '\0') {
    return sum_new(struct pint, empty);
  }

  if (c < '0' || c > '9') {
    return sum_new(struct pint, overflow);
  }

  return sum_new(struct pint, ok, c - '0');
}

static struct pint
sum2(const char* s) {
  int a = try_ret(digit(s[0])).ok;
  int b = try_ret(digit(s[1])).ok;
  return sum_new(struct pint, ok, a + b);
}

TEST(error, zero_is_ok, r) {
  IGNORE(r);
  struct perr e = {};
  check(!is_error(&e));
  check(sum_is(&e, ok));
  e = sum_new(struct perr, bad, 'x');
  check(is_error(&e));
}

TEST(error, try_ret, r) {
  IGNORE(r);
  struct pint x = sum2("34");
  require(!is_error(&x));
  check_eq(x.ok, 7);
  struct pint bad = sum2("3x"), none = sum2("");
  check(sum_is(&bad, overflow));
  check(sum_is(&none, empty));
}

static int cleaned;

static struct pint
with_cleanup(const char* s) {
  struct pint e;
  try_jmp(&e, cleanup, digit(s[0]));
  try_jmp(&e, cleanup, digit(s[1]));
cleanup:
  ++cleaned;
  return e;
}

TEST(error, try_jmp, r) {
  IGNORE(r);
  cleaned = 0;
  struct pint good = with_cleanup("12"), bad = with_cleanup("1x");
  check(!is_error(&good));
  check(is_error(&bad));
  check_eq(cleaned, 2);
}

////////////////////////////////////////////////////////////////////////////////

struct walk {
  int visited;
  int fail_at;
};

static void
walk_rec(catch_t(perr)* h, struct walk* w, int depth) {
  ++w->visited;

  if (depth == w->fail_at) {
    throw(h, bad, (char) ('0' + depth));
  }

  if (depth < 10) {
    walk_rec(h, w, depth + 1);
  }
}

static void
walk_body(catch_t(perr)* h, void* ctx) {
  walk_rec(h, ctx, 0);
}

TEST(error, throw, r) {
  IGNORE(r);
  struct walk w = { .fail_at = 7 };
  struct perr e = try(perr, walk_body, &w);
  require(sum_is(&e, bad));
  check_eq(e.bad, '7');

  // State in CTX survives the jump, at any optimization level.
  check_eq(w.visited, 8);
}

TEST(error, no_throw, r) {
  IGNORE(r);
  struct walk w = { .fail_at = -1 };
  struct perr e = try(perr, walk_body, &w);
  check(!is_error(&e));
  check_eq(w.visited, 11);
}

static void
rethrow_body(catch_t(pint)* h, void* ctx) {
  int* out = ctx;
  *out = try_throw(h, digit('4')).ok;
  *out += try_throw(h, digit('x')).ok;
  *out = -1;
}

TEST(error, try_throw, r) {
  IGNORE(r);
  int out = 0;
  struct pint e = try(pint, rethrow_body, &out);
  check(sum_is(&e, overflow));
  check_eq(out, 4);
}
