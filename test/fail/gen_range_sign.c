// gen_range bounds must not change sign when converted to T.
#include "kc/gen.h"

void
f(void) {
#ifdef KC_FAIL
  unsigned x = gen_range(unsigned, -1, 0);
#else
  unsigned x = gen_range(unsigned, 0, 1);
#endif
  IGNORE(x);
}
