// A key type without a default hash and equality must give both.
#include "kc/hmap.h"

struct point {
  int x, y;
};

static uint64_t
point_hash(const struct point* p) {
  return hash_u64((uint64_t) p->x);
}

static bool
point_eq(const struct point* a, const struct point* b) {
  return a->x == b->x && a->y == b->y;
}

#ifdef KC_FAIL
HMAP_DECL(point_map, struct point, int);
#else
HMAP_DECL(point_map, struct point, int, point_hash, point_eq);
#endif
