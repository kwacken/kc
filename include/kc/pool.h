#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// pool.h - A pool of fixed-size objects, freed one by one.
//
// Objects live in blocks of B bytes, aligned to B, so an object's block is
// its address rounded down to B: no header per object. Each block has a
// header with a bitmap of its slots in use and a count of them, placed at one
// of a few cache lines picked by the block's address, so the headers of many
// blocks do not all fall in one cache set. Blocks with room are allocated
// from in the order they last stopped being full, and within a block the
// lowest free slot is taken, so live objects gather in few blocks and few
// cache lines, and sparse blocks drain and are returned. Full blocks are in
// no list, so freeing in one and filling it again touches no other block's
// header. Under AddressSanitizer or valgrind (mem.h), slots not in use are
// inaccessible, so using an object after freeing it is caught.
//
// A pool is declared once for its object type, with an optional destructor,
// run when an object dies in the pool: when freed, or live when destroyed. A
// pool is a handle, as region_t: copies of it are the same pool, and none is
// valid after it is destroyed. A pool may be made in a region, which holds
// its handle and destroys it, unless it was destroyed before; its blocks are
// not the region's, so it still returns them as they empty.
//
// POOL_DECL(node_pool, struct node);
// POOL_DECL(conn_pool, struct conn, conn_close);
//
// struct node_pool p = node_pool_new();
// struct node* n = node_pool_alloc(p);       // uninitialized
// node_pool_free(p, n);
// pool_foreach(struct node* x, p) { ... }    // each live object
// node_pool_stats(p).bytes                    // blocks, live objects, bytes
// node_pool_destroy(p);
//
// struct node_pool q = node_pool_r_new(r);   // destroyed with region r
//
// Parameters:
//   - KC_POOL_BLOCK_SIZE :: Least size of a block, a power of two (default:
//     16384); raised to the power of two holding 16 objects of a large type.
//   - KC_POOL_BLOCK_ALLOC(B), KC_POOL_BLOCK_FREE(P, B) :: Get B bytes aligned
//     to B, a power of two, or null if there are none; and return them.
//     Defined together (default: aligned_alloc and free). A pool keeps the
//     source of the file which made it, so other files may use another.
//
////////////////////////////////////////////////////////////////////////////////

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "prelude.h"
#include "list.h"
#include "mem.h"
#include "region.h"
#include "vec.h"

// Declare the pool NAME of objects T, with the destructor DTOR, void (*)(T*),
// if given. DTOR may not allocate or free in the pool: destroying it runs DTOR
// on every live object, in no order, so an object freeing another of its pool
// would destroy it twice. Debug builds check it.
#define KC_POOL_DECL(NAME, T, ...) \
  KC__POOL_DECL(NAME, T, (0 __VA_OPT__(+1)), __VA_OPT__(__VA_ARGS__))

// Iterate over the live objects of the pool P, setting VAR (which may be a
// declaration) to each. The body may not allocate or free in P; debug builds
// check it (pool.h, Iteration).
#define kc_pool_foreach(VAR, P)                                            \
  KC__FOREACH(VAR,                                                         \
              (typeof(*(P).kc__obj[0])*) kc__pool_iter_object(&kc__fe_it), \
              (struct kc__pool_iter kc__fe_it                              \
               = kc__pool_iter((P).core, sizeof(*(P).kc__obj[0]))),        \
              kc__pool_iter_more(&kc__fe_it), kc__pool_iter_next(&kc__fe_it))

#ifndef KC_POOL_BLOCK_SIZE
#define KC_POOL_BLOCK_SIZE 16384
#endif

static_assert((KC_POOL_BLOCK_SIZE & (KC_POOL_BLOCK_SIZE - 1)) == 0,
              "KC_POOL_BLOCK_SIZE must be a power of two");

#if defined(KC_POOL_BLOCK_ALLOC) != defined(KC_POOL_BLOCK_FREE)
#error "KC_POOL_BLOCK_ALLOC and KC_POOL_BLOCK_FREE must be defined together"
#endif

#ifndef KC_POOL_BLOCK_ALLOC
#define KC_POOL_BLOCK_ALLOC(B)   aligned_alloc((B), (B))
#define KC_POOL_BLOCK_FREE(P, B) free(P)
#endif

////////////////////////////////////////////////////////////////////////////////
// Private

// The least number of slots in a block.
static constexpr size_t KC__POOL_MIN_SLOTS = 16;

// A block's header is at one of KC__POOL_COLORS offsets, a cache line apart.
static constexpr size_t KC__POOL_COLORS = 8;
static constexpr size_t KC__POOL_LINE = 64;

// A block's header, its bitmap of slots in use following it.
struct kc__pool_block {
  struct kc__pool* pool;                        // The owner, to check frees.
  unsigned char* base;                          // The block's start.
  kc_dlist_field_t(struct kc__pool_block) link; // In open or empty.
  uint32_t live;                                // Slots in use.
  uint32_t hint;                                // Lowest word with free slots.
  uint32_t index;                               // In the pool's blocks.
  uint64_t used[];
};

KC_DLIST_DECL(kc__pool_blocks, struct kc__pool_block);
KC_VEC_DECL(kc__pool_vec, struct kc__pool_block*);

// The part of a pool without its object type. Every block is in its vector
// of blocks, for iterating and destroying; a block not full is also in a
// list: open (some slots in use, some free), in the order its blocks last
// stopped being full, latest first; or empty.
struct kc__pool {
  size_t size;   // Of a slot: the object's size, rounded to its alignment.
  size_t slots;  // In a block.
  size_t bytes;  // Of a block, a power of two, and its alignment.
  size_t offset; // Of the first slot in a block.
  size_t len;    // Objects live.
  struct kc__pool_vec blocks;
  struct kc__pool_blocks open, empty;
  size_t nempty; // Empty blocks: one or two, so no alloc or free churns
                 // the system allocator at a block's boundary.

  // The source of blocks, of the file which laid the pool out.
  void* (*get)(size_t b);
  void (*put)(void* p, size_t b);

  void (*drop)(void* x); // Run on each object live when destroyed, if any.
  bool attached;         // Held by a region, which frees it.
  size_t moves;          // Blocks moved by releases, so iteration finds one.
};

// The source of blocks of B bytes aligned to B, of this file.
[[maybe_unused]] static void*
kc__pool_source_get(size_t b) {
  kc_requires(kc_is_pow2(b));
  kc_assigns();

  return KC_POOL_BLOCK_ALLOC(b);
}

[[maybe_unused]] static void
kc__pool_source_put(void* p, size_t b) {
  kc_requires_valid(p);
  kc_requires(kc_is_pow2(b) && (uintptr_t) p % b == 0);
  kc_assigns();

  KC_POOL_BLOCK_FREE(p, b);
}

// The offset of the first of N slots aligned to ALIGN, after a block's header
// and bitmap at its furthest color.
static inline size_t
kc__pool_offset(size_t n, size_t align) {
  kc_requires(kc_is_pow2(align));
  kc_assigns();

  size_t h = (KC__POOL_COLORS - 1) * KC__POOL_LINE
             + sizeof(struct kc__pool_block) + kc_words64(n) * 8;
  return (h + align - 1) & ~(align - 1);
}

// Whether N slots of SIZE bytes, aligned to ALIGN, fit in a block of B bytes
// after its header and bitmap.
static inline bool
kc__pool_fits(size_t n, size_t size, size_t align, size_t b) {
  kc_requires(kc_is_pow2(align));
  kc_assigns();

  return align <= b && kc__pool_offset(n, align) + n * size <= b;
}

// Lay out T's blocks for objects of SIZE bytes aligned to ALIGN: the most
// slots that fit after their header and bitmap, in the least power-of-two
// block size from KC_POOL_BLOCK_SIZE up holding KC__POOL_MIN_SLOTS of them.
static inline void
kc__pool_layout(struct kc__pool* t, size_t size, size_t align) {
  kc_requires_valid(t);
  kc_requires(kc_is_pow2(align) && size > 0 && size % align == 0);
  kc_requires(size <= SIZE_MAX / 2 / KC__POOL_MIN_SLOTS);
  kc_assigns(*t);
  kc_ensures(t->slots >= KC__POOL_MIN_SLOTS && kc_is_pow2(t->bytes));
  kc_ensures(t->offset + t->slots * t->size <= t->bytes);

  // Blocks are found by rounding addresses down, so B is a power of two.
  size_t b = kc_max(kc_max((size_t) KC_POOL_BLOCK_SIZE, align),
                    kc_next_pow2(kc__pool_offset(KC__POOL_MIN_SLOTS, align)
                                 + KC__POOL_MIN_SLOTS * size));

  // The most slots that fit. The header and bitmap of N slots take at most
  // H + N / 8 bytes, with H for the colors, the header, a partial bitmap word
  // and the alignment, so N fit if N * SIZE + N / 8 <= B - H: a bound a few
  // slots short of the most, which a few steps up then reach.
  size_t h = (KC__POOL_COLORS - 1) * KC__POOL_LINE
             + sizeof(struct kc__pool_block) + 8 + align - 1;
  size_t n = 8 * (b - h) / (8 * size + 1);

  while (kc__pool_fits(n + 1, size, align, b)) {
    ++n;
  }

  *t = (struct kc__pool) { .size = size,
                           .slots = n,
                           .bytes = b,
                           .offset = kc__pool_offset(n, align),
                           .get = kc__pool_source_get,
                           .put = kc__pool_source_put };
}

// The color of the block at BASE: the high bits of its address times a
// Fibonacci constant, so blocks a few apart, at any stride, mostly differ.
static inline size_t
kc__pool_color(const void* base) {
  kc_assigns();
  kc_ensures(kc_result < KC__POOL_COLORS);

  static_assert(KC__POOL_COLORS == 8);

  return (size_t) ((uint64_t) (uintptr_t) base * 0x9e3779b97f4a7c15u >> 61);
}

// The start of the block of T holding P, which may be a slot or a header;
// and the header of the block of T at BASE.
static inline unsigned char*
kc__pool_base(const struct kc__pool* t, const void* p) {
  kc_requires_valid(t, p);
  kc_assigns();

  return kc_align_down(p, t->bytes);
}

static inline struct kc__pool_block*
kc__pool_header(void* base) {
  kc_requires_valid(base);
  kc_assigns();

  return (void*) ((unsigned char*) base + kc__pool_color(base) * KC__POOL_LINE);
}

// The block holding slot P of T.
static inline struct kc__pool_block*
kc__pool_block_of(const struct kc__pool* t, const void* p) {
  kc_requires_valid(t, p);
  kc_assigns();

  return kc__pool_header(kc__pool_base(t, p));
}

// Slot I of block B of T, and the index of slot P in its block. SIZE is T's
// slot size, which a declared pool passes as a constant, so that the
// division by it is a multiplication.
static inline void*
kc__pool_slot(const struct kc__pool* t, struct kc__pool_block* b, size_t i,
              size_t size) {
  kc_requires_valid(t, b);
  kc_requires(size == t->size && i < t->slots);
  kc_assigns();

  return b->base + t->offset + i * size;
}

static inline size_t
kc__pool_index(const struct kc__pool* t, const void* p, size_t size) {
  kc_requires_valid(t, p);
  kc_requires(size == t->size);
  kc_assigns();

  size_t off = (size_t) ((const unsigned char*) p - kc__pool_base(t, p));

  // P is a slot: past the header, on a slot boundary, within the slots.
  kc_requires(off >= t->offset && (off - t->offset) % size == 0
              && (off - t->offset) / size < t->slots);

  return (off - t->offset) / size;
}

////////////////////////////////////////////////////////////////////////////////
// Slots
//
// A block's bitmap has a bit per slot, set while it is in use. The bits past
// the last slot in the last word are set too, so a word with a clear bit has
// a free slot. Words below the hint are full, so the search for the lowest
// free slot starts at the hint.

// Check the invariant of block B of T: it is T's, its header is at its
// block's color and records its start, its live count is the slots set in
// its bitmap, the padding is set, and no word below its hint has a free
// slot. Takes time linear in its bitmap.
static inline bool
kc__pool_block_valid(const struct kc__pool* t, const struct kc__pool_block* b) {
  kc_assigns();

  if (t == nullptr || b == nullptr || b->pool != t || b->live > t->slots
      || b->base != kc__pool_base(t, b) || kc__pool_header(b->base) != b) {
    return false;
  }

  size_t w = kc_words64(t->slots), n = 0;
  uint64_t pad = kc_tail64(t->slots);

  if (b->hint > w || (b->used[w - 1] & pad) != pad) {
    return false;
  }

  for (size_t i = 0; i < w; ++i) {
    if (i < b->hint && b->used[i] != ~(uint64_t) 0) {
      return false;
    }

    n += kc_popcount64(b->used[i]);
  }

  return n == b->live + (size_t) kc_popcount64(pad);
}

// Whether slot I of block B of T is in use.
static inline bool
kc__pool_used(const struct kc__pool* t, const struct kc__pool_block* b,
              size_t i) {
  kc_requires_valid(t, b);
  kc_requires(i < t->slots);
  kc_assigns();

  return b->used[i / 64] >> (i % 64) & 1;
}

// Whether P is a slot of T in use. A pointer from no pool may fault reading
// the header below it, rather than fail here.
static inline bool
kc__pool_live(const struct kc__pool* t, const void* p, size_t size) {
  kc_requires_valid(t, p);
  kc_requires(size == t->size);
  kc_assigns();

  struct kc__pool_block* b = kc__pool_block_of(t, p);

  return b->pool == t && kc__pool_used(t, b, kc__pool_index(t, p, size));
}

// Take the lowest free slot of block B of T, which is not full, returning its
// index.
static inline size_t
kc__pool_take(const struct kc__pool* t, struct kc__pool_block* b) {
  kc_requires_valid(t, b);
  kc_requires(b->pool == t && b->live < t->slots);
  kc_assigns(b->used[0], b->live, b->hint);
  kc_ensures(kc_result < t->slots && kc__pool_used(t, b, kc_result));

  size_t w = b->hint;

  // A block with a free slot has a word with a clear bit at or past the hint.
  while (kc_loop_invariant(w < kc_words64(t->slots)),
         b->used[w] == ~(uint64_t) 0) {
    ++w;
  }

  unsigned bit = kc_ctz64(~b->used[w]);

  b->used[w] |= (uint64_t) 1 << bit;
  b->hint = (uint32_t) w;
  ++b->live;
  return w * 64 + bit;
}

// Give back slot I of block B of T, which is in use.
static inline void
kc__pool_give(const struct kc__pool* t, struct kc__pool_block* b, size_t i) {
  kc_requires_valid(t, b);
  kc_requires(b->pool == t && i < t->slots && kc__pool_used(t, b, i));
  kc_assigns(b->used[0], b->live, b->hint);
  kc_ensures(!kc__pool_used(t, b, i));

  size_t w = i / 64;

  b->used[w] &= ~((uint64_t) 1 << (i % 64));
  --b->live;

  if (w < b->hint) {
    b->hint = (uint32_t) w;
  }
}

// Allocate a block of T, its slots all free; and free one.
static inline struct kc__pool_block*
kc__pool_block_new(struct kc__pool* t) {
  kc_requires_valid(t);
  kc_assigns();
  kc_ensures(kc_result == kc__pool_block_of(t, kc_result));
  kc_ensures(kc_result->live == 0 && kc__pool_block_valid(t, kc_result));

  unsigned char* base = kc__sys_check(t->get(t->bytes));

  // The source gives blocks aligned to their size, checked in every build:
  // a block found by rounding down from a misaligned one is not its own.
  if ((uintptr_t) base % t->bytes != 0) {
    kc_panicf("Pool block %p not aligned to %zu", (void*) base, t->bytes);
  }

  struct kc__pool_block* b = kc__pool_header(base);
  size_t w = kc_words64(t->slots);

  *b = (struct kc__pool_block) { .pool = t, .base = base };
  memset(b->used, 0, w * sizeof(b->used[0]));
  b->used[w - 1] = kc_tail64(t->slots);
  kc_mem_poison(base + t->offset, t->slots * t->size);
  return b;
}

// Free block B of its pool, live objects too, its slots unpoisoned for its
// source (the rest never is).
static inline void
kc__pool_block_drop(struct kc__pool_block* b) {
  kc_requires_valid(b, b->pool);
  kc_assigns();

  struct kc__pool* t = b->pool;

  kc_mem_unpoison(b->base + t->offset, t->slots * t->size);
  t->put(b->base, t->bytes);
}

static inline void
kc__pool_block_free(struct kc__pool_block* b) {
  kc_requires_valid(b);
  kc_requires(b->live == 0);
  kc_assigns();

  kc__pool_block_drop(b);
}

////////////////////////////////////////////////////////////////////////////////
// Pool
//
// On a core pool T of slots of SIZE bytes, a constant from the declared pool.
// Each block is in T's vector of blocks, at its index; a block not full is in
// one list: open (some slots in use, some free) or empty, of which there are
// one or two, so allocating or freeing at a block's boundary never reaches
// the system allocator.

// Check the invariant of core pool T, in constant time: its layout is sound,
// and it has one or two empty blocks.
static inline bool
kc__pool_valid(const struct kc__pool* t) {
  kc_assigns();

  return t != nullptr && t->get != nullptr && t->put != nullptr && t->size > 0
         && kc_is_pow2(t->bytes) && t->slots >= KC__POOL_MIN_SLOTS
         && t->offset + t->slots * t->size <= t->bytes
         && (t->nempty == 1 || t->nempty == 2)
         && kc_vec_len(&t->blocks) >= t->nempty;
}

// Check every block of core pool T, in linear time: each list is sound, each
// block is at its index in the vector and in the list its count of slots in
// use says, and the counts sum to T's.
static inline bool
kc__pool_valid_all(const struct kc__pool* t) {
  kc_assigns();

  if (!kc__pool_valid(t) || !kc_vec_valid(&t->blocks)
      || !kc_dlist_valid(&t->open, link) || !kc_dlist_valid(&t->empty, link)) {
    return false;
  }

  size_t live = 0, linked = 0, open = 0, empty = 0;

  // A block is linked exactly when it is not full.
  kc_vec_idx_foreach(struct kc__pool_block* const* p, size_t i, &t->blocks) {
    const struct kc__pool_block* b = *p;

    if (!kc__pool_block_valid(t, b) || b->index != i
        || kc_dlist_linked(b, link) == (b->live == t->slots)) {
      return false;
    }

    live += b->live;
    linked += kc_dlist_linked(b, link);
  }

  // The linked blocks are T's, each in the list its count says.
  kc_dlist_foreach(struct kc__pool_block* b, &t->open, link) {
    if (b->pool != t || b->live == 0 || b->live == t->slots) {
      return false;
    }

    ++open;
  }

  kc_dlist_foreach(struct kc__pool_block* b, &t->empty, link) {
    if (b->pool != t || b->live != 0) {
      return false;
    }

    ++empty;
  }

  return live == t->len && empty == t->nempty && open + empty == linked;
}

// Add a new block to T, unlinked; and free block B of T, empty and unlinked,
// moving T's last block to its index (out of line, as it runs once a block).
static inline struct kc__pool_block*
kc__pool_grow(struct kc__pool* t) {
  kc_requires_valid(t);
  kc_requires(kc_vec_len(&t->blocks) < UINT32_MAX);
  kc_assigns(t->blocks);
  kc_ensures(*kc_vec_back(&t->blocks) == kc_result);

  struct kc__pool_block* b = kc__pool_block_new(t);

  b->index = (uint32_t) kc_vec_len(&t->blocks);
  kc_vec_push(&t->blocks, b);
  return b;
}

[[gnu::noinline, gnu::cold]] static void
kc__pool_release(struct kc__pool* t, struct kc__pool_block* b) {
  kc_requires_valid(t, b);
  kc_requires(b->pool == t && b->live == 0 && !kc_dlist_linked(b, link));
  kc_requires(b->index < kc_vec_len(&t->blocks)
              && kc_vec_get(&t->blocks, b->index) == b);
  kc_assigns(t->blocks, t->moves);

  struct kc__pool_block* last = kc_vec_pop(&t->blocks);

  if (last != b) {
    kc_vec_get(&t->blocks, b->index) = last;
    last->index = b->index;
  }

  ++t->moves;

  kc__pool_block_free(b);
}

// Lay out T for objects of SIZE bytes aligned to ALIGN, with two empty blocks.
static inline void
kc__pool_init(struct kc__pool* t, size_t size, size_t align) {
  kc_requires_valid(t);
  kc_assigns(*t);
  kc_ensures(kc__pool_valid_all(t) && t->len == 0 && t->nempty == 2);

  kc__pool_layout(t, size, align);
  t->blocks = kc_vec_new(struct kc__pool_vec);
  kc_dlist_init(&t->open);
  kc_dlist_init(&t->empty);

  for (int i = 0; i < 2; ++i) {
    kc_dlist_insert(&t->empty, kc__pool_grow(t), link);
  }

  t->nempty = 2;
}

// Open an empty block of T, which has no open block, keeping one empty block.
// Out of line, as it runs once a block, so allocating stays small to inline.
[[gnu::noinline, gnu::cold]] static struct kc__pool_block*
kc__pool_open(struct kc__pool* t) {
  kc_requires_valid(t);
  kc_requires(kc__pool_valid(t) && kc_dlist_is_empty(&t->open));
  kc_assigns(*t);
  kc_ensures(kc__pool_valid(t) && kc_dlist_first(&t->open) == kc_result);

  struct kc__pool_block* b;

  kc_dlist_pop(&t->empty, b, link);
  kc_dlist_insert(&t->open, b, link);

  if (--t->nempty == 0) {
    kc_dlist_insert(&t->empty, kc__pool_grow(t), link);
    t->nempty = 1;
  }

  return b;
}

// Allocate a slot of T: from the open block which last stopped being full,
// else from an empty block; a block it fills leaves the open list. Returns it
// uninitialized.
static inline void*
kc__pool_alloc(struct kc__pool* t, size_t size) {
  kc_requires_valid(t);
  kc_requires(kc__pool_valid(t) && size == t->size);
  kc_assigns(*t);
  kc_ensures(kc__pool_valid(t) && t->len == kc_old(t->len) + 1);

  struct kc__pool_block* b = kc_dlist_first(&t->open);

  if (kc_unlikely(b == nullptr)) {
    b = kc__pool_open(t);
  }

  size_t i = kc__pool_take(t, b);

  if (b->live == t->slots) {
    kc_dlist_remove(b, link);
  }

  ++t->len;

  void* p = kc__pool_slot(t, b, i, size);

  kc_mem_unpoison(p, size);
  return p;
}

// Free slot P of T, which is in use. A full block goes first among the open
// blocks; an emptied block is kept, or returned if two are kept.
static inline void
kc__pool_free(struct kc__pool* t, void* p, size_t size) {
  kc_requires_valid(t, p);
  kc_requires(kc__pool_valid(t) && size == t->size && t->len > 0);
  kc_assigns(*t);
  kc_ensures(kc__pool_valid(t) && t->len == kc_old(t->len) - 1);

  kc_requires(kc__pool_live(t, p, size));

  struct kc__pool_block* b = kc__pool_block_of(t, p);
  size_t i = kc__pool_index(t, p, size);
  bool full = b->live == t->slots;

  kc__pool_give(t, b, i);
  kc_mem_poison(p, size);
  --t->len;

  if (full) {
    kc_dlist_insert(&t->open, b, link);
  }

  if (b->live == 0) {
    kc_dlist_remove(b, link);

    if (t->nempty == 2) {
      kc__pool_release(t, b);
    } else {
      kc_dlist_insert(&t->empty, b, link);
      ++t->nempty;
    }
  }
}

// Statistics of a pool, for tuning and benchmarks.
struct kc_pool_stats {
  size_t len;                       // Objects live.
  size_t blocks, open, full, empty; // Blocks, and those in each state.
  size_t slots;                     // In a block.
  double fill;                      // Objects live per slot of the blocks.
  size_t bytes;                     // Allocated: blocks, their vector, core.
};

// Statistics of core pool T, in time linear in its blocks.
static inline struct kc_pool_stats
kc__pool_stats(const struct kc__pool* t) {
  kc_requires_valid(t);
  kc_requires(kc__pool_valid(t));
  kc_assigns();

  size_t n = kc_vec_len(&t->blocks);
  struct kc_pool_stats r = {
    .len = t->len,
    .blocks = n,
    .empty = t->nempty,
    .slots = t->slots,
    .fill = (double) t->len / (double) (n * t->slots),
    .bytes = n * t->bytes + kc_vec_cap(&t->blocks) * sizeof(void*) + sizeof(*t),
  };

  kc_vec_foreach(struct kc__pool_block* const* b, &t->blocks) {
    r.full += (*b)->live == t->slots;
  }

  r.open = n - r.full - r.empty;
  return r;
}

////////////////////////////////////////////////////////////////////////////////
// Iteration
//
// Over the vector of blocks, and word by word over each block's bitmap
// without its padding. The live count and count of blocks moved are recorded,
// and each slot is checked still in use, so debug builds find allocating or
// freeing during iteration where it changes what is visited: a slot freed
// before it is reached, or a block returned, moving another into its place.
// Only freeing and then allocating into the same slot is not found, which
// visits the new object as the old.

struct kc__pool_iter {
  const struct kc__pool* t;
  size_t size, len, moves;
  size_t k, w;   // Block and word visited.
  uint64_t bits; // Slots of word w in use and not yet visited.
};

// The slots in use in word W of block B of T, without padding.
static inline uint64_t
kc__pool_iter_word(const struct kc__pool* t, const struct kc__pool_block* b,
                   size_t w) {
  kc_requires_valid(t, b);
  kc_assigns();

  bool last = w + 1 == kc_words64(t->slots);

  return b->used[w] & ~(last ? kc_tail64(t->slots) : 0);
}

static inline struct kc__pool_iter
kc__pool_iter(const struct kc__pool* t, size_t size) {
  kc_requires_valid(t);
  kc_requires(kc__pool_valid(t) && size == t->size);
  kc_assigns();

  // T has a block: one is kept empty.
  return (struct kc__pool_iter) { .t = t,
                                  .size = size,
                                  .len = t->len,
                                  .moves = t->moves,
                                  .bits = kc__pool_iter_word(
                                    t, kc_vec_get(&t->blocks, 0), 0) };
}

// Whether I has a live object left, moving to the next word or block which
// has one.
static inline bool
kc__pool_iter_more(struct kc__pool_iter* i) {
  kc_requires_valid(i, i->t);

  // Not allocated or freed in since.
  kc_requires(i->t->len == i->len && i->t->moves == i->moves);
  kc_assigns(*i);

  size_t words = kc_words64(i->t->slots), n = kc_vec_len(&i->t->blocks);

  while (i->bits == 0 && i->k < n) {
    if (++i->w == words) {
      i->w = 0;

      if (++i->k == n) {
        break;
      }
    }

    i->bits = kc__pool_iter_word(i->t, kc_vec_get(&i->t->blocks, i->k), i->w);
  }

  return i->bits != 0;
}

static inline void*
kc__pool_iter_object(const struct kc__pool_iter* i) {
  kc_requires_valid(i, i->t);
  kc_requires(i->bits != 0 && i->k < kc_vec_len(&i->t->blocks));
  kc_assigns();

  struct kc__pool_block* b = kc_vec_get(&i->t->blocks, i->k);
  size_t s = i->w * 64 + kc_ctz64(i->bits);

  kc_requires(kc__pool_used(i->t, b, s)); // Not freed before it was reached.

  return kc__pool_slot(i->t, b, s, i->size);
}

static inline void
kc__pool_iter_next(struct kc__pool_iter* i) {
  kc_requires_valid(i);
  kc_requires(i->bits != 0);
  kc_assigns(i->bits);

  i->bits &= i->bits - 1;
}

////////////////////////////////////////////////////////////////////////////////
// Lifetime
//
// A core pool is allocated by the system, or in a region which destroys it
// unless it was destroyed before; destroying it gives its live objects to its
// drop.

// Give T's live objects to its drop, if any, and free every block, leaving T
// invalid but still marked as its region's, if so.
static inline void
kc__pool_destroy(struct kc__pool* t) {
  kc_requires_valid(t);
  kc_requires(kc__pool_valid(t));
  kc_assigns(*t);
  kc_ensures(!kc__pool_valid(t));

  if (t->drop != nullptr) {
    for (struct kc__pool_iter i = kc__pool_iter(t, t->size);
         kc__pool_iter_more(&i); kc__pool_iter_next(&i)) {
      t->drop(kc__pool_iter_object(&i));
    }
  }

  kc_vec_foreach(struct kc__pool_block** b, &t->blocks) {
    kc__pool_block_drop(*b);
  }

  kc_vec_destroy(&t->blocks);

  // Still held by its region, so it is never freed as the system's.
  *t = (struct kc__pool) { .attached = t->attached };
}

// Allocate and initialize a core pool, the handle of a declared pool, whose
// live objects are given to DROP, if any, when it is destroyed.
[[nodiscard]] static inline struct kc__pool*
kc__pool_new(size_t size, size_t align, void (*drop)(void*)) {
  kc_assigns();
  kc_ensures(kc__pool_valid_all(kc_result) && !kc_result->attached);

  struct kc__pool* t = kc__sys_check(kc_sys_malloc(struct kc__pool));

  kc__pool_init(t, size, align);
  t->drop = drop;
  return t;
}

// Destroy core pool T, if not destroyed before, as its region is.
static inline void
kc__pool_r_destructor(void* t) {
  kc_requires_valid(t);
  kc_assigns();

  if (kc__pool_valid(t)) {
    kc__pool_destroy(t);
  }
}

// Allocate a core pool in region R, as kc__pool_new, which destroys it.
[[nodiscard]] static inline struct kc__pool*
kc__pool_r_new(kc_region_t r, size_t size, size_t align, void (*drop)(void*)) {
  kc_requires_valid(r);
  kc_assigns();
  kc_ensures(kc__pool_valid_all(kc_result) && kc_result->attached);

  struct kc__pool* t
    = kc_r_new_struct(r, kc__pool_r_destructor, struct kc__pool);

  kc__pool_init(t, size, align);
  t->drop = drop;
  t->attached = true;
  return t;
}

// Destroy core pool T, and free it unless its region holds it.
static inline void
kc__pool_delete(struct kc__pool* t) {
  kc_requires_valid(t);
  kc_requires(kc__pool_valid(t));
  kc_assigns();

  bool attached = t->attached;

  kc__pool_destroy(t);

  if (!attached) {
    kc_sys_free(t);
  }
}

////////////////////////////////////////////////////////////////////////////////
// Declaration

// HAS is whether DTOR is given; DTOR runs on an object as it dies.
#define KC__POOL_DECL(NAME, T, HAS, ...)                                   \
  struct NAME {                                                            \
    struct kc__pool* core;                                                 \
                                                                           \
    /* Marks the object type for pool_foreach, in no space. */             \
    typeof(T)* kc__obj[0];                                                 \
  };                                                                       \
                                                                           \
  [[maybe_unused]] static inline void NAME##__drop(typeof(T)* x) {         \
    kc_requires_valid(x);                                                  \
                                                                           \
    __VA_OPT__(__VA_ARGS__(x);)                                            \
  }                                                                        \
                                                                           \
  /* DTOR for the core, which runs it on objects live when destroyed. */   \
  [[maybe_unused]] static void NAME##__drop_any(void* x) {                 \
    kc_requires_valid(x);                                                  \
                                                                           \
    NAME##__drop(x);                                                       \
  }                                                                        \
                                                                           \
  [[nodiscard, maybe_unused]] static inline struct NAME NAME##_new(void) { \
    return (struct NAME) {                                                 \
      .core = kc__pool_new(sizeof(T), alignof(T),                          \
                           (HAS) ? NAME##__drop_any : nullptr)             \
    };                                                                     \
  }                                                                        \
                                                                           \
  /* A pool in region R, destroyed with it unless destroyed before. */     \
  [[nodiscard, maybe_unused]] static inline struct NAME NAME##_r_new(      \
    kc_region_t r) {                                                       \
    kc_requires_valid(r);                                                  \
                                                                           \
    return (struct NAME) {                                                 \
      .core = kc__pool_r_new(r, sizeof(T), alignof(T),                     \
                             (HAS) ? NAME##__drop_any : nullptr)           \
    };                                                                     \
  }                                                                        \
                                                                           \
  /* An object of the pool, uninitialized. */                              \
  [[nodiscard, maybe_unused]] static inline typeof(T)* NAME##_alloc(       \
    struct NAME p) {                                                       \
    kc_requires_valid(p.core);                                             \
                                                                           \
    return kc__pool_alloc(p.core, sizeof(T));                              \
  }                                                                        \
                                                                           \
  /* Destroy object X of the pool, live, and free its slot. */             \
  [[maybe_unused]] static inline void NAME##_free(struct NAME p,           \
                                                  typeof(T)* x) {          \
    kc_requires_valid(p.core, x);                                          \
    kc_requires(kc__pool_live(p.core, x, sizeof(T)));                      \
                                                                           \
    NAME##__drop(x);                                                       \
    kc__pool_free(p.core, x, sizeof(T));                                   \
  }                                                                        \
                                                                           \
  [[maybe_unused]] static inline size_t NAME##_len(struct NAME p) {        \
    kc_requires_valid(p.core);                                             \
                                                                           \
    return p.core->len;                                                    \
  }                                                                        \
                                                                           \
  /* Destroy the live objects of the pool, and free it (its handle stays   \
     until its region, if any, is destroyed). */                           \
  [[maybe_unused]] static inline void NAME##_destroy(struct NAME p) {      \
    kc_requires_valid(p.core);                                             \
                                                                           \
    kc__pool_delete(p.core);                                               \
  }                                                                        \
                                                                           \
  /* Check every block of the pool, in linear time. */                     \
  [[maybe_unused]] static inline bool NAME##_valid(struct NAME p) {        \
    kc_assigns();                                                          \
                                                                           \
    return p.core != nullptr && kc__pool_valid_all(p.core);                \
  }                                                                        \
                                                                           \
  /* Statistics of the pool, in time linear in its blocks. */              \
  [[maybe_unused]] static inline struct kc_pool_stats NAME##_stats(        \
    struct NAME p) {                                                       \
    kc_requires_valid(p.core);                                             \
                                                                           \
    return kc__pool_stats(p.core);                                         \
  }                                                                        \
                                                                           \
  KC__DECL_END

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_POOL)
#define POOL_DECL    KC_POOL_DECL
#define pool_foreach kc_pool_foreach
#endif
