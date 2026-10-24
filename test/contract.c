#include "kc/iter.h"
#include "kc/list.h"
#include "kc/sum.h"
#include "kc/test.h"
#include "kc/vec.h"

[[gnu::noinline]] static int
unreachable_if(int x) {
  if (x) {
    UNREACHABLE;
  }

  return 1;
}

[[gnu::noinline]] static int
incomplete_if(int x) {
  if (x) {
    INCOMPLETE;
  }

  return 1;
}

// Regression: both expanded to two statements, so `if (x) M;` ran the second
// unconditionally.
TEST(contract, single_statement, r) {
  IGNORE(r);
  check_eq(unreachable_if(0), 1);
  check_eq(incomplete_if(0), 1);
  check_dies(IGNORE(incomplete_if(1)));
#ifndef NDEBUG
  check_dies(IGNORE(unreachable_if(1)));
#endif
}

TEST(contract, panic, r) {
  IGNORE(r);
  check_dies(panicf("always %s", "fatal"));
}

TEST(contract, assume, r) {
  IGNORE(r);
  int x = 3;
  assume(x == 3);
#ifndef NDEBUG
  check_dies(assume(x == 4));
#endif
}

// With NDEBUG, the condition is not evaluated.
TEST(contract, assert_ndebug, r) {
  IGNORE(r);
  int n = 0;
  assertf(++n == 1, "Evaluated once");
#ifdef NDEBUG
  check_eq(n, 0);
#else
  check_eq(n, 1);
#endif
}

[[gnu::noinline]] static int
half(int x) {
  requires(x % 2 == 0);
  assigns();
  ensures(kc_result * 2 == x);
  return x / 2;
}

TEST(contract, requires, r) {
  IGNORE(r);
  check_eq(half(4), 2);
#ifndef NDEBUG
  check_dies(IGNORE(half(3)));
#endif
}

// Sum the first N of XS, with the invariant that I stays within N + LIMIT.
static int
sum_upto(const int* xs, size_t n, size_t limit) {
  requires_valid_n(xs, n);
  int s = 0;
  size_t i = 0;

  while (loop_invariant(i <= limit), i < n) {
    s += xs[i++];
  }

  return s;
}

TEST(contract, loop_invariant, r) {
  IGNORE(r);
  int xs[] = { 1, 2, 3 };
  check_eq(sum_upto(xs, 3, 3), 6);
#ifndef NDEBUG
  // Fails only on the final test of the condition, when i == 3.
  check_dies(IGNORE(sum_upto(xs, 3, 2)));
  check_dies(IGNORE(sum_upto(NULL, 3, 3)));
#endif
}

// Every pointer given to requires_valid is checked.
static void
both(const int* a, const int* b) {
  requires_valid(a, b);
}

TEST(contract, requires_valid_each, r) {
  IGNORE(r);
  int x = 0;
  both(&x, &x);
#ifndef NDEBUG
  check_dies(both(nullptr, &x));
  check_dies(both(&x, nullptr));
#endif
}

// Validity predicates report a null pointer as invalid, rather than reading
// through it, so operations requiring them fail with a message.
VEC_DECL(int_vec, int);
PARRAY_DECL(int_parray, int);
PTR_ITER_DECL(int_iter, int);
SUM_DECL(either, (left, int), (right));
SLIST_DECL(node_list, struct node);

struct node {
  slist_field_t(struct node) next;
};

TEST(contract, valid_null, r) {
  IGNORE(r);
  check(!vec_valid((struct int_vec*) nullptr));
  check(!parray_valid((struct int_parray*) nullptr));
  check(!ptr_iter_valid((struct int_iter*) nullptr));
  check(!sum_valid((struct either*) nullptr));
  check(!slist_valid((struct node_list*) nullptr, next));
#ifndef NDEBUG
  struct node n;
  check_dies(vec_push((struct int_vec*) nullptr, 1));
  check_dies(slist_insert((struct node_list*) nullptr, &n, next));
#endif
}
