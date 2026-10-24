// vec_len is not assignable: the length changes only through vec operations.
#include "kc/vec.h"

VEC_DECL(int_vec, int);

void
f(struct int_vec* v) {
#ifdef KC_FAIL
  vec_len(v) = 0;
#else
  vec_clear(v);
#endif
}
