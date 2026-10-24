// try checks the body's signature against the error type.
#include "kc/error.h"

ERROR_DECL(e1, (bad));
ERROR_DECL(e2, (bad));

static void
body1(catch_t(e1)* h, void* ctx) {
  IGNORE(h);
  IGNORE(ctx);
}

struct e1
f(void) {
#ifdef KC_FAIL
  return try(e2, body1, nullptr);
#else
  return try(e1, body1, nullptr);
#endif
}
