#include <stdalign.h>

#include "kc/gen.h"
#include "kc/pool.h"
#include "kc/test.h"

////////////////////////////////////////////////////////////////////////////////
// Layout

// For any size and alignment: at least 16 slots, aligned, after the header
// and bitmap and within the block; as many as fit; in the least block size.
TEST(pool, layout, r) {
  IGNORE(r);
  size_t align = (size_t) 1 << gen_range(int, 0, 6);
  size_t size = gen_range(size_t, 1, 4096);
  size = (size + align - 1) & ~(align - 1);

  struct kc__pool t;
  kc__pool_layout(&t, size, align);
  check(t.slots >= KC__POOL_MIN_SLOTS && t.size == size);
  check(t.offset % align == 0 && t.offset == kc__pool_offset(t.slots, align));
  check(t.offset >= (KC__POOL_COLORS - 1) * KC__POOL_LINE
                      + sizeof(struct kc__pool_block) + t.slots / 64 * 8);
  check(t.offset + t.slots * size <= t.bytes);
  check(!kc__pool_fits(t.slots + 1, size, align, t.bytes));
  check(is_pow2(t.bytes) && t.bytes >= KC_POOL_BLOCK_SIZE);
  check(t.bytes == KC_POOL_BLOCK_SIZE
        || !kc__pool_fits(KC__POOL_MIN_SLOTS, size, align, t.bytes / 2));
}

// Blocks at any of a few strides, 64 in a row, take every color, none more
// than twice its share.
TEST(pool, colors, r) {
  IGNORE(r);
  uintptr_t b = (uintptr_t) 1 << gen_range(int, 12, 22);
  uintptr_t stride = b * gen_range(uintptr_t, 1, 8);
  uintptr_t k = gen_range(uintptr_t, 0, UINTPTR_MAX / b / 2);
  size_t count[KC__POOL_COLORS] = {};

  range_foreach(uintptr_t j, 0UL, 64UL) {
    size_t c = kc__pool_color((void*) (k * b + j * stride));
    require(c < KC__POOL_COLORS);
    ++count[c];
  }

  array_foreach(size_t* c, KC__POOL_COLORS, count) {
    check(*c > 0 && *c <= 2 * 64 / KC__POOL_COLORS);
  }
}

// Every slot of a block maps back to the block and its index.
TEST(pool, slots, r) {
  IGNORE(r);
  struct kc__pool t;
  kc__pool_layout(&t, 24, alignof(uint64_t));
  struct kc__pool_block* b = kc__pool_block_new(&t);
  unsigned char* base = kc__pool_base(&t, b);
  check(b->pool == &t && b->live == 0);

  // The header is at its color's line, and its bitmap ends before the slots.
  check_eq((unsigned char*) b, base + kc__pool_color(base) * KC__POOL_LINE);
  check((unsigned char*) &b->used[words64(t.slots)] <= base + t.offset);

  range_foreach(size_t i, 0UL, t.slots) {
    void* p = kc__pool_slot(&t, b, i, t.size);
    require((uintptr_t) p % alignof(uint64_t) == 0);
    require(kc__pool_block_of(&t, p) == b
            && kc__pool_index(&t, p, t.size) == i);
  }

  check(kc__pool_block_valid(&t, b));

#ifndef NDEBUG
  unsigned char* s = kc__pool_slot(&t, b, 1, t.size);
  check_dies(IGNORE(kc__pool_index(&t, s + 1, t.size)));
  check_dies(IGNORE(kc__pool_index(&t, b->used, t.size)));
  check_dies(IGNORE(kc__pool_slot(&t, b, t.slots, t.size)));
  check_dies(IGNORE(kc__pool_index(&t, s, t.size + 8)));
#endif

  kc__pool_block_free(b);
}

// align_down rounds to the multiple below, and only for powers of two.
TEST(pool, align_down, r) {
  IGNORE(r);
  uintptr_t x = gen(uintptr_t);
  size_t a = (size_t) 1 << gen_range(int, 0, 20);
  uintptr_t d = (uintptr_t) align_down((void*) x, a);
  check(d % a == 0 && d <= x && x - d < a);
  check(is_pow2(1) && is_pow2(4096) && !is_pow2(0) && !is_pow2(12));

#ifndef NDEBUG
  check_dies(IGNORE(align_down((void*) x, 12)));
#endif
}

////////////////////////////////////////////////////////////////////////////////
// Slots

// Lay out T for a random size, from 1 to 512 bytes, aligned to 8.
static void
random_layout(struct kc__pool* t) {
  size_t size = (gen_range(size_t, 1, 512) + 7) & ~(size_t) 7;
  kc__pool_layout(t, size, 8);
}

// Random takes and gives agree with an array of the slots in use: take finds
// the lowest free slot.
TEST(pool, bitmap_model, r) {
  IGNORE(r);
  struct kc__pool t;
  random_layout(&t);
  struct kc__pool_block* b = kc__pool_block_new(&t);
  bool* used = kc__sys_check(sys_calloc_array(bool, t.slots));
  size_t live = 0, steps = gen_size(4 * t.slots);

  for (size_t k = 0; k < steps; ++k) {
    if (live < t.slots && (live == 0 || gen_range(int, 0, 2) > 0)) {
      size_t low = 0;

      while (used[low]) {
        ++low;
      }

      size_t i = kc__pool_take(&t, b);
      require_eq(i, low);
      used[i] = true;
      ++live;
    } else {
      size_t i = gen_range(size_t, 0, t.slots - 1);

      while (!used[i]) {
        i = (i + 1) % t.slots;
      }

      kc__pool_give(&t, b, i);
      used[i] = false;
      --live;
    }

    require(kc__pool_block_valid(&t, b));
    require_eq((size_t) b->live, live);
  }

  range_foreach(size_t i, 0UL, t.slots) {
    require_eq(kc__pool_used(&t, b, i), used[i]);

    if (used[i]) {
      kc__pool_give(&t, b, i);
    }
  }

  check(b->live == 0 && kc__pool_block_valid(&t, b));
  sys_free(used);
  kc__pool_block_free(b);
}

// A block fills in slot order and drains back; a full block cannot be taken
// from, nor a free slot given back.
TEST(pool, fill, r) {
  IGNORE(r);
  struct kc__pool t;
  random_layout(&t);
  struct kc__pool_block* b = kc__pool_block_new(&t);

  range_foreach(size_t i, 0UL, t.slots) {
    require_eq(kc__pool_take(&t, b), i);
  }

  check(b->live == t.slots && kc__pool_block_valid(&t, b));

#ifndef NDEBUG
  check_dies(IGNORE(kc__pool_take(&t, b)));
#endif

  range_foreach(size_t i, 0UL, t.slots) {
    kc__pool_give(&t, b, t.slots - 1 - i);
  }

  check(b->live == 0 && b->hint == 0 && kc__pool_block_valid(&t, b));

#ifndef NDEBUG
  check_dies(kc__pool_give(&t, b, 0));
#endif

  kc__pool_block_free(b);
}

// The invariant finds a wrong live count, a wrong block start, cleared
// padding, a hint above a free slot, and a block of another pool.
TEST(pool, block_valid, r) {
  IGNORE(r);
  struct kc__pool t, u;
  kc__pool_layout(&t, 24, 8);
  u = t;
  struct kc__pool_block* b = kc__pool_block_new(&t);

  for (int i = 0; i < 70; ++i) {
    IGNORE(kc__pool_take(&t, b));
  }

  require(kc__pool_block_valid(&t, b));
  check(!kc__pool_block_valid(&u, b) && !kc__pool_block_valid(&t, nullptr));

  ++b->live;
  check(!kc__pool_block_valid(&t, b));
  --b->live;

  b->base += t.bytes;
  check(!kc__pool_block_valid(&t, b));
  b->base -= t.bytes;

  size_t w = words64(t.slots) - 1;
  uint64_t pad = b->used[w];
  b->used[w] = 0;
  check(!kc__pool_block_valid(&t, b));
  b->used[w] = pad;

  b->hint = 2; // Word 1 has free slots: 70 taken.
  check(!kc__pool_block_valid(&t, b));
  b->hint = 1;
  check(kc__pool_block_valid(&t, b));

  for (size_t i = 0; i < 70; ++i) {
    kc__pool_give(&t, b, i);
  }

  kc__pool_block_free(b);
}

////////////////////////////////////////////////////////////////////////////////
// Pool

// The blocks of T.
static size_t
blocks(const struct kc__pool* t) {
  return vec_len(&t->blocks);
}

// Random allocations and frees, over several blocks, agree with an array of
// the live objects, each holding its own id, so none overlap or move.
TEST(pool, model, r) {
  IGNORE(r);
  struct kc__pool t;
  size_t size = (gen_range(size_t, 1, 256) + 7) & ~(size_t) 7;
  kc__pool_init(&t, size, 8);
  require(kc__pool_valid_all(&t) && blocks(&t) == 2);

  size_t max = 3 * t.slots, n = 0, steps = gen_size(6 * t.slots);
  unsigned char** live = kc__sys_check(sys_malloc_array(unsigned char*, max));

  for (size_t k = 0; k < steps; ++k) {
    if (n < max && (n == 0 || gen_range(int, 0, 2) > 0)) {
      live[n] = kc__pool_alloc(&t, size);
      memset(live[n], (int) (k & 0xff), size);
      ++n;
    } else {
      size_t i = gen_range(size_t, 0, n - 1);
      kc__pool_free(&t, live[i], size);
      live[i] = live[--n];
    }

    require(kc__pool_valid_all(&t));
    require_eq(t.len, n);
  }

  // Every object still holds the byte it was filled with.
  range_foreach(size_t i, 0UL, n) {
    range_foreach(size_t j, 1UL, size) {
      require_eq(live[i][j], live[i][0]);
    }

    kc__pool_free(&t, live[i], size);
  }

  check(kc__pool_valid_all(&t) && t.len == 0 && blocks(&t) <= 2);
  sys_free(live);
  kc__pool_destroy(&t);
}

// Allocating and freeing at a block's boundary keeps the same blocks: the
// emptied block is kept, as the second empty one.
TEST(pool, band, r) {
  IGNORE(r);
  struct kc__pool t;
  kc__pool_init(&t, 64, 8);
  void** full = kc__sys_check(sys_malloc_array(void*, t.slots));

  range_foreach(size_t i, 0UL, t.slots) {
    full[i] = kc__pool_alloc(&t, 64);
  }

  // Crossing into the spare empty block allocates a new spare, once; after
  // that, the boundary moves between the two kept empty blocks.
  kc__pool_free(&t, kc__pool_alloc(&t, 64), 64);
  size_t n = blocks(&t);

  for (int k = 0; k < 1000; ++k) {
    void* p = kc__pool_alloc(&t, 64);
    require_eq(blocks(&t), n);
    kc__pool_free(&t, p, 64);
    require(blocks(&t) == n && kc__pool_valid_all(&t));
  }

  range_foreach(size_t i, 0UL, t.slots) {
    kc__pool_free(&t, full[i], 64);
  }

  sys_free(full);
  kc__pool_destroy(&t);
}

// Freeing everything returns all but two empty blocks.
TEST(pool, release, r) {
  IGNORE(r);
  struct kc__pool t;
  kc__pool_init(&t, 32, 8);
  size_t n = 10 * t.slots;
  void** ps = kc__sys_check(sys_malloc_array(void*, n));

  range_foreach(size_t i, 0UL, n) {
    ps[i] = kc__pool_alloc(&t, 32);
  }

  check(blocks(&t) >= 11);

  range_foreach(size_t i, 0UL, n) {
    kc__pool_free(&t, ps[n - 1 - i], 32);
  }

  check(blocks(&t) == 2 && t.nempty == 2 && kc__pool_valid_all(&t));
  sys_free(ps);
  kc__pool_destroy(&t);
}

// A block which stops being full goes first among the open blocks, so the
// next allocation fills its hole.
TEST(pool, order, r) {
  IGNORE(r);
  struct kc__pool t;
  kc__pool_init(&t, 64, 8);
  size_t n = 3 * t.slots;
  unsigned char** ps = kc__sys_check(sys_malloc_array(unsigned char*, n));

  range_foreach(size_t i, 0UL, n) {
    ps[i] = kc__pool_alloc(&t, 64);
  }

  // Free one slot of the first, full, block: the next object takes it.
  struct kc__pool_block* b = kc__pool_block_of(&t, ps[5]);
  require(b->live == t.slots);
  kc__pool_free(&t, ps[5], 64);
  check_eq(dlist_first(&t.open), b);
  check_eq((unsigned char*) kc__pool_alloc(&t, 64), ps[5]);

  range_foreach(size_t i, 0UL, n) {
    kc__pool_free(&t, ps[i], 64);
  }

  sys_free(ps);
  kc__pool_destroy(&t);
}

// A full block is in no list, only the vector: freeing in it and filling it
// again links and unlinks it at the head of the open list.
TEST(pool, full_unlinked, r) {
  IGNORE(r);
  struct kc__pool t;
  kc__pool_init(&t, 64, 8);
  size_t n = 2 * t.slots;
  unsigned char** ps = kc__sys_check(sys_malloc_array(unsigned char*, n));

  range_foreach(size_t i, 0UL, n) {
    ps[i] = kc__pool_alloc(&t, 64);
  }

  struct kc__pool_block* b = kc__pool_block_of(&t, ps[0]);
  struct kc__pool_block* c = kc__pool_block_of(&t, ps[t.slots]);

  require(b->live == t.slots && c->live == t.slots && b != c);
  check(!dlist_linked(b, link) && !dlist_linked(c, link));
  check(dlist_is_empty(&t.open));

  // C opens and fills again, leaving B untouched.
  kc__pool_free(&t, ps[t.slots + 3], 64);
  check(dlist_first(&t.open) == c && dlist_next(c, link) == nullptr);
  check_eq((unsigned char*) kc__pool_alloc(&t, 64), ps[t.slots + 3]);
  check(!dlist_linked(c, link) && dlist_is_empty(&t.open));
  check(kc__pool_valid_all(&t));

  range_foreach(size_t i, 0UL, n) {
    kc__pool_free(&t, ps[i], 64);
  }

  sys_free(ps);
  kc__pool_destroy(&t);
}

// Releasing a block moves the last block into its place in the vector.
TEST(pool, release_moves, r) {
  IGNORE(r);
  struct kc__pool t;
  kc__pool_init(&t, 32, 8);
  size_t n = 4 * t.slots;
  void** ps = kc__sys_check(sys_malloc_array(void*, n));

  range_foreach(size_t i, 0UL, n) {
    ps[i] = kc__pool_alloc(&t, 32);
  }

  // Keep a second empty block, then empty the first full block: it is
  // returned.
  kc__pool_free(&t, kc__pool_alloc(&t, 32), 32);

  struct kc__pool_block* b = kc__pool_block_of(&t, ps[0]);
  struct kc__pool_block* last = *vec_back(&t.blocks);
  size_t k = b->index, len = vec_len(&t.blocks);

  require(t.nempty == 2 && b != last);

  range_foreach(size_t i, 0UL, t.slots) {
    kc__pool_free(&t, ps[i], 32);
  }

  check(t.nempty == 2 && kc__pool_valid_all(&t));
  check_eq(vec_len(&t.blocks), len - 1);
  check(vec_get(&t.blocks, k) == last && last->index == k);

  range_foreach(size_t i, t.slots, n) {
    kc__pool_free(&t, ps[i], 32);
  }

  sys_free(ps);
  kc__pool_destroy(&t);
}

// The full check finds a block at the wrong index, or a full block linked,
// or one not full unlinked.
TEST(pool, valid_all, r) {
  IGNORE(r);
  struct kc__pool t;
  kc__pool_init(&t, 64, 8);
  size_t n = t.slots + 1;
  void** ps = kc__sys_check(sys_malloc_array(void*, n));

  range_foreach(size_t i, 0UL, n) {
    ps[i] = kc__pool_alloc(&t, 64);
  }

  struct kc__pool_block* full = kc__pool_block_of(&t, ps[0]);
  struct kc__pool_block* open = kc__pool_block_of(&t, ps[n - 1]);

  require(kc__pool_valid_all(&t) && full->live == t.slots);
  ++full->index;
  check(!kc__pool_valid_all(&t));
  --full->index;

  dlist_insert(&t.open, full, link);
  check(!kc__pool_valid_all(&t));
  dlist_remove(full, link);

  dlist_remove(open, link);
  check(!kc__pool_valid_all(&t));
  dlist_insert(&t.open, open, link);
  check(kc__pool_valid_all(&t));

  range_foreach(size_t i, 0UL, n) {
    kc__pool_free(&t, ps[i], 64);
  }

  sys_free(ps);
  kc__pool_destroy(&t);
}

// From test/pool_source.c: blocks of its source out, and a pool from it.
extern size_t pool_source_out, pool_source_got;
struct kc__pool*
pool_source_new(size_t size, size_t align);

// A pool keeps the block source of the file which made it: growing and
// destroying it here, with the default source, uses that file's.
TEST(pool, source_kept, r) {
  IGNORE(r);
  size_t out = pool_source_out, got = pool_source_got;
  struct kc__pool* t = pool_source_new(32, 8);
  size_t n = 3 * t->slots;
  void** ps = kc__sys_check(sys_malloc_array(void*, n));

  range_foreach(size_t i, 0UL, n) {
    ps[i] = kc__pool_alloc(t, 32);
  }

  check(pool_source_got - got == vec_len(&t->blocks)
        && vec_len(&t->blocks) > 2);
  check_eq(pool_source_out - out, vec_len(&t->blocks));

  range_foreach(size_t i, 0UL, n) {
    kc__pool_free(t, ps[i], 32);
  }

  kc__pool_delete(t);
  check_eq(pool_source_out, out);
  sys_free(ps);
}

// A source giving a block not aligned to its size panics, in every build.
// Regression: the array was not aligned, so half a block into it sometimes
// was aligned to the block.
alignas(1 << 16) static unsigned char misaligned[1 << 16];

static void*
misaligned_get(size_t b) {
  return misaligned + b / 2;
}

TEST(pool, source_misaligned, r) {
  IGNORE(r);
  struct kc__pool t;
  kc__pool_layout(&t, 32, 8);
  require(t.bytes <= sizeof(misaligned) / 2);
  t.get = misaligned_get;
  check_dies(IGNORE(kc__pool_block_new(&t)));
}

// Freeing twice, a slot of another pool, or a pointer within a slot fails.
TEST(pool, misuse, r) {
  IGNORE(r);
#ifndef NDEBUG
  struct kc__pool t, u;
  kc__pool_init(&t, 32, 8);
  kc__pool_init(&u, 32, 8);
  unsigned char* p = kc__pool_alloc(&t, 32);
  unsigned char* q = kc__pool_alloc(&u, 32);
  unsigned char* x = kc__pool_alloc(&t, 32);

  check_dies(kc__pool_free(&t, q, 32));
  check_dies(kc__pool_free(&t, p + 8, 32));
  check_dies(kc__pool_free(&t, p, 64));
  kc__pool_free(&t, p, 32);
  check_dies(kc__pool_free(&t, p, 32));

  kc__pool_free(&t, x, 32);
  kc__pool_free(&u, q, 32);
  kc__pool_destroy(&t);
  kc__pool_destroy(&u);
#endif
}

// Destroying frees every block, live objects too (sanitizers find leaks).
TEST(pool, destroy_live, r) {
  IGNORE(r);
  struct kc__pool t;
  kc__pool_init(&t, 48, 16);

  for (size_t i = 0; i < 3 * t.slots; ++i) {
    IGNORE(kc__pool_alloc(&t, 48));
  }

  kc__pool_destroy(&t);
  check(!kc__pool_valid(&t));
}

////////////////////////////////////////////////////////////////////////////////
// Declared pools

struct item {
  size_t id;
  double weight;
};

POOL_DECL(item_pool, struct item);

static size_t drops;

static void
drop(struct item* x) {
  ++drops;
  x->id = SIZE_MAX;
}

POOL_DECL(dropped_pool, struct item, drop);

// A drop which ends a death test's child as if it survived, once armed.
static bool armed;

static void
quit(struct item* x) {
  IGNORE(x);

  if (armed) {
    _Exit(0);
  }
}

POOL_DECL(quit_pool, struct item, quit);

// An object freeing another of its pool when dropped, which it may not.
struct parent {
  struct parent* child;
};

static struct parent_pool* parents;

static void
orphan(struct parent* x);

POOL_DECL(parent_pool, struct parent, orphan);

static void
orphan(struct parent* x) {
  if (x->child != nullptr) {
    parent_pool_free(*parents, x->child);
  }
}

// Destroying a pool whose drop frees in it fails, in either order of the
// objects.
TEST(pool, drop_frees, r) {
  IGNORE(r);
#ifndef NDEBUG
  struct parent_pool p = parent_pool_new();
  struct parent* a = parent_pool_alloc(p);
  struct parent* b = parent_pool_alloc(p);

  parents = &p;
  *a = (struct parent){ .child = b };
  *b = (struct parent){};
  check_dies(parent_pool_destroy(p));

  *a = (struct parent){};
  *b = (struct parent){ .child = a };
  check_dies(parent_pool_destroy(p));

  b->child = nullptr;
  parent_pool_destroy(p);
#endif
}

// Regression: freeing ran the drop before checking the object was live and
// the pool's, so a double free dropped it twice before failing.
TEST(pool, free_checks_first, r) {
  IGNORE(r);
#ifndef NDEBUG
  struct quit_pool p = quit_pool_new(), q = quit_pool_new();
  struct item* x = quit_pool_alloc(p);
  struct item* y = quit_pool_alloc(p);

  quit_pool_free(p, y);
  check_dies({
    armed = true;
    quit_pool_free(p, y);
  });

  check_dies({
    armed = true;
    quit_pool_free(q, x);
  });

  quit_pool_free(p, x);
  quit_pool_destroy(p);
  quit_pool_destroy(q);
#endif
}

// Random allocations and frees agree with an array of the live objects, and
// pool_foreach visits each of them once.
TEST(pool, typed_model, r) {
  IGNORE(r);
  enum { MAX = 2000 };
  struct item_pool p = item_pool_new();
  struct item** live = kc__sys_check(sys_malloc_array(struct item*, MAX));
  bool* seen = kc__sys_check(sys_calloc_array(bool, MAX));
  size_t n = 0, steps = gen_size(4 * MAX);

  for (size_t k = 0; k < steps; ++k) {
    if (n < MAX && (n == 0 || gen_range(int, 0, 2) > 0)) {
      live[n] = item_pool_alloc(p);
      *live[n] = (struct item){ .id = n, .weight = (double) k };
      ++n;
    } else {
      size_t i = gen_range(size_t, 0, n - 1);
      item_pool_free(p, live[i]);

      // Move the last object into the hole, unless the freed one was last.
      if (i != --n) {
        live[i] = live[n];
        live[i]->id = i;
      }
    }

    require_eq(item_pool_len(p), n);
  }

  require(item_pool_valid(p));
  size_t visits = 0;

  pool_foreach(struct item* x, p) {
    require(x->id < n && live[x->id] == x && !seen[x->id]);
    seen[x->id] = true;
    ++visits;
  }

  check_eq(visits, n);
  sys_free(seen);
  sys_free(live);
  item_pool_destroy(p);
}

// The destructor runs on each freed object, and on each live one at destroy.
TEST(pool, destructor, r) {
  IGNORE(r);
  struct dropped_pool p = dropped_pool_new();
  struct item* xs[300];

  range_foreach(size_t i, 0UL, 300UL) {
    xs[i] = dropped_pool_alloc(p);
    xs[i]->id = i;
  }

  drops = 0;

  range_foreach(size_t i, 0UL, 100UL) {
    dropped_pool_free(p, xs[i]);
  }

  check_eq(drops, 100UL);
  dropped_pool_destroy(p);
  check_eq(drops, 300UL);
}

////////////////////////////////////////////////////////////////////////////////
// Pools in regions

// A pool in a region is destroyed with it: each object is dropped once, when
// freed or when the region is destroyed (sanitizers find leaked blocks).
TEST(pool, region, r) {
  IGNORE(r);
  region_t reg = r_create();
  struct dropped_pool p = dropped_pool_r_new(reg);
  size_t n = gen_size(3000), freed = 0;
  struct item** xs = kc__sys_check(sys_malloc_array(struct item*, n + 1));

  require(p.core->attached && dropped_pool_valid(p));
  drops = 0;

  range_foreach(size_t i, 0UL, n) {
    xs[i] = dropped_pool_alloc(p);
    xs[i]->id = i;

    if (gen_bool()) {
      dropped_pool_free(p, xs[i]);
      ++freed;
    }
  }

  require_eq(dropped_pool_len(p), n - freed);
  require_eq(drops, freed);
  r_destroy(reg);
  check_eq(drops, n);
  sys_free(xs);
}

// A pool destroyed before its region drops its objects then, and the region
// leaves it; its handle stays the region's, so destroying it again fails.
TEST(pool, region_early, r) {
  IGNORE(r);
  region_t reg = r_create();
  struct dropped_pool p = dropped_pool_r_new(reg);
  struct dropped_pool q = dropped_pool_r_new(reg);

  drops = 0;

  range_foreach(size_t i, 0UL, 100UL) {
    dropped_pool_alloc(p)->id = i;
    dropped_pool_alloc(q)->id = i;
  }

  dropped_pool_destroy(p);
  check_eq(drops, 100UL);
  check(p.core->attached && !kc__pool_valid(p.core));

#ifndef NDEBUG
  check_dies(dropped_pool_destroy(p));
  check_dies(IGNORE(dropped_pool_alloc(p)));
#endif

  r_destroy(reg);
  check_eq(drops, 200UL);
}

// A pool without a destructor in a subregion goes with its parent.
TEST(pool, subregion, r) {
  IGNORE(r);
  region_t reg = r_create();
  region_t sub = r_create_subregion(reg, 1);
  struct item_pool p = item_pool_r_new(sub);

  range_foreach(size_t i, 0UL, 1000UL) {
    item_pool_alloc(p)->id = i;
  }

  check(item_pool_valid(p) && item_pool_len(p) == 1000);
  r_destroy(reg);
}

// Objects of a type aligned beyond the block header are aligned.
struct wide {
  alignas(32) unsigned char b[40];
};

POOL_DECL(wide_pool, struct wide);

TEST(pool, aligned, r) {
  IGNORE(r);
  struct wide_pool p = wide_pool_new();

  for (int i = 0; i < 100; ++i) {
    struct wide* w = wide_pool_alloc(p);
    require((uintptr_t) w % 32 == 0);
    memset(w->b, i, sizeof(w->b));
  }

  check(wide_pool_valid(p));
  wide_pool_destroy(p);
}

// Allocating or freeing during pool_foreach fails.
TEST(pool, foreach_misuse, r) {
  IGNORE(r);
#ifndef NDEBUG
  struct item_pool p = item_pool_new();
  struct item* x = item_pool_alloc(p);
  struct item* y = item_pool_alloc(p);
  IGNORE(y);

  check_dies(pool_foreach(struct item* i, p) {
    IGNORE(i);
    IGNORE(item_pool_alloc(p));
  });

  check_dies(pool_foreach(struct item* i, p) {
    if (i == x) {
      item_pool_free(p, x);
    }
  });

  item_pool_destroy(p);
#endif
}

// Freeing then allocating during pool_foreach keeps the length, but fails
// where it changes what is visited: a slot freed before it is reached, or a
// block returned, moving another into its place.
TEST(pool, foreach_free_alloc, r) {
  IGNORE(r);
#ifndef NDEBUG
  struct item_pool p = item_pool_new();
  size_t s = p.core->slots, n = 6 * s;
  struct item** xs = kc__sys_check(sys_malloc_array(struct item*, n));

  range_foreach(size_t i, 0UL, n) {
    xs[i] = item_pool_alloc(p);
  }

  // The blocks of xs[0] and xs[s] are open, the latter first, so allocating
  // takes a slot of its, not one freed in the former.
  item_pool_free(p, xs[s - 1]);
  item_pool_free(p, xs[2 * s - 1]);

  check_dies(pool_foreach(struct item* i, p) {
    if (i == xs[0]) {
      item_pool_free(p, xs[1]);
      IGNORE(item_pool_alloc(p));
    }
  });

  // Empty the blocks of xs[4s], kept, and xs[0], returned: the empty block
  // last in the vector takes its place, so the block of xs[5s] is last.
  range_foreach(size_t j, 4 * s, 5 * s) {
    item_pool_free(p, xs[j]);
  }

  range_foreach(size_t j, 0UL, s - 1) {
    item_pool_free(p, xs[j]);
  }

  struct kc__pool_block *a = kc__pool_block_of(p.core, xs[2 * s]),
                        *b = kc__pool_block_of(p.core, xs[3 * s]),
                        *c = kc__pool_block_of(p.core, xs[5 * s]);

  require(p.core->nempty == 2 && *vec_back(&p.core->blocks) == c);
  require(a->index < b->index && b->index < c->index);

  // Reaching the block of xs[3s], returning the visited block of xs[2s]
  // moves that of xs[5s] behind the walk, unvisited.
  check_dies(pool_foreach(struct item* i, p) {
    if (i == xs[3 * s]) {
      range_foreach(size_t j, 2 * s, 3 * s) {
        item_pool_free(p, xs[j]);
      }

      for (size_t j = 0; j < s; ++j) {
        IGNORE(item_pool_alloc(p));
      }
    }
  });

  item_pool_destroy(p);
  sys_free(xs);
#endif
}

// Regression: the pool was a struct holding its lists' heads, which its
// blocks point back to, so returning it by value left them pointing at the
// old copy. A pool is a handle: copies, passed or returned, are one pool.
static struct item*
make(struct item_pool p, size_t id) {
  struct item* x = item_pool_alloc(p);
  x->id = id;
  return x;
}

static struct item_pool
pass(struct item_pool p) {
  return p;
}

TEST(pool, handle, r) {
  IGNORE(r);
  struct item_pool p = item_pool_new(), q = pass(p);
  struct item* xs[200];

  range_foreach(size_t i, 0UL, 200UL) {
    xs[i] = make(i % 2 ? p : q, i);
  }

  check(item_pool_len(p) == 200 && item_pool_len(q) == 200);
  check(item_pool_valid(p) && item_pool_valid(q));

  range_foreach(size_t i, 0UL, 200UL) {
    item_pool_free(i % 2 ? q : p, xs[i]);
  }

  check(item_pool_len(p) == 0 && item_pool_valid(q));
  item_pool_destroy(q);
}

#if KC_MEM_ANNOTATE
// Slots not in use are inaccessible: never allocated, or freed.
TEST(pool, annotate, r) {
  IGNORE(r);
  struct item_pool p = item_pool_new();
  struct item* x = item_pool_alloc(p);
  struct item* y = item_pool_alloc(p);
  volatile size_t* id = &x->id;

  *id = 1;
  check_eq(*id, 1UL);
  check_dies(IGNORE(((volatile struct item*) y)[1].id));

  item_pool_free(p, x);
  check_dies(IGNORE(*id));

  // Allocated again, the slot is accessible.
  check_eq(item_pool_alloc(p), x);
  *id = 2;
  check_eq(*id, 2UL);
  item_pool_destroy(p);
}
#endif

// After random allocations and frees, the statistics agree with the blocks:
// each open, full or empty, filled by the objects live.
TEST(pool, stats, r) {
  IGNORE(r);
  struct item_pool p = item_pool_new();
  size_t max = gen_size(3000) + 1, n = 0;
  struct item** live = kc__sys_check(sys_malloc_array(struct item*, max));

  for (size_t k = 0, steps = gen_size(4 * max); k < steps; ++k) {
    if (n < max && (n == 0 || gen_range(int, 0, 2) > 0)) {
      live[n++] = item_pool_alloc(p);
    } else {
      size_t i = gen_range(size_t, 0, n - 1);
      item_pool_free(p, live[i]);
      live[i] = live[--n];
    }
  }

  struct kc__pool* t = p.core;
  struct kc_pool_stats s = item_pool_stats(p);
  size_t full = 0;

  vec_foreach(struct kc__pool_block** b, &t->blocks) {
    full += (*b)->live == t->slots;
  }

  check(s.len == n && s.blocks == vec_len(&t->blocks) && s.slots == t->slots);
  check(s.full == full && s.empty == t->nempty);
  check_eq(s.open, dlist_len(&t->open, link));
  check_eq(s.open + s.full + s.empty, s.blocks);
  check_eq(s.fill, (double) n / (double) (s.blocks * s.slots));
  check(s.bytes >= s.blocks * t->bytes + sizeof(*t));

  sys_free(live);
  item_pool_destroy(p);
}
