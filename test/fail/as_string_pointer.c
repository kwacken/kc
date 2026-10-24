// as_string_t only accepts arrays, not pointers.
#include "kc/str.h"

string_t
f(void) {
#ifdef KC_FAIL
  const char* p = "abc";
#else
  const char p[] = "abc";
#endif
  return as_string_t(p);
}
