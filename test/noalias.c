////////////////////////////////////////////////////////////////////////////////
//
// noalias.c - Check that every header compiles without aliases.
//
////////////////////////////////////////////////////////////////////////////////

#define KC_NO_ALIAS
#include "kc/kc.h"
#include "kc/test.h"

KC_HSET_DECL(kc__noalias_set, int);

KC_SUM_DECL(kc__noalias_sum, (a), (b, int) );

#if defined(vec_push) || defined(region_t) || defined(max) || defined(sum_new) \
  || defined(HMAP_DECL) || defined(hmap_foreach) || defined(hash_u64)
#error "KC_NO_ALIAS did not disable aliases."
#endif

[[maybe_unused]] static size_t
kc__noalias_use(void) {
  kc_region_t r = kc_r_create();
  kc_vec_t(int)* v = kc_vec_r_new(r, typeof(*v));
  kc_vec_push(v, 1);
  struct kc__noalias_set s = kc__noalias_set_new();
  kc__noalias_set_destroy(&s);
  struct kc__noalias_sum x = kc_sum_new(struct kc__noalias_sum, b, 1);
  size_t n = kc_vec_len(v) + kc_sum_tag(&x, b);
  kc_r_destroy(r);
  return n;
}
