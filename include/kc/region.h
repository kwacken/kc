#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// region.h - A region allocator with subregions and destructors.
//
// Allocations are carved from the newest block in constant time; one over
// half a block gets its own, costing about one malloc. Every allocation is
// aligned to max_align_t. Running out of system memory panics. Under
// AddressSanitizer or valgrind (mem.h), the bytes between allocations are
// inaccessible, so overflows from one into the next are caught.
//
// Parameters:
//   - KC_REGION_BLOCK_SIZE :: Size of each allocated block (default: 2048)
//
////////////////////////////////////////////////////////////////////////////////

#include <string.h>

#include "prelude.h"
#include "parray.h"
#include "str.h"
#include "list.h"
#include "mem.h"

// Default block size.
#ifndef KC_REGION_BLOCK_SIZE
#  define KC_REGION_BLOCK_SIZE 2048
#endif

// Handle for a region.
typedef struct kc_region* kc_region_t;

// Create a fresh region.
static inline kc_region_t
kc_r_create();

// Create a region, allocate a container, and place the region inside.
#define kc_r_create_w_container(CONTAINER, FIELD, ...)                         \
  do {                                                                         \
    kc_region_t kc__rcwc_r = kc_r_create();                                    \
    (CONTAINER)          = kc_r_malloc(kc__rcwc_r, typeof(*(CONTAINER)));      \
    *(CONTAINER) = (typeof(*(CONTAINER))) { .FIELD = kc__rcwc_r, __VA_ARGS__ }; \
  } while(0)

// Allocate memory of type TYPE within the region REG.
#define kc_r_malloc(REG, TYPE) \
  (kc_cast(kc_pointer(TYPE), kc__r_malloc((REG), sizeof(TYPE))))

// Allocate LEN bytes within the region REG.
#define kc_r_malloc_bytes(REG, LEN) kc__r_malloc((REG), (LEN))

// Allocate a copy of string STR inside region REG.
#define kc_r_malloc_string(REG, STR) kc__r_malloc_string((REG), (STR))

// Allocate memory of type TYPE, with flexible FIELD having COUNT elements.
////
// struct foo { int first; int rest[] };
// r_malloc_flex(r, struct foo, rest, 10);
#define kc_r_malloc_flex(REG, TYPE, FIELD, COUNT)                             \
  (kc_cast(                                                                   \
    kc_pointer(TYPE),                                                         \
    kc__r_malloc(                                                             \
      (REG),                                                                  \
      kc__r_size(sizeof(TYPE), (COUNT),                                       \
                 sizeof(kc_array_elem_typeof(kc_member_typeof(TYPE, FIELD)))) \
    )                                                                         \
  ))

// Allocate an array of TYPE with COUNT elements.
////
// int* xs = r_malloc_array(r, int, 5);
#define kc_r_malloc_array(REG, TYPE, COUNT) \
  (kc_cast(kc_pointer(TYPE), kc__r_malloc((REG), kc__r_size(0, (COUNT), sizeof(TYPE)))))

// Allocate COUNT elements for the parray at PARRAY.
////
// parray_t(int) xs; r_malloc_parray(r, &xs, 5);
#define kc_r_malloc_parray(REG, PARRAY, COUNT)                                 \
  do {                                                                         \
    auto kc__rmp_a = (PARRAY);                                                 \
                                                                               \
    kc_requires_valid(kc__rmp_a);                                              \
                                                                               \
    size_t kc__rmp_n = (COUNT);                                                \
    kc_parray_init(kc__rmp_a,                                                  \
                   kc_r_malloc_array((REG), kc_parray_elem_typeof(kc__rmp_a), kc__rmp_n), \
                   kc__rmp_n);                                                 \
  } while (0)

// Allocate into the pointer PTR and initialize the memory.
/////
// struct foo* new; r_malloc_init(r, new, .field = ... );
#define kc_r_malloc_init(REG, PTR, ...)          \
  do {                                           \
    (PTR)  = kc_r_malloc((REG), typeof(*(PTR))); \
    *(PTR) = (typeof(*(PTR))) { __VA_ARGS__ };   \
  } while (0)

// Create a region and allocate its container inside.
////
// struct { region_t r; ... }* container; r_create_container(container, r);
#define kc_r_create_container(CONTAINER, FIELD)                          \
  do {                                                                   \
    kc_region_t kc__rcc_r = kc_r_create();                               \
    (CONTAINER)          = kc_r_malloc(kc__rcc_r, typeof(*(CONTAINER))); \
    (CONTAINER)->FIELD   = kc__rcc_r;                                    \
  } while(0)

// Destroy a region, freeing all memory, subregions, and structures.
[[gnu::nonnull]] static inline void kc_r_destroy(kc_region_t);

// Check the invariant of a region. Takes time linear in its size, so only
// destroy, which is linear anyway, requires it.
static inline bool kc_r_valid(kc_region_t);

////////////////////////////////////////////////////////////////////////////////
// Subregions
//
// Subregions are regions which are contained with another region. They are
// destroyed when the parent region is destroyed, unless they are extracted
// first.

// Create a subregion with tag TAG (int) in region REG.
/////
// Returns the handle of the subregion.
#define kc_r_create_subregion(REG, TAG) ({     \
  kc_region_t kc__rcs_r = kc_r_create();       \
  kc_r_add_subregion((REG), (TAG), kc__rcs_r); \
  kc__rcs_r;                                   \
})

// Register an existing region as a subregion.
#define kc_r_add_subregion(REG, TAG, SUBREG) \
  kc__r_add_subregion((REG), (int) (TAG), (SUBREG))

// Retrieve the handle of the subregion with tag TAG, or NULL if not present.
#define kc_r_get_subregion(REG, TAG) kc__r_get_subregion((REG), (int) (TAG))

// Remove the subregion with tag TAG from REG and return its handle, or NULL if
// not present.
#define kc_r_extract_subregion(REG, TAG) kc__r_extract_subregion((REG), (int) (TAG))

////////////////////////////////////////////////////////////////////////////////
// Structures
//
// Structures are data in the region with an attached destructor. The destructor
// is invoked upon the destruction of the region.

typedef void (*kc_r_destructor_t)(void*);

// Allocate memory of type TYPE, with destructor DESTRUCTOR.
#define kc_r_new_struct(REG, DESTRUCTOR, TYPE) \
  (kc_cast(kc_pointer(TYPE), kc__r_add_struct((REG), (DESTRUCTOR), sizeof(TYPE))))

////////////////////////////////////////////////////////////////////////////////
// Private

KC_SLIST_DECL(kc__r_block_slist, struct kc__r_block);
struct kc__r_block {
  kc_slist_field_t(struct kc__r_block) slist;

  size_t num_free;
  alignas(max_align_t) char bytes[];
};

KC_SLIST_DECL(kc__r_struct_slist, struct kc__r_struct);
struct kc__r_struct {
  kc_slist_field_t(struct kc__r_struct) slist;
  kc_r_destructor_t dstr;
  alignas(max_align_t) char data[];
};

KC_SLIST_DECL(kc__r_sub_slist, struct kc__r_sub);
struct kc__r_sub {
  kc_slist_field_t(struct kc__r_sub) slist;
  int tag;
  kc_region_t region;
};

struct kc_region {
  struct kc__r_block_slist blocks;
  struct kc__r_block_slist oversized;
  struct kc__r_struct_slist structs;
  struct kc__r_sub_slist subs;
};

////////////////////////////////////////////////////////////////////////////////

static constexpr size_t KC__R_ALIGN = alignof(max_align_t);

// Bytes left inaccessible after each allocation when annotating.
static constexpr size_t KC__R_REDZONE = KC_MEM_ANNOTATE ? KC__R_ALIGN : 0;

static constexpr size_t KC__R_REAL_BLOCK_SIZE
  = (KC_REGION_BLOCK_SIZE - sizeof(struct kc__r_block)) & ~(KC__R_ALIGN - 1);

// EXTRA bytes plus COUNT elements of SIZE bytes, panicking on overflow (the
// size must not overflow).
[[maybe_unused]] static inline size_t
kc__r_size(size_t extra, size_t count, size_t size) {
  kc_requires(kc__size_fits(count, size, extra));
  kc_assigns();
  kc_ensures(kc_result == extra + count * size);

  size_t n;

  if (ckd_mul(&n, count, size) || ckd_add(&n, n, extra)) {
    kc_panicf("Allocation size overflow");
  }

  return n;
}

////////////////////////////////////////////////////////////////////////////////

[[gnu::always_inline]] static inline char*
kc__r_block_free_ptr(struct kc__r_block*);

// Not inline, so that callers see the size (alloc_size) for _FORTIFY_SOURCE
// and -fsanitize=object-size; inlined, the compiler sees the whole block.
[[nodiscard, maybe_unused, gnu::malloc, gnu::nonnull, gnu::returns_nonnull,
  gnu::alloc_size(2), gnu::noinline]] static void*
kc__r_malloc(kc_region_t, size_t);

[[nodiscard, maybe_unused, gnu::nonnull]] static inline kc_string_t
  kc__r_malloc_string(kc_region_t, kc_string_t);

[[maybe_unused]] static inline void
kc__r_add_subregion(kc_region_t, int, kc_region_t);
[[nodiscard, maybe_unused, gnu::nonnull]] static inline kc_region_t
kc__r_get_subregion(kc_region_t, int);
[[nodiscard, maybe_unused, gnu::nonnull]] static inline kc_region_t
kc__r_extract_subregion(kc_region_t, int);

[[nodiscard, maybe_unused, gnu::malloc, gnu::nonnull, gnu::returns_nonnull,
  gnu::alloc_size(3), gnu::noinline]] static void*
kc__r_add_struct(kc_region_t, kc_r_destructor_t, size_t);

////////////////////////////////////////////////////////////////////////////////

static inline char*
kc__r_block_free_ptr(struct kc__r_block* block) {
  kc_requires_valid(block);
  kc_requires(block->num_free <= KC__R_REAL_BLOCK_SIZE);
  kc_assigns();

  return &block->bytes[KC__R_REAL_BLOCK_SIZE - block->num_free];
}

// Its lists have no cycles, its blocks' free space is within their size
// (oversized blocks are full), its structures have destructors, and no
// subregion is the region itself.
[[nodiscard, maybe_unused]] static inline bool
kc_r_valid(kc_region_t region) {
  kc_assigns();

  if (region == NULL || !kc_slist_valid(&region->blocks, slist)
      || !kc_slist_valid(&region->oversized, slist)
      || !kc_slist_valid(&region->structs, slist)
      || !kc_slist_valid(&region->subs, slist)) {
    return false;
  }

  kc_slist_foreach(struct kc__r_block* b, &region->blocks, slist) {
    if (b->num_free > KC__R_REAL_BLOCK_SIZE) {
      return false;
    }
  }

  kc_slist_foreach(struct kc__r_block* b, &region->oversized, slist) {
    if (b->num_free != 0) {
      return false;
    }
  }

  kc_slist_foreach(struct kc__r_struct* s, &region->structs, slist) {
    if (s->dstr == NULL) {
      return false;
    }
  }

  kc_slist_foreach(struct kc__r_sub* s, &region->subs, slist) {
    if (s->region == NULL || s->region == region) {
      return false;
    }
  }

  return true;
}

[[nodiscard, maybe_unused, gnu::returns_nonnull]] static inline kc_region_t
kc_r_create() {
  kc_assigns();
  kc_ensures(kc_r_valid(kc_result) && kc_slist_is_empty(&kc_result->blocks)
             && kc_slist_is_empty(&kc_result->subs));

  kc_region_t res = kc__sys_check(kc_sys_malloc(struct kc_region));
  kc_slist_init(&res->blocks);
  kc_slist_init(&res->oversized);
  kc_slist_init(&res->structs);
  kc_slist_init(&res->subs);
  return res;
}

static void*
kc__r_malloc(kc_region_t region, size_t n) {
  kc_requires(kc__size_fits(n, 1, KC__R_REDZONE + KC__R_ALIGN - 1));
  kc_assigns(region->blocks, region->oversized);
  kc_ensures(kc_result != NULL && (uintptr_t) kc_result % KC__R_ALIGN == 0);

  size_t bytes;

  if (ckd_add(&bytes, n, KC__R_REDZONE + KC__R_ALIGN - 1)) {
    kc_panicf("Allocation size overflow");
  }

  bytes &= ~(KC__R_ALIGN - 1);

  struct kc__r_block* curr;

  // Allocations over half a block get their own, so a block wastes at most
  // half its size and large allocations cost about as much as malloc.
  if (bytes > KC__R_REAL_BLOCK_SIZE / 2) {
    curr = kc__sys_check(kc_sys_malloc_flex(struct kc__r_block, bytes));
    kc_slist_insert(&region->oversized, curr, slist);
    curr->num_free = 0;
    kc_mem_poison(curr->bytes + n, bytes - n);
    return curr->bytes;
  } else {
    // Only the first block is allocated from, so allocation takes constant
    // time; the rest of a block that cannot fit an allocation is left unused.
    curr = kc_slist_first(&region->blocks);

    if (curr == NULL || bytes > curr->num_free) {
      struct kc__r_block* fresh = kc__sys_check(
        kc_sys_malloc_flex(struct kc__r_block, KC__R_REAL_BLOCK_SIZE));
      fresh->num_free = KC__R_REAL_BLOCK_SIZE;
      kc_mem_poison(fresh->bytes, KC__R_REAL_BLOCK_SIZE);

      // Keep first whichever block will have more free space.
      if (curr == NULL || KC__R_REAL_BLOCK_SIZE - bytes >= curr->num_free) {
        kc_slist_insert(&region->blocks, fresh, slist);
      } else {
        kc_slist_next(fresh, slist) = kc_slist_next(curr, slist);
        kc_slist_next(curr, slist) = fresh;
      }

      curr = fresh;
    }

    void* result = kc__r_block_free_ptr(curr);
    curr->num_free -= bytes;
    kc_mem_unpoison(result, n);
    return result;
  }
}

// An empty string's pointer may be null, which memcpy must not be given.
static inline kc_string_t
kc__r_malloc_string(kc_region_t region, kc_string_t s) {
  kc_requires(kc_string_valid(s));
  kc_assigns(region->blocks, region->oversized);
  kc_ensures(kc_string_eq(kc_result, s));

  size_t n = kc_string_len(s);
  char* p = kc__r_malloc(region, n);

  if (n > 0) {
    memcpy(p, kc_string_raw(s), n);
  }

  return kc_string(p, n);
}

[[maybe_unused]] static inline void
kc_r_destroy(kc_region_t region) {
  kc_requires(kc_r_valid(region));
  kc_assigns(*region);

  struct kc__r_sub* sub;

  kc_slist_foreach(sub, &region->subs, slist) {
    kc_r_destroy(sub->region);
  }

  struct kc__r_struct* ds;

  kc_slist_foreach(ds, &region->structs, slist) {
    ds->dstr(ds->data);
  }

  // Free in allocation order, oldest first, which malloc does faster.
  kc_slist_reverse(&region->oversized, slist);
  kc_slist_reverse(&region->blocks, slist);
  struct kc__r_block* block;

  while (!kc_slist_is_empty(&region->oversized)) {
    kc_slist_pop(&region->oversized, block, slist);
    kc_sys_free(block);
  }

  while (!kc_slist_is_empty(&region->blocks)) {
    kc_slist_pop(&region->blocks, block, slist);
    kc_sys_free(block);
  }

  kc_sys_free(region);
}

static void*
kc__r_add_struct(kc_region_t region, kc_r_destructor_t dstr, size_t bytes) {
  kc_assigns(region->blocks, region->oversized, region->structs);
  kc_ensures(kc_result != NULL && (uintptr_t) kc_result % KC__R_ALIGN == 0);

  struct kc__r_struct* ds
    = kc_r_malloc_flex(region, struct kc__r_struct, data, bytes);
  kc_slist_insert(&region->structs, ds, slist);
  ds->dstr = dstr;
  return ds->data;
}

static inline void
kc__r_add_subregion(kc_region_t region, int tag, kc_region_t sub) {
  kc_requires_valid(sub);
  kc_requires(sub != region);
  kc_assigns(region->blocks, region->oversized, region->subs);

  struct kc__r_sub* res;
  kc_r_malloc_init(region, res, .tag = tag, .region = sub);
  kc_slist_insert(&region->subs, res, slist);
}

static inline kc_region_t
kc__r_get_subregion(kc_region_t region, int tag) {
  kc_assigns();

  struct kc__r_sub* sub;

  kc_slist_foreach(sub, &region->subs, slist) {
    if (sub->tag == tag) {
      return sub->region;
    }
  }

  return NULL;
}

static inline kc_region_t
kc__r_extract_subregion(kc_region_t region, int tag) {
  kc_assigns(region->subs);

  struct kc__r_sub** sub;
  struct kc__r_sub* extracted;

  kc_slist_mut_foreach(sub, &region->subs, slist) {
    if ((*sub)->tag == tag) {
      extracted = *sub;
      kc_slist_remove(sub, slist);
      return extracted->region;
    }
  }

  return NULL;
}

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_REGION)
#define region_t               kc_region_t
#define r_create               kc_r_create
#define r_create_w_container   kc_r_create_w_container
#define r_malloc               kc_r_malloc
#define r_malloc_bytes         kc_r_malloc_bytes
#define r_malloc_string        kc_r_malloc_string
#define r_malloc_flex          kc_r_malloc_flex
#define r_malloc_array         kc_r_malloc_array
#define r_malloc_parray        kc_r_malloc_parray
#define r_malloc_init          kc_r_malloc_init
#define r_create_container     kc_r_create_container
#define r_destroy              kc_r_destroy
#define r_valid                kc_r_valid
#define r_create_subregion     kc_r_create_subregion
#define r_add_subregion        kc_r_add_subregion
#define r_get_subregion        kc_r_get_subregion
#define r_extract_subregion    kc_r_extract_subregion
#define r_destructor_t         kc_r_destructor_t
#define r_new_struct           kc_r_new_struct
#endif
