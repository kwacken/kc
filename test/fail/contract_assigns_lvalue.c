// assigns only accepts lvalues.
#include "kc/prelude.h"

int
f(int* p, int x) {
#ifdef KC_FAIL
  assigns(*p, x + 1);
#else
  assigns(*p, x);
#endif
  *p = x;
  return x;
}
