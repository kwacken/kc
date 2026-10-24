#include "kc/test.h"

// Regression: the text of a condition was part of the format string, so a %
// in it was a conversion (rejected by -Wformat).
TEST(runner, percent_in_condition, r) {
  IGNORE(r);
  int x = 7;
  check(x % 4 == 3);
  require(x % 2 == 1);
  checkf(x % 4 == 3, "x = %d", x);
  requiref(x % 2 == 1, "x = %d", x);
}
