// Payloads must match the variant's type.
#include "kc/sum.h"

SUM_DECL(num, (none), (some, int) );

struct num
f(void) {
#ifdef KC_FAIL
  return sum_new(struct num, some, "one");
#else
  return sum_new(struct num, some, 1);
#endif
}
