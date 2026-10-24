// gen requires an integer type.
#include "kc/gen.h"

void
f(void) {
#ifdef KC_FAIL
  float x = gen(float);
#else
  int x = gen(int);
#endif
  IGNORE(x);
}
