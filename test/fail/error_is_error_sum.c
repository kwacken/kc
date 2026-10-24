// is_error only applies to errors, which have an ok variant.
#include "kc/error.h"

SUM_DECL(shape, (circle), (square));
ERROR_DECL(e, (bad));

bool
f(struct shape s, struct e x) {
#ifdef KC_FAIL
  return is_error(&s);
#else
  IGNORE(s);
  return is_error(&x);
#endif
}
