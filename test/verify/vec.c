// Pushed values pop back in reverse order, and destroy frees everything.
#include "kc/vec.h"

VEC_DECL(int_vec, int);

unsigned
nondet_uint(void);

int
main(void) {
  unsigned n = nondet_uint();
  assume(n <= 4);
  struct int_vec v = vec_new(struct int_vec);
  range_foreach(unsigned i, 0u, n)
    vec_push(&v, (int) i);
  assertf(vec_len(&v) == n, "Length after push");
  range_foreach_rev(unsigned i, 0u, n) {
    assertf(vec_pop(&v) == (int) i, "Pop order");
  }
#ifdef KC_FAIL
  // Pops one more than was pushed.
  IGNORE(vec_pop(&v));
#endif
  vec_destroy(&v);
  return 0;
}
