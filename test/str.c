#include "kc/test.h"
#include "kc/str.h"
#include "kc/region.h"

TEST(str, literal, r) {
  IGNORE(r);
  string_t s = as_string_t("hello");
  check_eq(string_len(s), 5UL);
  check_eq(parray_len(&s), 5UL);
  check_eq(s, string("hello world", 5));
  check(!string_eq(s, as_string_t("help!")));
}

TEST(str, foreach, r) {
  IGNORE(r);
  string_t s = as_string_t("abc");
  const char* c;
  size_t i = 0;

  string_foreach(c, &s) {
    check_eq(*c, "abc"[i++]);
  }

  check_eq(i, 3UL);
}

TEST(str, region_copy, r) {
  char buf[] = "mutable";
  string_t s = r_malloc_string(r, string(buf, 7));
  buf[0] = 'X';
  check_eq(s, as_string_t("mutable"));
}

// Regression: copying an empty string passed its null pointer to memcpy.
TEST(str, region_copy_empty, r) {
  string_t s = r_malloc_string(r, KC_NULL_STRING);
  check_eq(string_len(s), 0UL);
  check_eq(s, as_string_t(""));
}

TEST(parray, region, r) {
  parray_t(int) xs;
  r_malloc_parray(r, &xs, 4);
  require_eq(parray_len(&xs), 4UL);

  int* x;
  size_t i;

  parray_idx_foreach(x, i, &xs) {
    *x = (int) i;
  }

  check_eq(parray_get(&xs, 3), 3);

  ptr_iter_t(int) it;
  parray_ptr_iter(&xs, &it);
  check_eq(ptr_iter_len(&it), 4UL);
}

// Regression: string_eq was marked const although it reads through pointers,
// allowing calls to be merged across writes.
TEST(str, eq_reads_memory, r) {
  IGNORE(r);
  char buf[] = "abc";
  string_t s = string(buf, 3);
  string_t lit = as_string_t("abc");
  bool before = string_eq(s, lit);
  buf[0] = 'x';
  bool after = string_eq(s, lit);
  check(before);
  check(!after);
}

// Regression: comparing empty strings passed NULL to memcmp.
TEST(str, eq_empty, r) {
  IGNORE(r);
  check(string_eq(NULL_STRING, NULL_STRING));
  check(string_eq(NULL_STRING, as_string_t("")));
  check(!string_eq(NULL_STRING, as_string_t("a")));
}

TEST(parray, preconditions, r) {
  IGNORE(r);
  int xs[2] = { 1, 2 };
  parray_t(int) p;
  parray_init(&p, xs, 2);
  check_eq(parray_get(&p, 1), 2);
  parray_init(&p, NULL, 0);
#ifndef NDEBUG
  parray_init(&p, xs, 2);
  check_dies(IGNORE(parray_get(&p, 2)));
  check_dies(parray_init(&p, (int*) NULL, 1));
#endif
}

TEST(parray, valid, r) {
  IGNORE(r);
  int xs[1] = { 1 };
  parray_t(int) p = parray_null;
  check(parray_valid(&p));
  parray_init(&p, xs, 1);
  check(parray_valid(&p));
  p.val = NULL;
  check(!parray_valid(&p));
#ifndef NDEBUG
  check_dies(IGNORE(parray_get(&p, 0)));
#endif
}

TEST(string, valid, r) {
  IGNORE(r);
  check(string_valid(NULL_STRING));
  check(string_valid(string("ab", 2)));
  string_t s = { .val = NULL, .len = 2 };
  check(!string_valid(s));
#ifndef NDEBUG
  check_dies(IGNORE(string_eq(s, s)));
#endif
}
