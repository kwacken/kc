// A pool frees only objects of its type.
#include "kc/pool.h"

struct item {
  int id;
};

POOL_DECL(item_pool, struct item);

void
f(struct item_pool p, struct item* x, int* y) {
#ifdef KC_FAIL
  item_pool_free(p, y);
#else
  IGNORE(y);
  item_pool_free(p, x);
#endif
}
