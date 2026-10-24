// A sum holds the variant it was set to.
#include "kc/sum.h"

SUM_DECL(shape, (circle, double), (rect, struct { double w, h; }), (empty));

bool
nondet_bool(void);

int
main(void) {
  struct shape s = nondet_bool() ? sum_new(struct shape, circle, 1.0)
                                 : sum_new(struct shape, rect, .w = 2, .h = 3);

  if (sum_is(&s, rect)) {
    assertf(sum_get(&s, rect)->w == 2, "Payload");
  }
#ifdef KC_FAIL
  // s may be a circle.
  IGNORE(sum_get(&s, rect));
#endif
  return 0;
}
