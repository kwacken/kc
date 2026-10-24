#include <stdint.h>
#include <string.h>

#include "kc/gen.h"
#include "kc/test.h"
#include "kc/list.h"
#include "kc/region.h"

struct size_node {
  size_t entry;
  slist_field_t(struct size_node) slist;
};

SLIST_DECL(size_list, struct size_node);

// Allocate a list of nodes in r and check none were overwritten.
static void
corruption(region_t r) {
  static const size_t MAX = 100000;
  size_t i;
  struct size_list list;
  slist_init(&list);

  range_foreach(i, 0, MAX) {
    struct size_node* node = r_malloc(r, struct size_node);
    node->entry = i;
    slist_insert(&list, node, slist);
  }

  struct size_node* n;
  i = MAX;

  slist_foreach(n, &list, slist) {
    require_eq(n->entry, --i);
  }
}

TEST(region, corruption, r) {
  corruption(r);
}

TEST(region, corruption_repeated, r) {
  range_foreach([[maybe_unused]] int i, 0, 10) {
    corruption(r);
  }
}

static void
noop(void* p) {
  IGNORE(p);
}

static bool
aligned(const void* p) {
  return (uintptr_t) p % alignof(max_align_t) == 0;
}

// Regression: allocations were packed with no alignment.
TEST(region, alignment, r) {
  range_foreach(size_t n, 1UL, 64UL) {
    checkf(aligned(r_malloc_bytes(r, n)), "after %zu bytes", n);
  }

  IGNORE(r_malloc(r, char));
  check(aligned(r_malloc(r, double)));
  check(aligned(r_malloc_bytes(r, 2 * KC_REGION_BLOCK_SIZE)));
  check(aligned(r_new_struct(r, noop, char)));
  IGNORE(r_malloc(r, char));
  check(aligned(r_malloc_array(r, long double, 3)));
}

// Regression: a missing subregion reached UNREACHABLE.
TEST(region, subregion_missing, r) {
  check_eq(r_get_subregion(r, 7), nullptr);
  check_eq(r_extract_subregion(r, 7), nullptr);
}

TEST(region, subregions, r) {
  region_t a = r_create_subregion(r, 1);
  region_t b = r_create_subregion(r, 2);
  IGNORE(r_malloc(a, int));
  IGNORE(r_malloc(b, int));
  check_eq(r_get_subregion(r, 1), a);
  check_eq(r_get_subregion(r, 2), b);

  // b is destroyed with r; a is extracted and destroyed separately.
  check_eq(r_extract_subregion(r, 1), a);
  check_eq(r_get_subregion(r, 1), nullptr);
  r_destroy(a);
}

static int order[4];
static size_t order_len;

static void
record(void* p) {
  order[order_len++] = *(int*) p;
}

TEST(region, destructors, r) {
  region_t s = r_create_subregion(r, 0);

  range_foreach(int i, 1, 4) {
    *r_new_struct(s, record, int) = i;
  }

  order_len = 0;
  r_destroy(r_extract_subregion(r, 0));
  require_eq(order_len, 3UL);
  check_eq(order[0], 3);
  check_eq(order[2], 1);
}

TEST(region, out_of_memory, r) {
  check_dies(IGNORE(r_malloc_bytes(r, (size_t) 1 << 50)));
}

// Regression: array sizes wrapped around instead of failing.
TEST(region, array_overflow, r) {
  volatile size_t n = SIZE_MAX / sizeof(int) + 2;
  check_dies(IGNORE(r_malloc_array(r, int, n)));
  check_dies(IGNORE(r_malloc_flex(
    r,
    struct {
      int n;
      int xs[];
    },
    xs, n)));
}

// Regression: r_malloc_init expanded to two statements.
TEST(region, malloc_init_statement, r) {
  struct size_node* p = nullptr;

  if (false) {
    r_malloc_init(r, p, .entry = 1);
  } else {
    check(p == nullptr);
  }

  check(p == nullptr);
}

#if KC_MEM_ANNOTATE
// The bytes between allocations are inaccessible.
TEST(region, annotate, r) {
  volatile char* a = r_malloc_bytes(r, 13);
  volatile char* b = r_malloc_bytes(r, 16);
  volatile char* c = r_malloc_bytes(r, 3 * KC_REGION_BLOCK_SIZE);
  a[12] = 1;
  b[15] = 1;
  c[3 * KC_REGION_BLOCK_SIZE - 1] = 1;
  check_dies(a[13] = 1);
  check_dies(b[16] = 1);
  check_dies(IGNORE(b[-1]));
  check_dies(c[3 * KC_REGION_BLOCK_SIZE] = 1);
}
#endif

#ifdef __OPTIMIZE__
// Allocation sizes are visible to the compiler (alloc_size), for
// _FORTIFY_SOURCE and -fsanitize=object-size.
TEST(region, object_size, r) {
  size_t n = 13;
  char* a = r_malloc_bytes(r, n);
  int* b = r_malloc_array(r, int, n);
  double* c = r_malloc(r, double);
  check_eq(__builtin_dynamic_object_size(a, 0), n);
  check_eq(__builtin_dynamic_object_size(b, 0), n * sizeof(int));
  check_eq(__builtin_dynamic_object_size(c, 0), sizeof(double));
}

#  if _FORTIFY_SOURCE >= 3
TEST(region, fortify, r) {
  size_t n = 13;
  char* p = r_malloc_bytes(r, n);

  // Opaque, or the overflow is a compile error; read p after, or the memset
  // is removed as a dead store.
  volatile size_t over = 1;
  check_dies(memset(p, 0, n + over); IGNORE(*(volatile char*) p));
}
#  endif
#endif

TEST(region, subregion_self, r) {
#ifndef NDEBUG
  check_dies(r_add_subregion(r, 0, r));
#else
  IGNORE(r);
#endif
}

TEST(region, valid, r) {
  check(r_valid(r));
  IGNORE(r_malloc_bytes(r, 10));
  IGNORE(r_malloc_bytes(r, 3 * KC_REGION_BLOCK_SIZE));
  IGNORE(r_create_subregion(r, 1));
  check(r_valid(r));
  check(!r_valid(NULL));
#ifndef NDEBUG
  // Corrupt a separate region's block, then destroy it.
  check_dies({
    region_t s = r_create();
    IGNORE(r_malloc_bytes(s, 10));
    slist_first(&s->blocks)->num_free = SIZE_MAX;
    r_destroy(s);
  });
#endif
}

////////////////////////////////////////////////////////////////////////////////
// Model

enum { SUBS = 4, ROOT = SUBS };

// Destructor calls per owner, from structures holding their owner.
static size_t dtors[SUBS + 1];

static void
count(void* p) {
  ++dtors[*(int*) p];
}

// Random allocations, structures and subregions agree with a model: every
// allocation is aligned and keeps its bytes until its region is destroyed,
// and destroying a subregion runs exactly its destructors.
TEST(region, model, r) {
  struct {
    unsigned char* p;
    size_t n;
    int own;
    unsigned char v;
  } as[64];
  struct {
    region_t r;
    int tag;
    size_t structs, born;
  } ss[SUBS] = {};
  size_t na = 0, steps = gen_size(kc_array_len(as));
  memset(dtors, 0, sizeof(dtors));

  for (size_t k = 0; k < steps; ++k) {
    // An owner: a live subregion, or the root.
    int own = gen_range(int, 0, ROOT);

    if (own != ROOT && !ss[own].r) {
      own = ROOT;
    }

    region_t o = own == ROOT ? r : ss[own].r;

    switch (gen_range(int, 0, 6)) {
    case 0:
    case 1:
    case 2: {
      size_t n = gen_size(2 * KC_REGION_BLOCK_SIZE + 64);
      unsigned char* p = r_malloc_bytes(o, n);
      require_eq((uintptr_t) p % alignof(max_align_t), 0UL);
      unsigned char v = (unsigned char) (k + 1);
      memset(p, v, n);
      as[na++] = (typeof(as[0])){ p, n, own, v };
      break;
    }
    case 3:
      *r_new_struct(o, count, int) = own;

      if (own != ROOT) {
        ++ss[own].structs;
      }

      break;
    case 4: {
      int i = 0;

      while (i < SUBS && ss[i].r) {
        ++i;
      }

      if (i == SUBS) {
        break;
      }

      int tag = gen_range(int, 0, 3);
      ss[i] = (typeof(ss[0])){ r_create_subregion(r, tag), tag, 0, k + 1 };
      dtors[i] = 0;
      break;
    }
    case 5:
    case 6: {
      // Duplicate tags stack: the latest subregion with the tag is found.
      int tag = gen_range(int, 0, 3), i = -1;

      range_foreach(int j, 0, SUBS) {
        if (ss[j].r && ss[j].tag == tag && (i < 0 || ss[j].born > ss[i].born)) {
          i = j;
        }
      }

      region_t want = i < 0 ? nullptr : ss[i].r;
      require_eq(r_get_subregion(r, tag), want);

      if (gen_bool()) {
        break;
      }

      require_eq(r_extract_subregion(r, tag), want);

      if (i < 0) {
        break;
      }

      r_destroy(want);
      require_eq(dtors[i], ss[i].structs);
      ss[i].r = nullptr;
      size_t j = 0;

      range_foreach(size_t a, 0UL, na) {
        if (as[a].own != i) {
          as[j++] = as[a];
        }
      }

      na = j;
      break;
    }
    }

    require(r_valid(r));

    range_foreach(int i, 0, SUBS) {
      if (ss[i].r) {
        require(r_valid(ss[i].r));
      }
    }

    range_foreach(size_t a, 0UL, na) {
      range_foreach(size_t b, 0UL, as[a].n) {
        require_eq(as[a].p[b], as[a].v);
      }
    }
  }
}
