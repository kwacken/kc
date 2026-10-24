// string_t is not implicitly created from a C string.
#include "kc/str.h"

bool
f(string_t s) {
#ifdef KC_FAIL
  return string_eq(s, "abc");
#else
  return string_eq(s, as_string_t("abc"));
#endif
}
