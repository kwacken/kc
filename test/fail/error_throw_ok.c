// ok cannot be thrown.
#include "kc/error.h"

ERROR_DECL(e, (bad));

void
f(catch_t(e)* h) {
#ifdef KC_FAIL
  throw(h, ok);
#else
  throw(h, bad);
#endif
}
