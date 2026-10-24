// hmap functions only take keys of the declared type.
#include "kc/hmap.h"

HMAP_DECL(int_map, int, int);

void
f(struct int_map* m) {
#ifdef KC_FAIL
  IGNORE(int_map_get(m, as_string_t("one")));
#else
  IGNORE(int_map_get(m, 1));
#endif
}
