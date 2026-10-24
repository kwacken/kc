#include "kc/bitvec.h"
#include "kc/gen.h"
#include "kc/test.h"

// Bits on either side of a word boundary keep to their words.
TEST(bitvec, word_boundary, r) {
  IGNORE(r);
  struct kc_bitvec b = bitvec_new();
  check_eq(bitvec_len(&b), 0UL);

  range_foreach(size_t i, 0UL, 130UL) {
    bitvec_push(&b, i == 63 || i == 64);
  }

  check(bitvec_get(&b, 63) && bitvec_get(&b, 64));
  check(!bitvec_get(&b, 62) && !bitvec_get(&b, 65) && !bitvec_get(&b, 129));
  check_eq(bitvec_count(&b), 2UL);
  bitvec_flip(&b, 64);
  bitvec_set(&b, 0, true);
  check(!bitvec_get(&b, 64) && bitvec_get(&b, 0));
  check(bitvec_valid(&b));
  bitvec_destroy(&b);
  check(bitvec_valid(&b) && bitvec_len(&b) == 0);
}

// Popping across a word boundary drops the emptied word.
TEST(bitvec, pop, r) {
  IGNORE(r);
  struct kc_bitvec b = bitvec_new();

  for (int i = 0; i < 65; ++i) {
    bitvec_push(&b, true);
  }

  check(bitvec_pop(&b) && bitvec_valid(&b));
  check_eq(bitvec_len(&b), 64UL);
  check(bitvec_pop(&b) && bitvec_valid(&b));
  check_eq(bitvec_count(&b), 63UL);
  bitvec_destroy(&b);
}

// Shrinking clears the dropped bits, so growing again gives zeros.
TEST(bitvec, resize, r) {
  IGNORE(r);
  struct kc_bitvec b = bitvec_new();
  bitvec_resize(&b, 100);
  check_eq(bitvec_count(&b), 0UL);

  range_foreach(size_t i, 0UL, 100UL) {
    bitvec_set(&b, i, true);
  }

  bitvec_resize(&b, 70);
  check(bitvec_valid(&b) && bitvec_count(&b) == 70);
  bitvec_resize(&b, 100);
  check(bitvec_valid(&b) && bitvec_count(&b) == 70 && !bitvec_get(&b, 70));
  bitvec_resize(&b, 64);
  check(bitvec_valid(&b) && bitvec_count(&b) == 64);
  bitvec_clear(&b);
  check(bitvec_valid(&b) && bitvec_len(&b) == 0);
  bitvec_destroy(&b);
}

// The invariant finds words not matching the length, and set bits past it.
TEST(bitvec, valid, r) {
  IGNORE(r);
  check(!bitvec_valid(nullptr));
  struct kc_bitvec b = bitvec_new();

  for (int i = 0; i < 10; ++i) {
    bitvec_push(&b, true);
  }

  check(bitvec_valid(&b));
  vec_raw(&b.words)[0] |= (uint64_t) 1 << 40;
  check(!bitvec_valid(&b));
  vec_raw(&b.words)[0] &= ~((uint64_t) 1 << 40);
  b.len = 70;
  check(!bitvec_valid(&b));
  b.len = 10;
  check(bitvec_valid(&b));
  bitvec_destroy(&b);
}

TEST(bitvec, contracts, r) {
  IGNORE(r);
#ifndef NDEBUG
  struct kc_bitvec b = bitvec_new();
  bitvec_push(&b, true);
  check_dies(IGNORE(bitvec_get(&b, 1)));
  check_dies(bitvec_set(&b, 1, true));
  check_dies(IGNORE(bitvec_get(nullptr, 0)));
  IGNORE(bitvec_pop(&b));
  check_dies(IGNORE(bitvec_pop(&b)));
  bitvec_push(&b, true);
  check_dies(bitvec_foreach(size_t i, &b) bitvec_push(&b, i % 2));
  bitvec_destroy(&b);
#endif
}

////////////////////////////////////////////////////////////////////////////////
// Model

// Random operations agree with an array of bools, and so do count, eq and
// iteration.
TEST(bitvec, model, r) {
  IGNORE(r);
  enum { MAX = 400 };
  bool m[MAX];
  size_t n = 0, steps = gen_size(500);
  struct kc_bitvec b = bitvec_new();

  for (size_t k = 0; k < steps; ++k) {
    switch (gen_range(int, 0, 6)) {
    case 0:
      if (n < MAX) {
        m[n] = gen_bool();
        bitvec_push(&b, m[n++]);
      }

      break;
    case 1:
      if (n > 0) {
        require_eq(bitvec_pop(&b), m[--n]);
      }

      break;
    case 2:
    case 3:
      if (n > 0) {
        size_t i = gen_range(size_t, 0, n - 1);
        m[i] = gen_bool();
        bitvec_set(&b, i, m[i]);
      }

      break;
    case 4:
      if (n > 0) {
        size_t i = gen_range(size_t, 0, n - 1);
        m[i] = !m[i];
        bitvec_flip(&b, i);
      }

      break;
    case 5: {
      size_t z = gen_size(MAX);

      range_foreach(size_t i, n, z) {
        m[i] = false;
      }

      n = z;
      bitvec_resize(&b, z);
      break;
    }
    case 6: bitvec_reserve(&b, gen_size(2 * MAX)); break;
    }

    require(bitvec_valid(&b));
    require_eq(bitvec_len(&b), n);
  }

  size_t c = 0;

  range_foreach(size_t i, 0UL, n) {
    require_eq(bitvec_get(&b, i), m[i]);
    c += m[i];
  }

  check_eq(bitvec_count(&b), c);

  // Iteration gives exactly the set bits, in order.
  size_t next = 0, visits = 0;

  bitvec_foreach(size_t i, &b) {
    require(i < n && m[i]);

    range_foreach(size_t j, next, i) {
      require(!m[j]);
    }

    next = i + 1;
    ++visits;
  }

  check_eq(visits, c);

  // A copy built bit by bit is equal; one bit different is not.
  struct kc_bitvec d = bitvec_new();

  range_foreach(size_t i, 0UL, n) {
    bitvec_push(&d, m[i]);
  }

  check(bitvec_eq(&b, &d));

  if (n > 0) {
    bitvec_flip(&d, gen_range(size_t, 0, n - 1));
    check(!bitvec_eq(&b, &d));
  }

  bitvec_push(&d, false);
  check(!bitvec_eq(&b, &d));
  bitvec_destroy(&d);
  bitvec_destroy(&b);
}
