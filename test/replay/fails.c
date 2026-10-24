////////////////////////////////////////////////////////////////////////////////
//
// fails.c - Properties that fail in some case, for make test-replay.
//
////////////////////////////////////////////////////////////////////////////////

#include <stdlib.h>

#include "kc/gen.h"
#include "kc/test.h"

TEST(replay, check, r) {
  IGNORE(r);
  check(gen_range(int, 0, 1000) < 900);
}

// Fails only once sizes have grown.
TEST(replay, size, r) {
  IGNORE(r);
  check(gen_size(1000) < 500);
}

#ifndef KC_TEST_NO_FORK
// Without fork, a crash ends the runner before it can report.
TEST(replay, crash, r) {
  IGNORE(r);

  if (gen_range(int, 0, 1000) >= 900) {
    abort();
  }
}
#endif
