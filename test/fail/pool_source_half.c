// A block source is defined whole: its allocation and its free together.
#ifdef KC_FAIL
#define KC_POOL_BLOCK_ALLOC(B) aligned_alloc((B), (B))
#endif

#include "kc/pool.h"
