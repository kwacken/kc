#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// hmap.h - A hash map in the style of boost::unordered_flat_map.
//
// A map is declared once, binding its key type to its hash and equality:
//
// HMAP_DECL(word_count, string_t, int);            // defaults from the key
// HMAP_DECL(point_map, struct point, int, point_hash, point_eq);
// HSET_DECL(seen, struct node*);                    // a set: keys only
//
// Parameters of HMAP_DECL(NAME, K, V[, HASH, EQ]) and HSET_DECL(NAME, K[,
// HASH, EQ]):
//   - NAME :: The map type, struct NAME, and prefix of its functions.
//   - K    :: The key type.
//   - V    :: The value type.
//   - HASH :: uint64_t (*)(const K*), well mixed in every bit (hash.h).
//   - EQ   :: bool (*)(const K*, const K*), true for keys with equal hashes.
//   HASH and EQ default for integer, pointer (by address) and string_t keys;
//   other keys must give both, or the declaration does not compile. char*
//   keys have no default, as an address is rarely what is meant: use string_t.
//
////////////////////////////////////////////////////////////////////////////////

#include <stdint.h>
#include <string.h>

#ifdef __SSE2__
#include <emmintrin.h>
#endif

#include "prelude.h"
#include "error.h"
#include "hash.h"
#include "str.h"
#include "sum.h"

// Declare the map NAME from keys K to values V, hashed by HASH and compared by
// EQ, which default by the key type.
#define KC_HMAP_DECL(NAME, K, V, ...)                      \
  KC__HMAP_DECL(NAME, K, (typeof(V) val;),                 \
                KC__HMAP_FNS(K __VA_OPT__(, __VA_ARGS__))) \
  KC__HMAP_MAP(NAME, K, V)

// Iterate over the entries of the map or set at M, setting VAR (which may be
// a declaration) to each, a struct NAME_entry*. The body may erase the
// current entry, but no other, and may not insert; debug builds check both.
/////
// hmap_foreach(auto e, &wc) printf(string_fmt ": %d\n", string_fmt_arg(e->key),
// e->val);
#define kc_hmap_foreach(VAR, M)                                              \
  KC__FOREACH(VAR,                                                           \
              (typeof(*(M)->kc__entry[0])*) kc__hmap_iter_entry(&kc__fe_it), \
              (struct kc__hmap_iter kc__fe_it                                \
               = kc__hmap_iter(&(M)->core, sizeof(*(M)->kc__entry[0]))),     \
              kc__hmap_iter_more(&kc__fe_it), kc__hmap_iter_next(&kc__fe_it))

// Declare the set NAME of keys K, as a map without values.
#define KC_HSET_DECL(NAME, K, ...)                                      \
  KC__HMAP_DECL(NAME, K, (), KC__HMAP_FNS(K __VA_OPT__(, __VA_ARGS__))) \
  KC__HMAP_SET(NAME, K)

////////////////////////////////////////////////////////////////////////////////
// Private

// Slots per group, and the bytes of a group's metadata word: one per slot,
// then the overflow byte.
static constexpr size_t KC__HMAP_SLOTS = 15;
static constexpr size_t KC__HMAP_WORD = 16;

// The part of a map without key or value types.
struct kc__hmap {
  // One allocation, never null (a new map has a group): the metadata words,
  // then the entries.
  unsigned char* mem;
  size_t mask; // The number of groups, a power of two, minus one.
  size_t len;  // Entries stored.
  // Inserts before growing: the maximum load, lowered by erasing from
  // overflowed groups.
  size_t left;
  size_t adds; // Entries ever inserted, so iteration finds an insert.
};

// The entries of core map T: after its metadata words.
#define kc__hmap_entries(T) ((T)->mem + ((T)->mask + 1) * KC__HMAP_WORD)

////////////////////////////////////////////////////////////////////////////////
// Hash
//
// A hash H is split in two, without overlap: its low byte is its tag, kept in
// the metadata of its slot, and the bits above select its first group.

// The metadata byte of a slot that holds no entry.
static constexpr unsigned char KC__HMAP_EMPTY = 0;

// The tag of H: its low byte, with 0 moved to 8 so that no tag is EMPTY. The
// low 3 bits are kept, as they choose the overflow bit.
static inline unsigned char
kc__hmap_tag(uint64_t h) {
  kc_assigns();
  kc_ensures(kc_result != KC__HMAP_EMPTY && kc_result % 8 == h % 8);

  unsigned char b = (unsigned char) h;
  return (unsigned char) (b | (b == 0) << 3);
}

// The first group probed for H in core map T.
static inline size_t
kc__hmap_group(const struct kc__hmap* t, uint64_t h) {
  kc_requires_valid(t);
  kc_assigns();
  kc_ensures(kc_result <= t->mask);

  return (size_t) (h >> 8) & t->mask;
}

////////////////////////////////////////////////////////////////////////////////
// Match
//
// The slots of a group whose metadata byte is B, as bits 0 to 14 of a mask:
// the slots holding a tag, or EMPTY. The overflow byte never matches.

static constexpr uint32_t KC__HMAP_SLOT_BITS = (1U << KC__HMAP_SLOTS) - 1;

// By integer operations on two 64-bit halves of the word W.
static inline uint32_t
kc__hmap_match_portable(const unsigned char* w, unsigned char b) {
  kc_requires_valid(w);
  kc_assigns();
  kc_ensures(kc_result <= KC__HMAP_SLOT_BITS);

  // Bytes equal to B become 0, and the zero bytes are gathered.
  const uint64_t ones = 0x0101010101010101ULL;
  uint64_t lo = kc_load_le64(w) ^ (ones * b);
  uint64_t hi = kc_load_le64(w + 8) ^ (ones * b);
  uint32_t m = kc_byte_mask(kc_zero_bytes(lo))
               | (uint32_t) kc_byte_mask(kc_zero_bytes(hi)) << 8;
  return m & KC__HMAP_SLOT_BITS;
}

#ifdef __SSE2__
// By comparing all 16 bytes of W at once; W is aligned to its 16 bytes.
static inline uint32_t
kc__hmap_match_sse2(const unsigned char* w, unsigned char b) {
  kc_requires_valid(w);
  kc_requires((uintptr_t) w % KC__HMAP_WORD == 0);
  kc_assigns();
  kc_ensures(kc_result <= KC__HMAP_SLOT_BITS);

  // Through void*: W is aligned (above), which a cast cannot show.
  __m128i v = _mm_load_si128((const void*) w);
  __m128i e = _mm_cmpeq_epi8(v, _mm_set1_epi8((char) b));
  return (uint32_t) _mm_movemask_epi8(e) & KC__HMAP_SLOT_BITS;
}
#endif

static inline uint32_t
kc__hmap_match(const unsigned char* w, unsigned char b) {
  kc_requires_valid(w);
  kc_requires((uintptr_t) w % KC__HMAP_WORD == 0);
  kc_assigns();
  kc_ensures(kc_result <= KC__HMAP_SLOT_BITS);

#ifdef __SSE2__
  return kc__hmap_match_sse2(w, b);
#else
  return kc__hmap_match_portable(w, b);
#endif
}

////////////////////////////////////////////////////////////////////////////////
// Probe
//
// The groups probed for a hash: its first group, then steps of 1, 2, 3, ...
// groups. The offsets are the triangular numbers, which modulo a power of two
// visit every group once, so a probe finds a free slot if the map has one.

struct kc__hmap_probe {
  size_t group, step;
};

// Start probing core map T for H.
static inline struct kc__hmap_probe
kc__hmap_probe(const struct kc__hmap* t, uint64_t h) {
  kc_requires_valid(t);
  kc_assigns();

  return (struct kc__hmap_probe) { kc__hmap_group(t, h), 0 };
}

// Move P to its next group in core map T. Each group is visited once in the
// first mask + 1 groups, so there is no next after them.
static inline void
kc__hmap_probe_next(struct kc__hmap_probe* p, const struct kc__hmap* t) {
  kc_requires_valid(p, t);
  kc_requires(p->step < t->mask);
  kc_assigns(*p);

  p->group = (p->group + ++p->step) & t->mask;
}

////////////////////////////////////////////////////////////////////////////////
// Operations
//
// On a core map T of entries of ES bytes. A key is compared with an entry by
// EQ(key, entry), which a declared map passes as a constant, so it is inlined.

typedef bool (*kc__hmap_eq_t)(const void* key, const void* entry);

// The hash of an entry's key, to move entries without comparing keys.
typedef uint64_t (*kc__hmap_hash_t)(const void* entry);

// The share of slots filled before the map grows: 7/8.
static constexpr size_t KC__HMAP_LOAD_NUM = 7;
static constexpr size_t KC__HMAP_LOAD_DEN = 8;

// The entries GROUPS groups hold before growing: 7/8 of their slots, rounded
// down, computed without overflow.
static inline size_t
kc__hmap_load(size_t groups) {
  kc_requires(groups <= SIZE_MAX / KC__HMAP_SLOTS);
  kc_assigns();

  size_t n = groups * KC__HMAP_SLOTS;
  return n / KC__HMAP_LOAD_DEN * KC__HMAP_LOAD_NUM
         + n % KC__HMAP_LOAD_DEN * KC__HMAP_LOAD_NUM / KC__HMAP_LOAD_DEN;
}

// Check the invariant of core map T, in constant time: it has memory and a
// power of two groups, and its entries and the inserts left before growing
// fit its load. (hmap_valid also checks its slots, in linear time.)
static inline bool
kc__hmap_valid(const struct kc__hmap* t) {
  kc_assigns();

  if (t == nullptr || t->mem == nullptr || !kc_is_pow2(t->mask + 1)
      || t->mask >= SIZE_MAX / KC__HMAP_SLOTS) {
    return false;
  }

  size_t load = kc__hmap_load(t->mask + 1);
  return t->len <= load && t->left <= load - t->len;
}

// The metadata word of group G of core map T.
#define kc__hmap_word(T, G) ((T)->mem + (G) * KC__HMAP_WORD)

// The entry in slot S of group G.
static inline void*
kc__hmap_entry(const struct kc__hmap* t, size_t g, size_t s, size_t es) {
  kc_requires_valid(t);
  kc_requires(kc__hmap_valid(t) && g <= t->mask && s < KC__HMAP_SLOTS);
  kc_assigns();

  return kc__hmap_entries(t) + (g * KC__HMAP_SLOTS + s) * es;
}

// The overflow bit of H in a group's overflow byte.
static inline unsigned char
kc__hmap_overflow_bit(uint64_t h) {
  kc_assigns();

  return (unsigned char) (1U << (h % 8));
}

// Allocate T with GROUPS groups, a power of two, all empty.
static inline void
kc__hmap_init(struct kc__hmap* t, size_t groups, size_t es) {
  kc_requires_valid(t);
  kc_requires(kc_is_pow2(groups) && es > 0);
  kc_assigns(*t);
  kc_ensures(kc__hmap_valid(t) && t->len == 0 && t->mask == groups - 1);

  // The words and entries, rounded up to a whole word for aligned_alloc.
  size_t n;

  if (ckd_mul(&n, KC__HMAP_SLOTS, es) || ckd_add(&n, n, KC__HMAP_WORD)
      || ckd_mul(&n, n, groups) || ckd_add(&n, n, KC__HMAP_WORD - 1)) {
    kc_panicf("Allocation size overflow");
  }

  t->mem
    = kc__sys_check(aligned_alloc(KC__HMAP_WORD, n & ~(KC__HMAP_WORD - 1)));
  memset(t->mem, KC__HMAP_EMPTY, groups * KC__HMAP_WORD);
  t->mask = groups - 1;
  t->len = 0;
  t->left = kc__hmap_load(groups);
  t->adds = 0;
}

// Free T's memory, leaving it invalid, so using or freeing it again fails.
static inline void
kc__hmap_free(struct kc__hmap* t) {
  kc_requires_valid(t);
  kc_requires(kc__hmap_valid(t));
  kc_assigns(*t);
  kc_ensures(!kc__hmap_valid(t));

  free(t->mem);
  *t = (struct kc__hmap) {};
}

// Find the entry of KEY, whose hash is H, or null. The probe stops at the
// first group not overflowed for H, or after the last group.
static inline void*
kc__hmap_find(const struct kc__hmap* t, const void* key, uint64_t h, size_t es,
              kc__hmap_eq_t eq) {
  kc_requires_valid(t, key, eq);
  kc_requires(kc__hmap_valid(t) && es > 0);
  kc_assigns();

  unsigned char tag = kc__hmap_tag(h), bit = kc__hmap_overflow_bit(h);
  struct kc__hmap_probe p = kc__hmap_probe(t, h);

  while (kc_loop_invariant(p.step <= t->mask), true) {
    const unsigned char* w = kc__hmap_word(t, p.group);

    for (uint32_t m = kc__hmap_match(w, tag); m != 0; m &= m - 1) {
      void* e = kc__hmap_entry(t, p.group, kc_ctz32(m), es);

      if (eq(key, e)) {
        return e;
      }
    }

    if (!(w[KC__HMAP_SLOTS] & bit) || p.step == t->mask) {
      return nullptr;
    }

    kc__hmap_probe_next(&p, t);
  }

  KC_UNREACHABLE;
}

// Place an entry whose key, of hash H, is absent: in the first empty slot on
// its probe path, marking the full groups passed as overflowed for H. Returns
// the slot's entry, which the caller fills.
static inline void*
kc__hmap_place(struct kc__hmap* t, uint64_t h, size_t es) {
  kc_requires_valid(t);
  kc_requires(kc__hmap_valid(t) && t->left > 0 && es > 0);
  kc_assigns(t->mem[0], t->len, t->left, t->adds);
  kc_ensures(kc__hmap_valid(t));

  // With inserts left, an empty slot exists, and the probe visits every group.
  struct kc__hmap_probe p = kc__hmap_probe(t, h);

  while (kc_loop_invariant(p.step <= t->mask), true) {
    unsigned char* w = kc__hmap_word(t, p.group);
    uint32_t m = kc__hmap_match(w, KC__HMAP_EMPTY);

    if (m != 0) {
      unsigned s = kc_ctz32(m);
      w[s] = kc__hmap_tag(h);
      ++t->len;
      --t->left;
      ++t->adds;
      return kc__hmap_entry(t, p.group, s, es);
    }

    w[KC__HMAP_SLOTS] |= kc__hmap_overflow_bit(h);
    kc__hmap_probe_next(&p, t);
  }

  KC_UNREACHABLE;
}

// The slots of group G which hold entries.
static inline uint32_t
kc__hmap_full(const struct kc__hmap* t, size_t g) {
  kc_requires_valid(t);
  kc_requires(g <= t->mask);
  kc_assigns();

  return ~kc__hmap_match(kc__hmap_word(t, g), KC__HMAP_EMPTY)
         & KC__HMAP_SLOT_BITS;
}

// Move T's entries into a new allocation of GROUPS groups, placed by HASH
// without comparing keys, as they are distinct.
static inline void
kc__hmap_resize(struct kc__hmap* t, size_t groups, size_t es,
                kc__hmap_hash_t hash) {
  kc_requires_valid(t, hash);
  kc_requires(kc__hmap_valid(t) && t->len <= kc__hmap_load(groups));
  kc_assigns(*t);
  kc_ensures(kc__hmap_valid(t) && t->mask == groups - 1);

  struct kc__hmap n;
  kc__hmap_init(&n, groups, es);

  for (size_t g = 0; g <= t->mask; ++g) {
    for (uint32_t m = kc__hmap_full(t, g); m != 0; m &= m - 1) {
      const void* e = kc__hmap_entry(t, g, kc_ctz32(m), es);
      memcpy(kc__hmap_place(&n, hash(e), es), e, es);
    }
  }

  n.adds = t->adds;
  kc__hmap_free(t);
  *t = n;
}

// Recompute T's overflow bits in place, without moving its entries: cleared,
// then set for each entry on the groups its probe passes before reaching it.
// Bits left by erased entries are gone, so their slots count towards the
// load again. Each entry was placed on its own probe path, so it is reached.
//
// Chosen over boost's rebuild into a new allocation of the same size, pending
// a churn benchmark against boost (TODO.md).
static inline void
kc__hmap_reflow(struct kc__hmap* t, size_t es, kc__hmap_hash_t hash) {
  kc_requires_valid(t, hash);
  kc_requires(kc__hmap_valid(t));
  kc_assigns(t->mem[0], t->left);
  kc_ensures(kc__hmap_valid(t)
             && t->left == kc__hmap_load(t->mask + 1) - t->len);

  for (size_t g = 0; g <= t->mask; ++g) {
    kc__hmap_word(t, g)[KC__HMAP_SLOTS] = 0;
  }

  for (size_t g = 0; g <= t->mask; ++g) {
    for (uint32_t m = kc__hmap_full(t, g); m != 0; m &= m - 1) {
      uint64_t h = hash(kc__hmap_entry(t, g, kc_ctz32(m), es));
      struct kc__hmap_probe p = kc__hmap_probe(t, h);

      while (kc_loop_invariant(p.step <= t->mask), p.group != g) {
        kc__hmap_word(t, p.group)[KC__HMAP_SLOTS] |= kc__hmap_overflow_bit(h);
        kc__hmap_probe_next(&p, t);
      }
    }
  }

  t->left = kc__hmap_load(t->mask + 1) - t->len;
}

// Make room in T for one more entry. With no inserts left, at most half full
// (so its load was spent by erasing from overflowed groups) it reflows, which
// frees at least half its load; else it doubles.
static inline void
kc__hmap_room(struct kc__hmap* t, size_t es, kc__hmap_hash_t hash) {
  kc_requires_valid(t, hash);
  kc_requires(kc__hmap_valid(t));
  kc_assigns(*t);
  kc_ensures(kc__hmap_valid(t) && t->left > 0);

  if (t->left > 0) {
    return;
  }

  size_t groups = t->mask + 1;

  if (t->len <= kc__hmap_load(groups) / 2) {
    kc__hmap_reflow(t, es, hash);
  } else {
    kc__hmap_resize(t, 2 * groups, es, hash);
  }
}

// Make room in T for N entries in all, so inserting up to N does not grow it.
static inline void
kc__hmap_reserve(struct kc__hmap* t, size_t n, size_t es,
                 kc__hmap_hash_t hash) {
  kc_requires_valid(t, hash);
  kc_requires(kc__hmap_valid(t));
  kc_assigns(*t);
  kc_ensures(kc__hmap_valid(t) && t->len + t->left >= n);

  size_t groups = t->mask + 1;

  while (kc__hmap_load(groups) < n) {
    if (groups > SIZE_MAX / KC__HMAP_SLOTS / 2) {
      kc_panicf("hmap of %zu entries too large", n);
    }

    groups *= 2;
  }

  if (groups > t->mask + 1) {
    kc__hmap_resize(t, groups, es, hash);
  } else if (t->len + t->left < n) {
    kc__hmap_reflow(t, es, hash);
  }
}

// Find the entry of KEY, of hash H, or claim a slot for it, growing T if
// needed, which the caller fills: *FRESH says which. T grows only if KEY is
// absent, and before the slot is claimed, so the entry returned stays valid.
static inline void*
kc__hmap_claim(struct kc__hmap* t, const void* key, uint64_t h, size_t es,
               kc__hmap_eq_t eq, kc__hmap_hash_t hash, bool* fresh) {
  kc_requires_valid(t, key, eq, hash, fresh);
  kc_requires(kc__hmap_valid(t) && es > 0);
  kc_assigns(*t, t->mem[0], *fresh);
  kc_ensures(kc__hmap_valid(t));

  void* e = kc__hmap_find(t, key, h, es, eq);
  *fresh = e == nullptr;

  if (e) {
    return e;
  }

  kc__hmap_room(t, es, hash);
  return kc__hmap_place(t, h, es);
}

// Erase the entry E, whose key's hash is H. Its slot counts towards the load
// again only if its group did not overflow for H: otherwise lookups still
// pass it, so churn eventually forces a rehash instead of lengthening probes.
static inline void
kc__hmap_erase(struct kc__hmap* t, void* e, uint64_t h, size_t es) {
  kc_requires_valid(t, e);
  kc_requires(kc__hmap_valid(t) && t->len > 0 && es > 0);
  kc_assigns(t->mem[0], t->len, t->left);
  kc_ensures(kc__hmap_valid(t));

  // E is an entry of T: at an entry's offset, in a slot holding H's tag.
  unsigned char* es0 = kc__hmap_entries(t);
  size_t off = (size_t) ((unsigned char*) e - es0);

  kc_requires((unsigned char*) e >= es0 && off % es == 0
              && off / es / KC__HMAP_SLOTS <= t->mask);

  size_t i = off / es;
  size_t g = i / KC__HMAP_SLOTS, s = i % KC__HMAP_SLOTS;
  unsigned char* w = kc__hmap_word(t, g);

  kc_requires(w[s] == kc__hmap_tag(h));

  w[s] = KC__HMAP_EMPTY;
  --t->len;

  if (!(w[KC__HMAP_SLOTS] & kc__hmap_overflow_bit(h))) {
    ++t->left;
  }
}

////////////////////////////////////////////////////////////////////////////////
// Iteration
//
// Group by group, over each group's slots with entries as of reaching it. The
// map's memory, size and count of inserts are recorded, so that a debug build
// finds inserting during iteration (which may move entries or fill a slot
// behind it), and the slot of each entry is checked still full, which finds
// erasing an entry the iteration has not reached.

struct kc__hmap_iter {
  const struct kc__hmap* t;
  const unsigned char* mem;
  size_t mask, adds, es, g;
  uint32_t full; // Slots of group g not yet visited.
};

static inline struct kc__hmap_iter
kc__hmap_iter(const struct kc__hmap* t, size_t es) {
  kc_requires_valid(t);
  kc_requires(kc__hmap_valid(t) && es > 0);
  kc_assigns();

  return (struct kc__hmap_iter) {
    t, t->mem, t->mask, t->adds, es, 0, kc__hmap_full(t, 0)
  };
}

// Whether I has an entry left, moving to the next group which has one.
static inline bool
kc__hmap_iter_more(struct kc__hmap_iter* i) {
  kc_requires_valid(i, i->t);

  // Not grown, moved or inserted into since the iteration began.
  kc_requires(i->t->mem == i->mem && i->t->mask == i->mask
              && i->t->adds == i->adds);
  kc_assigns(*i);

  while (kc_loop_invariant(i->g <= i->mask), i->full == 0 && i->g < i->mask) {
    i->full = kc__hmap_full(i->t, ++i->g);
  }

  return i->full != 0;
}

// The entry I is at, whose slot must still be full.
static inline void*
kc__hmap_iter_entry(const struct kc__hmap_iter* i) {
  kc_requires_valid(i);
  kc_requires(i->full != 0);
  kc_assigns();

  unsigned s = kc_ctz32(i->full);

  kc_requires(kc__hmap_word(i->t, i->g)[s] != KC__HMAP_EMPTY);

  return kc__hmap_entry(i->t, i->g, s, i->es);
}

static inline void
kc__hmap_iter_next(struct kc__hmap_iter* i) {
  kc_requires_valid(i);
  kc_requires(i->full != 0);
  kc_assigns(i->full);

  i->full &= i->full - 1;
}

////////////////////////////////////////////////////////////////////////////////
// Inspection

// Check every slot of core map T, in linear time: its invariant holds, LEN
// counts its full slots, and each entry's slot holds its hash's tag, and its
// key finds it, so the overflow bits lead to it and no key earlier on its
// probe path is equal.
static inline bool
kc__hmap_valid_all(const struct kc__hmap* t, size_t es, kc__hmap_eq_t eq,
                   kc__hmap_hash_t hash) {
  kc_requires_valid(eq, hash);
  kc_requires(es > 0);
  kc_assigns();

  if (!kc__hmap_valid(t)) {
    return false;
  }

  size_t n = 0;

  for (size_t g = 0; g <= t->mask; ++g) {
    for (uint32_t m = kc__hmap_full(t, g); m != 0; m &= m - 1) {
      unsigned s = kc_ctz32(m);
      const void* e = kc__hmap_entry(t, g, s, es);
      uint64_t h = hash(e);

      // The key is an entry's first member.
      if (kc__hmap_word(t, g)[s] != kc__hmap_tag(h)
          || kc__hmap_find(t, e, h, es, eq) != e) {
        return false;
      }

      ++n;
    }
  }

  return n == t->len;
}

// Statistics of a map, for tuning and benchmarks.
struct kc_hmap_stats {
  size_t len, groups, overflowed; // Entries; groups, those overflowed.
  size_t probe_max;               // Groups probed to reach an entry: 1 for
  double probe_mean;              // its first group.
  double load;                    // Entries per slot.
  size_t bytes;                   // Allocated.
};

static inline struct kc_hmap_stats
kc__hmap_stats(const struct kc__hmap* t, size_t es, kc__hmap_hash_t hash) {
  kc_requires_valid(t, hash);
  kc_requires(kc__hmap_valid(t) && es > 0);
  kc_assigns();

  size_t groups = t->mask + 1, probes = 0;
  struct kc_hmap_stats r = {
    .len = t->len,
    .groups = groups,
    .load = (double) t->len / (double) (groups * KC__HMAP_SLOTS),
    .bytes = groups * (KC__HMAP_WORD + KC__HMAP_SLOTS * es),
  };

  for (size_t g = 0; g <= t->mask; ++g) {
    r.overflowed += kc__hmap_word(t, g)[KC__HMAP_SLOTS] != 0;

    for (uint32_t m = kc__hmap_full(t, g); m != 0; m &= m - 1) {
      struct kc__hmap_probe p
        = kc__hmap_probe(t, hash(kc__hmap_entry(t, g, kc_ctz32(m), es)));
      size_t k = 1;

      for (; p.group != g; ++k) {
        kc__hmap_probe_next(&p, t);
      }

      probes += k;
      r.probe_max = kc_max(r.probe_max, k);
    }
  }

  r.probe_mean = t->len ? (double) probes / (double) t->len : 0;
  return r;
}

////////////////////////////////////////////////////////////////////////////////
// Declaration

// HASH and EQ, given or the defaults for K, then whether they exist.
#define KC__HMAP_FNS(K, ...) KC__CAT(KC__HMAP_FNS_, __VA_OPT__(1))(K, __VA_ARGS__)
#define KC__HMAP_FNS_(K, ...) \
  kc__hmap_default_hash(K), kc__hmap_default_eq(K), kc__hmap_has_default(K)
#define KC__HMAP_FNS_1(K, HASH, EQ) HASH, EQ, true

// Expand the functions as separate arguments.
#define KC__HMAP_DECL(NAME, K, FIELDS, ...) \
  KC__HMAP_DECL_(NAME, K, FIELDS, __VA_ARGS__)

// An entry is its key, then the FIELDS of a map's value. The key is const:
// changing it in place, say through hmap_foreach, would lose the entry; the
// map writes keys of fresh entries itself. The entries are
// after the metadata words, so aligned to at most a word. K is used through
// typeof, so declarator types such as void (*)(void) work.
#define KC__HMAP_DECL_(NAME, K, FIELDS, HASH, EQ, HAS)                         \
  static_assert(HAS, "hmap key type " #K " has no default hash and "           \
                     "equality: give HASH and EQ (for char*, use string_t)");  \
  struct NAME##_entry {                                                        \
    const typeof(K) key;                                                       \
    KC__UNPAREN FIELDS                                                         \
  };                                                                           \
                                                                               \
  struct NAME {                                                                \
    struct kc__hmap core;                                                      \
                                                                               \
    /* Marks the entry type for hmap_foreach, in no space. */                  \
    struct NAME##_entry* kc__entry[0];                                         \
  };                                                                           \
                                                                               \
  static_assert(alignof(struct NAME##_entry) <= KC__HMAP_WORD,                 \
                "hmap entries must be aligned to at most 16 bytes");           \
  [[maybe_unused]] static inline uint64_t NAME##__hash(kc_const_pointer(K) k) { \
    kc_requires_valid(k);                                                      \
                                                                               \
    return HASH(k);                                                            \
  }                                                                            \
                                                                               \
  [[maybe_unused]] static inline bool NAME##__eq(kc_const_pointer(K) a,        \
                                                 kc_const_pointer(K) b) {      \
    kc_requires_valid(a, b);                                                   \
                                                                               \
    return EQ(a, b);                                                           \
  }                                                                            \
                                                                               \
  [[maybe_unused]] static inline struct NAME##_entry* NAME##__entries(         \
    const struct NAME* m) {                                                    \
    kc_requires_valid(m);                                                      \
    kc_requires(kc__hmap_valid(&m->core));                                     \
                                                                               \
    /* Through void*: entries start on a word, and an entry's alignment is     \
       at most a word's (asserted above). */                                   \
    return (void*) kc__hmap_entries(&m->core);                                 \
  }                                                                            \
                                                                               \
  [[maybe_unused]] static inline bool NAME##__eq_entry(const void* k,          \
                                                       const void* e) {        \
    kc_requires_valid(k, e);                                                   \
                                                                               \
    return NAME##__eq(k, &((const struct NAME##_entry*) e)->key);              \
  }                                                                            \
                                                                               \
  [[maybe_unused]] static inline uint64_t NAME##__hash_entry(const void* e) {  \
    kc_requires_valid(e);                                                      \
                                                                               \
    return NAME##__hash(&((const struct NAME##_entry*) e)->key);               \
  }                                                                            \
                                                                               \
  [[nodiscard, maybe_unused]] static inline struct NAME NAME##_new(void) {     \
    struct NAME m;                                                             \
    kc__hmap_init(&m.core, 1, sizeof(struct NAME##_entry));                    \
    return m;                                                                  \
  }                                                                            \
                                                                               \
  [[maybe_unused]] static inline void NAME##_destroy(struct NAME* m) {         \
    kc_requires_valid(m);                                                      \
                                                                               \
    kc__hmap_free(&m->core);                                                   \
  }                                                                            \
                                                                               \
  [[maybe_unused]] static inline size_t NAME##_len(const struct NAME* m) {     \
    kc_requires_valid(m);                                                      \
                                                                               \
    return m->core.len;                                                        \
  }                                                                            \
                                                                               \
  [[maybe_unused]] static inline void NAME##_reserve(struct NAME* m,           \
                                                     size_t n) {               \
    kc_requires_valid(m);                                                      \
                                                                               \
    kc__hmap_reserve(&m->core, n, sizeof(struct NAME##_entry),                 \
                     NAME##__hash_entry);                                      \
  }                                                                            \
                                                                               \
  /* The entry of KEY, of hash H, or null. */                                  \
  [[maybe_unused]] static inline struct NAME##_entry* NAME##__find_h(          \
    const struct NAME* m, kc_const_pointer(K) k, uint64_t h) {                 \
    kc_requires_valid(m, k);                                                   \
    kc_requires(h == NAME##__hash(k));                                         \
                                                                               \
    return kc__hmap_find(&m->core, k, h, sizeof(struct NAME##_entry),          \
                         NAME##__eq_entry);                                    \
  }                                                                            \
                                                                               \
  /* The entry of KEY, or null. */                                             \
  [[maybe_unused]] static inline struct NAME##_entry* NAME##__find(            \
    const struct NAME* m, kc_const_pointer(K) k) {                             \
    kc_requires_valid(m, k);                                                   \
                                                                               \
    return NAME##__find_h(m, k, NAME##__hash(k));                              \
  }                                                                            \
                                                                               \
  /* The entry of KEY, or a slot claimed for it: *FRESH says which. */         \
  [[maybe_unused]] static inline struct NAME##_entry* NAME##__claim(           \
    struct NAME* m, kc_const_pointer(K) k, bool* fresh) {                      \
    kc_requires_valid(m, k, fresh);                                            \
                                                                               \
    return kc__hmap_claim(&m->core, k, NAME##__hash(k),                        \
                          sizeof(struct NAME##_entry), NAME##__eq_entry,       \
                          NAME##__hash_entry, fresh);                          \
  }                                                                            \
                                                                               \
  /* Check every slot of the map, in linear time. */                           \
  [[maybe_unused]] static inline bool NAME##_valid(const struct NAME* m) {     \
    return m != nullptr                                                        \
           && kc__hmap_valid_all(&m->core, sizeof(struct NAME##_entry),        \
                                 NAME##__eq_entry, NAME##__hash_entry);        \
  }                                                                            \
                                                                               \
  [[maybe_unused]] static inline struct kc_hmap_stats NAME##_stats(            \
    const struct NAME* m) {                                                    \
    kc_requires_valid(m);                                                      \
                                                                               \
    return kc__hmap_stats(&m->core, sizeof(struct NAME##_entry),               \
                          NAME##__hash_entry);                                 \
  }

////////////////////////////////////////////////////////////////////////////////
// Default hash and equality

// For an integer key: its value, mixed.
#define KC__HMAP_INT(T, N)                                                \
  [[maybe_unused]] static inline uint64_t kc__hmap_hash_##N(const T* k) { \
    kc_requires_valid(k);                                                 \
                                                                          \
    return kc_hash_u64((uint64_t) *k);                                    \
  }                                                                       \
                                                                          \
  [[maybe_unused]] static inline bool kc__hmap_eq_##N(const T* a,         \
                                                      const T* b) {       \
    kc_requires_valid(a, b);                                              \
                                                                          \
    return *a == *b;                                                      \
  }                                                                       \
                                                                          \
  enum { kc__hmap_has_##N = true };

KC__HMAP_INT(bool, bool)
KC__HMAP_INT(char, char)
KC__HMAP_INT(signed char, schar)
KC__HMAP_INT(unsigned char, uchar)
KC__HMAP_INT(short, short)
KC__HMAP_INT(unsigned short, ushort)
KC__HMAP_INT(int, int)
KC__HMAP_INT(unsigned, uint)
KC__HMAP_INT(long, long)
KC__HMAP_INT(unsigned long, ulong)
KC__HMAP_INT(long long, llong)
KC__HMAP_INT(unsigned long long, ullong)

// For a string key: its contents.
[[maybe_unused]] static inline uint64_t
kc__hmap_hash_string(const kc_string_t* k) {
  kc_requires_valid(k);

  return kc_hash_bytes(kc_string_raw(*k), kc_string_len(*k));
}

[[maybe_unused]] static inline bool
kc__hmap_eq_string(const kc_string_t* a, const kc_string_t* b) {
  kc_requires_valid(a, b);

  return kc_string_eq(*a, *b);
}

// For a pointer key: its address. K points to a pointer of any type, all of
// which have the representation of uintptr_t on the supported platforms.
[[maybe_unused]] static inline uint64_t
kc__hmap_hash_ptr(const void* k) {
  kc_requires_valid(k);

  uintptr_t a;
  memcpy(&a, k, sizeof(a));
  return kc_hash_u64(a);
}

[[maybe_unused]] static inline bool
kc__hmap_eq_ptr(const void* a, const void* b) {
  kc_requires_valid(a, b);

  return !memcmp(a, b, sizeof(uintptr_t));
}

// Whether each family is a default (the integer ones are, by KC__HMAP_INT).
enum {
  kc__hmap_has_string = true,
  kc__hmap_has_ptr = true,
  kc__hmap_has_none = false,
};

// Stand-ins for keys without defaults, never called: the declaration fails
// its static_assert first.
[[maybe_unused]] static inline uint64_t
kc__hmap_hash_none(const void* k) {
  KC_IGNORE(k);
  return 0;
}

[[maybe_unused]] static inline bool
kc__hmap_eq_none(const void* a, const void* b) {
  KC_IGNORE(a);
  KC_IGNORE(b);
  return false;
}

// The default hash and equality for key type K, and whether it has them.
#define kc__hmap_default_hash(K) KC__HMAP_DEFAULT(K, hash)
#define kc__hmap_default_eq(K)   KC__HMAP_DEFAULT(K, eq)
#define kc__hmap_has_default(K)  KC__HMAP_DEFAULT(K, has)

////////////////////////////////////////////////////////////////////////////////
// Map and set functions

// Write KEY into the fresh entry at E, whose key is const once written.
#define kc__hmap_set_key(E, KEY) \
  memcpy((void*) &(E)->key, &(KEY), sizeof((E)->key))

// A map's: set inserts or replaces, returning the value replaced so it can be
// released; add inserts only if KEY is absent, otherwise leaving KEY and VAL
// the caller's; get finds; del removes, returning the entry removed.
#define KC__HMAP_MAP(NAME, K, V)                                          \
  KC_SUM_DECL(NAME##_set, (inserted), (replaced, typeof(V)));             \
  KC_RESULT_DECL(NAME##_add, typeof(V)*, (exists, typeof(V)*));           \
  KC_SUM_DECL(NAME##_del, (absent), (removed, struct NAME##_entry));      \
                                                                          \
  [[nodiscard, maybe_unused]] static inline struct NAME##_set NAME##_set( \
    struct NAME* m, typeof(K) key, typeof(V) val) {                       \
    bool fresh;                                                           \
    struct NAME##_entry* e = NAME##__claim(m, &key, &fresh);              \
                                                                          \
    if (fresh) {                                                          \
      kc__hmap_set_key(e, key);                                           \
      e->val = val;                                                       \
      return kc_sum_new(struct NAME##_set, inserted);                     \
    }                                                                     \
                                                                          \
    struct NAME##_set r = kc_sum_new(struct NAME##_set, replaced);        \
    r.replaced = e->val;                                                  \
    e->val = val;                                                         \
    return r;                                                             \
  }                                                                       \
                                                                          \
  [[nodiscard, maybe_unused]] static inline struct NAME##_add NAME##_add( \
    struct NAME* m, typeof(K) key, typeof(V) val) {                       \
    bool fresh;                                                           \
    struct NAME##_entry* e = NAME##__claim(m, &key, &fresh);              \
                                                                          \
    if (!fresh) {                                                         \
      return kc_sum_new(struct NAME##_add, exists, &e->val);              \
    }                                                                     \
                                                                          \
    kc__hmap_set_key(e, key);                                             \
    e->val = val;                                                         \
    return kc_sum_new(struct NAME##_add, ok, &e->val);                    \
  }                                                                       \
                                                                          \
  [[maybe_unused]] static inline typeof(V)* NAME##_get(struct NAME* m,    \
                                                       typeof(K) key) {   \
    struct NAME##_entry* e = NAME##__find(m, &key);                       \
    return e ? &e->val : nullptr;                                         \
  }                                                                       \
                                                                          \
  [[nodiscard, maybe_unused]] static inline struct NAME##_del NAME##_del( \
    struct NAME* m, typeof(K) key) {                                      \
    uint64_t h = NAME##__hash(&key);                                      \
    struct NAME##_entry* e = NAME##__find_h(m, &key, h);                  \
                                                                          \
    if (!e) {                                                             \
      return kc_sum_new(struct NAME##_del, absent);                       \
    }                                                                     \
                                                                          \
    struct NAME##_del r = kc_sum_new(struct NAME##_del, removed);         \
    memcpy(&r.removed, e, sizeof(*e));                                    \
    kc__hmap_erase(&m->core, e, h, sizeof(*e));                           \
    return r;                                                             \
  }                                                                       \
                                                                          \
  KC__DECL_END

// A set's: add inserts only if KEY is absent, otherwise leaving KEY the
// caller's; has finds; del removes, returning the key removed.
#define KC__HMAP_SET(NAME, K)                                             \
  KC_ERROR_DECL(NAME##_add, (exists));                                    \
  KC_SUM_DECL(NAME##_del, (absent), (removed, typeof(K)));                \
                                                                          \
  [[nodiscard, maybe_unused]] static inline struct NAME##_add NAME##_add( \
    struct NAME* s, typeof(K) key) {                                      \
    bool fresh;                                                           \
    struct NAME##_entry* e = NAME##__claim(s, &key, &fresh);              \
                                                                          \
    if (!fresh) {                                                         \
      return kc_sum_new(struct NAME##_add, exists);                       \
    }                                                                     \
                                                                          \
    kc__hmap_set_key(e, key);                                             \
    return kc_sum_new(struct NAME##_add, ok);                             \
  }                                                                       \
                                                                          \
  [[maybe_unused]] static inline bool NAME##_has(const struct NAME* s,    \
                                                 typeof(K) key) {         \
    return NAME##__find(s, &key) != nullptr;                              \
  }                                                                       \
                                                                          \
  [[nodiscard, maybe_unused]] static inline struct NAME##_del NAME##_del( \
    struct NAME* s, typeof(K) key) {                                      \
    uint64_t h = NAME##__hash(&key);                                      \
    struct NAME##_entry* e = NAME##__find_h(s, &key, h);                  \
                                                                          \
    if (!e) {                                                             \
      return kc_sum_new(struct NAME##_del, absent);                       \
    }                                                                     \
                                                                          \
    struct NAME##_del r = kc_sum_new(struct NAME##_del, removed);         \
    r.removed = e->key;                                                   \
    kc__hmap_erase(&s->core, e, h, sizeof(*e));                           \
    return r;                                                             \
  }                                                                       \
                                                                          \
  KC__DECL_END

// The defaults by key type: char* has none, as it may be a string or a
// pointer; any other pointer type is hashed by address; any other type has
// none.
// clang-format off
#define KC__HMAP_DEFAULT(K, F)                                              \
  _Generic((K) {},                                                          \
    bool: kc__hmap_##F##_bool, char: kc__hmap_##F##_char,                   \
    signed char: kc__hmap_##F##_schar, unsigned char: kc__hmap_##F##_uchar, \
    short: kc__hmap_##F##_short, unsigned short: kc__hmap_##F##_ushort,     \
    int: kc__hmap_##F##_int, unsigned: kc__hmap_##F##_uint,                 \
    long: kc__hmap_##F##_long, unsigned long: kc__hmap_##F##_ulong,         \
    long long: kc__hmap_##F##_llong,                                        \
    unsigned long long: kc__hmap_##F##_ullong,                              \
    kc_string_t: kc__hmap_##F##_string,                                     \
    char*: kc__hmap_##F##_none, const char*: kc__hmap_##F##_none,           \
    default: __builtin_choose_expr(kc_is_pointer(K), kc__hmap_##F##_ptr,    \
                                   kc__hmap_##F##_none))
// clang-format on

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_HMAP)
#define HMAP_DECL    KC_HMAP_DECL
#define hmap_foreach kc_hmap_foreach
#define HSET_DECL KC_HSET_DECL
#endif
