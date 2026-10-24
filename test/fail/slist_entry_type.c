// An slist only accepts entries of its declared type.
#include "kc/list.h"

struct a {
  slist_field_t(struct a) next;
};

struct b {
  slist_field_t(struct b) next;
};

SLIST_DECL(a_list, struct a);

void
f(struct a_list* l, struct a* x, struct b* y) {
  IGNORE(x);
  IGNORE(y);
#ifdef KC_FAIL
  slist_insert(l, y, next);
#else
  slist_insert(l, x, next);
#endif
}
