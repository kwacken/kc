// Regression: a map declared in two compilation units caused multiple
// definitions at link time (test/hmap.c declares int_map too).
#include "kc/hmap.h"
#include "kc/test.h"

HMAP_DECL(int_map, int, int);

TEST(hmap, second_unit, r) {
  IGNORE(r);
  struct int_map m = int_map_new();
  IGNORE(int_map_set(&m, 1, 2));
  require(int_map_get(&m, 1) != nullptr);
  check_eq(*int_map_get(&m, 1), 2);
  int_map_destroy(&m);
}
