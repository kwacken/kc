// Keys cannot be changed in place, which would lose their entries.
#include "kc/hmap.h"

HSET_DECL(int_set, int);

void
f(struct int_set* s) {
  hmap_foreach(auto e, s) {
#ifdef KC_FAIL
    e->key = 2;
#else
    IGNORE(e->key);
#endif
  }
}
