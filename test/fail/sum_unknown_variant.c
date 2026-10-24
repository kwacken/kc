// Variants are checked against the sum's declaration.
#include "kc/sum.h"

SUM_DECL(abc, (a), (b));
SUM_DECL(xyz, (x), (y));

bool
f(struct abc v) {
#ifdef KC_FAIL
  return sum_is(&v, x);
#else
  return sum_is(&v, b);
#endif
}
