// Pools from a block source of this file, counting its blocks; a pool made
// here keeps it when another file grows or destroys it (test/pool.c).
#include <stdlib.h>
#include <string.h>

#include "kc/gen.h"
#include "kc/test.h"

// Blocks of the source out, and got in all.
size_t pool_source_out, pool_source_got;

static void*
source_get(size_t b) {
  ++pool_source_out;
  ++pool_source_got;
  return aligned_alloc(b, b);
}

// The block comes back whole, so a source may reuse it (sanitizers find a
// part still poisoned).
static void
source_put(void* p, size_t b) {
  memset(p, 0, b);
  --pool_source_out;
  free(p);
}

#define KC_POOL_BLOCK_ALLOC(B)   source_get(B)
#define KC_POOL_BLOCK_FREE(P, B) source_put((P), (B))

#include "kc/pool.h"

// A core pool from this file's source, for test/pool.c.
struct kc__pool*
pool_source_new(size_t size, size_t align) {
  return kc__pool_new(size, align, nullptr);
}

struct counted {
  uint64_t a, b;
};

POOL_DECL(counted_pool, struct counted);

// Every block comes from the source and goes back to it.
TEST(pool, source, r) {
  IGNORE(r);
  size_t out = pool_source_out;
  struct counted_pool p = counted_pool_new();
  size_t n = gen_size(5000);

  // One more, so the array is not empty.
  struct counted** xs = kc__sys_check(sys_malloc_array(struct counted*, n + 1));

  require_eq(pool_source_out - out, vec_len(&p.core->blocks));

  range_foreach(size_t i, 0UL, n) {
    xs[i] = counted_pool_alloc(p);
    require_eq(pool_source_out - out, vec_len(&p.core->blocks));
  }

  range_foreach(size_t i, 0UL, n) {
    counted_pool_free(p, xs[n - 1 - i]);
    require_eq(pool_source_out - out, vec_len(&p.core->blocks));
  }

  counted_pool_destroy(p);
  check_eq(pool_source_out, out);
  sys_free(xs);
}
