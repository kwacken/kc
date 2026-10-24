// Allocations are aligned and disjoint, and destroy frees everything.
#include "kc/region.h"

unsigned
nondet_uint(void);

int
main(void) {
  region_t r = r_create();
  size_t a = nondet_uint(), b = nondet_uint();
  assume(a >= 1 && a <= 64 && b >= 1 && b <= 64);
  char* p = r_malloc_bytes(r, a);
  char* q = r_malloc_bytes(r, b);
  assertf((uintptr_t) p % alignof(max_align_t) == 0, "Aligned");
  assertf(p + a <= q || q + b <= p, "Disjoint");
#ifdef KC_FAIL
  // The count is unbounded, so its size can overflow and panic.
  IGNORE(r_malloc_array(r, int, nondet_uint() * (size_t) 1 << 62));
#endif
  r_destroy(r);
  return 0;
}
