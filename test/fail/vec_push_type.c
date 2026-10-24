// vec_push rejects values not convertible to the element type.
#include "kc/vec.h"

void
f(void) {
  vec_t(int) v = vec_new(typeof(v));
#ifdef KC_FAIL
  vec_push(&v, "one");
#else
  vec_push(&v, 1);
#endif
  vec_destroy(&v);
}
