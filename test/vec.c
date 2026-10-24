#include "kc/gen.h"
#include "kc/test.h"
#include "kc/vec.h"

VEC_DECL(int_vec, int);

TEST(vec, push, r) {
  IGNORE(r);
  struct int_vec v = vec_new(struct int_vec);

  int i;

  range_foreach(i, 0, 1000) {
    vec_push(&v, i);
  }

  check_eq(vec_len(&v), 1000UL);

  int* x;
  i = 0;

  vec_foreach(x, &v) {
    require_eq(*x, i);
    ++i;
  }

  vec_destroy(&v);
}

// Regression: VEC was evaluated twice.
TEST(vec, push_single_eval, r) {
  IGNORE(r);
  struct int_vec vs[2] = { vec_new(struct int_vec), vec_new(struct int_vec) };
  size_t i = 0;
  vec_push(&vs[i++], 7);
  check_eq(i, 1UL);
  check_eq(vec_len(&vs[0]), 1UL);
  check_eq(vec_len(&vs[1]), 0UL);
  vec_destroy(&vs[0]);
  vec_destroy(&vs[1]);
}

TEST(vec, pop, r) {
  IGNORE(r);
  struct int_vec v = vec_new(struct int_vec);
  vec_push(&v, 1);
  vec_push(&v, 2);
  check_eq(vec_pop(&v), 2);
  check_eq(vec_pop(&v), 1);
#ifndef NDEBUG
  check_dies(IGNORE(vec_pop(&v)));
#endif
  vec_destroy(&v);
}

// Regression: destroy left a dangling pointer, so a second destroy was a
// double free.
TEST(vec, destroy_twice, r) {
  IGNORE(r);
  struct int_vec v = vec_new(struct int_vec);
  vec_push(&v, 1);
  vec_destroy(&v);
  vec_destroy(&v);
  check_eq(vec_len(&v), 0UL);
  check_eq(vec_raw(&v), nullptr);
}

// Regression: CAP kept its own type, so an int compared against size_t.
TEST(vec, reserve, r) {
  IGNORE(r);
  struct int_vec v = vec_new(struct int_vec);
  vec_reserve(&v, 100);
  check(vec_cap(&v) >= 100UL);
  vec_destroy(&v);
}

TEST(vec, region, r) {
  struct int_vec* v = vec_r_new(r, struct int_vec);
  int i;

  range_foreach(i, 0, 100) {
    vec_push(v, i);
  }

  check_eq(vec_len(v), 100UL);
}

TEST(vec, out_of_memory, r) {
  IGNORE(r);
  struct int_vec v = vec_new(struct int_vec);
  check_dies(vec_reserve(&v, (size_t) 1 << 50));
  vec_destroy(&v);
}

// Regression: growth added 1.6x the capacity (2.6x total) via a double.
TEST(vec, growth, r) {
  IGNORE(r);
  struct int_vec v = vec_new_w_cap(struct int_vec, 0);
  vec_push(&v, 0);
  check_eq(vec_cap(&v), 8UL);
  int i;

  range_foreach(i, 1, 17) {
    vec_push(&v, i);
  }

  check_eq(vec_cap(&v), 32UL);
  vec_destroy(&v);
}

// Regression: PTR into the vec dangled once the push grew it (reads freed
// memory; caught by make test-valgrind).
TEST(vec, push_ref_self, r) {
  IGNORE(r);
  struct int_vec v = vec_new_w_cap(struct int_vec, 1);
  vec_push(&v, 42);
  require_eq(vec_cap(&v), 1UL);
  vec_push_ref(&v, &vec_get(&v, 0));
  require_eq(vec_len(&v), 2UL);
  check_eq(vec_get(&v, 1), 42);
  vec_destroy(&v);
}

TEST(vec, foreach_declare, r) {
  IGNORE(r);
  struct int_vec v = vec_new(struct int_vec);

  range_foreach(int i, 0, 4) {
    vec_push(&v, i);
  }

  int sum = 0;

  vec_foreach(auto x, &v) {
    sum += *x;
  }

  vec_idx_foreach_rev(int* x, size_t i, &v) {
    check_eq(*x, (int) i);
  }

  check_eq(sum, 6);
  vec_destroy(&v);
}

#if KC_MEM_ANNOTATE
// Elements past the length are inaccessible, even within the capacity.
TEST(vec, annotate, r) {
  IGNORE(r);
  struct int_vec v = vec_new(struct int_vec);
  vec_push(&v, 1);
  vec_push(&v, 2);
  vec_push(&v, 3);
  volatile int* p = vec_raw(&v);
  check(vec_cap(&v) > 3);
  check_dies(IGNORE(p[3]));

  IGNORE(vec_pop(&v));
  check_dies(IGNORE(p[2]));
  check_eq(p[1], 2);

  // Growing keeps the annotation.
  vec_reserve(&v, 100);
  p = vec_raw(&v);
  check_eq(p[1], 2);
  check_dies(IGNORE(p[2]));

  vec_clear(&v);
  check_dies(IGNORE(p[0]));
  vec_push(&v, 4);
  check_eq(p[0], 4);
  vec_destroy(&v);
}
#endif

// Indexing is bounds-checked in debug.
TEST(vec, get_bounds, r) {
  IGNORE(r);
  struct int_vec v = vec_new(struct int_vec);
  vec_push(&v, 1);
  check_eq(vec_get(&v, 0), 1);
  vec_get(&v, 0) = 2;
  check_eq(*vec_back(&v), 2);
#ifndef NDEBUG
  check_dies(IGNORE(vec_get(&v, 1)));
  check_dies(IGNORE(vec_get(&v, -1)));
  vec_clear(&v);
  check_dies(IGNORE(vec_back(&v)));
#endif
  vec_destroy(&v);
}

TEST(vec, valid, r) {
  IGNORE(r);
  struct int_vec v = {};
  check(vec_valid(&v));
  v = vec_new(struct int_vec);
  vec_push(&v, 1);
  check(vec_valid(&v));

  // Corrupt: capacity below the length.
  size_t cap = vec_cap(&v);
  vec_cap(&v) = 0;
  check(!vec_valid(&v));
#ifndef NDEBUG
  check_dies(vec_push(&v, 2));
  check_dies(IGNORE(vec_get(&v, 0)));
#endif
  vec_cap(&v) = cap;
  vec_destroy(&v);
}

// Random operations agree with an array model.
TEST(vec, model, r) {
  IGNORE(r);
  struct int_vec v = vec_new_w_cap(struct int_vec, gen_size(16));
  int m[200];
  size_t n = 0, steps = gen_size(kc_array_len(m));

  for (size_t k = 0; k < steps; ++k) {
    switch (gen_range(int, 0, 7)) {
    case 0:
    case 1:
    case 2:
    case 3:
      m[n] = gen(int);
      vec_push(&v, m[n++]);
      break;
    case 4:
    case 5:
      if (n > 0) {
        require_eq(vec_pop(&v), m[--n]);
      }

      break;
    case 6:
      vec_clear(&v);
      n = 0;
      break;
    case 7: vec_reserve(&v, gen_size(300)); break;
    }

    require(vec_valid(&v));
    require_eq(vec_len(&v), n);

    range_foreach(size_t j, 0UL, n) {
      require_eq(vec_get(&v, j), m[j]);
    }
  }

  vec_destroy(&v);
}
