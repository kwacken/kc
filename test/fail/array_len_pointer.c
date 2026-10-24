// array_len only accepts arrays, not pointers.
#include "kc/prelude.h"

size_t
f(int* xs) {
#ifdef KC_FAIL
  return array_len(xs);
#else
  IGNORE(xs);
  int ys[4];
  return array_len(ys);
#endif
}
