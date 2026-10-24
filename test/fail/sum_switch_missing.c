// A switch over a sum must handle every variant.
#include "kc/sum.h"

SUM_DECL(abc, (a), (b), (c));

int
f(struct abc x) {
  switch (x.tag) {
  case sum_tag(&x, a): return 1;
  case sum_tag(&x, b): return 2;
#ifndef KC_FAIL
  case sum_tag(&x, c): return 3;
#endif
  }

  return 0;
}
