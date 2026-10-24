// try_ret only propagates an error of the enclosing function's type.
#include "kc/error.h"

ERROR_DECL(e1, (bad));
ERROR_DECL(e2, (bad));

struct e1
g1(void);
struct e2
g2(void);

struct e1
f(void) {
#ifdef KC_FAIL
  try_ret(g2());
#else
  try_ret(g1());
#endif
  return (struct e1){};
}
