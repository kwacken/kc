#include <stddef.h>
#include <string.h>

#include "kc/gen.h"
#include "kc/hmap.h"
#include "kc/test.h"

HMAP_DECL(int_map, int, int);
HMAP_DECL(word_count, string_t, int);

struct point {
  int x, y;
};

static uint64_t
point_hash(const struct point* p) {
  return hash_u64((uint64_t) (unsigned) p->x << 32 | (unsigned) p->y);
}

static bool
point_eq(const struct point* a, const struct point* b) {
  return a->x == b->x && a->y == b->y;
}

HMAP_DECL(point_map, struct point, double, point_hash, point_eq);
HSET_DECL(point_set, struct point*);
HSET_DECL(fn_set, void (*)(void));
HMAP_DECL(handlers, int, void (*)(int));

// Integer and string keys hash and compare by value by default.
TEST(hmap, defaults, r) {
  IGNORE(r);
  int a = 7, b = 7, c = -7;
  check_eq(int_map__hash(&a), hash_u64(7));
  check(int_map__eq(&a, &b) && !int_map__eq(&a, &c));
  check_eq(int_map__hash(&c), hash_u64((uint64_t) -7));

  string_t s = as_string_t("hello"), t = string("hello world", 5);
  check_eq(word_count__hash(&s), hash_bytes("hello", 5));
  check(word_count__eq(&s, &t));
  check_eq(word_count__hash(&NULL_STRING), hash_bytes(nullptr, 0));
}

// Pointer keys of any type hash and compare by address.
TEST(hmap, pointers, r) {
  IGNORE(r);
  struct point p = { 1, 2 }, q = { 1, 2 };
  struct point *a = &p, *b = &p, *c = &q;
  check_eq(point_set__hash(&a), hash_u64((uintptr_t) &p));
  check(point_set__eq(&a, &b) && !point_set__eq(&a, &c));
  void (*f)(void) = nullptr;
  check_eq(fn_set__hash(&f), hash_u64(0));
}

TEST(hmap, custom, r) {
  IGNORE(r);
  struct point p = { 1, 2 }, q = { 1, 2 }, o = { 2, 1 };
  check(point_map__eq(&p, &q) && !point_map__eq(&p, &o));
  check(point_map__hash(&p) != point_map__hash(&o));
}

// An entry is its key, then its value.
TEST(hmap, entry, r) {
  IGNORE(r);
  check_eq(offsetof(struct point_map_entry, key), 0UL);
  check_eq(offsetof(struct point_map_entry, val), 8UL);
  check_eq(sizeof(struct int_map_entry), 8UL);
  check_eq(sizeof(struct handlers_entry), 16UL);

  // A set's entry is its key alone.
  check_eq(sizeof(struct point_set_entry), sizeof(struct point*));
}

// Every low byte gives a tag that is not empty, with the same low 3 bits;
// tags of 1 and above are the byte itself.
TEST(hmap, tag, r) {
  IGNORE(r);

  range_foreach(unsigned b, 0U, 256U) {
    uint64_t h = 0xabcdef0123456700ULL | b;
    unsigned char t = kc__hmap_tag(h);
    checkf(t != KC__HMAP_EMPTY, "byte %u", b);
    checkf(t % 8 == b % 8, "byte %u", b);
    checkf(b == 0 || t == b, "byte %u", b);
  }
}

// The group is within the map and independent of the tag's byte.
TEST(hmap, group, r) {
  IGNORE(r);
  struct kc__hmap t = { .mask = ((size_t) 1 << gen_range(int, 0, 20)) - 1 };
  uint64_t h = gen(uint64_t);
  size_t g = kc__hmap_group(&t, h);
  check(g <= t.mask);
  check_eq(kc__hmap_group(&t, h ^ gen(unsigned char)), g);
  check_eq(kc__hmap_group(&t, h), (size_t) (h >> 8) & t.mask);
}

// The slots of W holding B, one at a time.
static uint32_t
match_naive(const unsigned char* w, unsigned char b) {
  uint32_t m = 0;

  range_foreach(size_t i, 0UL, KC__HMAP_SLOTS) {
    m |= (uint32_t) (w[i] == b) << i;
  }

  return m;
}

// Each implementation agrees with a byte-by-byte match, for words drawn from
// a few values (so matches are common), including the edges 0x7f and 0x80
// where the integer trick could carry.
TEST(hmap, match, r) {
  IGNORE(r);
  static const unsigned char vals[] = { 0, 1, 2, 0x7f, 0x80, 0xfe, 0xff };
  alignas(16) unsigned char w[16];

  range_foreach(size_t i, 0UL, 16UL) {
    w[i] = gen_bool() ? vals[gen_range(size_t, 0, kc_array_len(vals) - 1)]
                      : gen(unsigned char);
  }

  unsigned char b
    = gen_bool() ? w[gen_range(size_t, 0, 15)] : gen(unsigned char);
  uint32_t want = match_naive(w, b);
  check_eq(kc__hmap_match_portable(w, b), want);
#ifdef __SSE2__
  check_eq(kc__hmap_match_sse2(w, b), want);
#endif
  check_eq(kc__hmap_match(w, b), want);
}

// For every group count up to 2^16, a probe from a random first group visits
// every group exactly once before it may stop, and may not go further.
TEST(hmap, probe, r) {
  IGNORE(r);
  bool* seen = sys_calloc_array(bool, (size_t) 1 << 16);
  require(seen != nullptr);

  range_foreach(int bits, 0, 17) {
    struct kc__hmap t = { .mask = ((size_t) 1 << bits) - 1 };
    memset(seen, 0, (t.mask + 1) * sizeof(*seen));
    struct kc__hmap_probe p = kc__hmap_probe(&t, gen(uint64_t));

    range_foreach(size_t i, 0UL, t.mask + 1) {
      requiref(!seen[p.group], "groups %zu: group %zu twice", t.mask + 1,
               p.group);
      seen[p.group] = true;

      if (i < t.mask) {
        kc__hmap_probe_next(&p, &t);
      }
    }
#ifndef NDEBUG
    check_dies(kc__hmap_probe_next(&p, &t));
#endif
  }

  sys_free(seen);
}

////////////////////////////////////////////////////////////////////////////////
// Core operations, at a fixed size

HMAP_DECL(core_int, int, int);

// Every key starts in group 0, with one of three tags, so groups overflow.
static uint64_t
clash_hash(const int* k) {
  return (uint64_t) (*k % 3);
}

static bool
int_eq(const int* a, const int* b) {
  return *a == *b;
}

HMAP_DECL(core_clash, int, int, clash_hash, int_eq);

// Random finds, claims and erases on map M, from 1 to 8 groups and growing
// or reflowing as claims need, agree with an array of the present keys and
// their values.
#define CORE_MODEL(M)                                                         \
  do {                                                                        \
    struct kc__hmap t;                                                        \
    const size_t es = sizeof(struct M##_entry);                               \
    kc__hmap_init(&t, (size_t) 1 << gen_range(int, 0, 3), es);                \
    bool in[64] = {};                                                         \
    int vals[64];                                                             \
    size_t n = 0, steps = gen_size(400);                                      \
                                                                              \
    for (size_t k = 0; k < steps; ++k) {                                      \
      int key = gen_range(int, 0, 63);                                        \
      uint64_t h = M##__hash(&key);                                           \
      struct M##_entry* e = kc__hmap_find(&t, &key, h, es, M##__eq_entry);    \
      require_eq(e != nullptr, in[key]);                                      \
                                                                              \
      if (e) {                                                                \
        require(e->key == key && e->val == vals[key]);                        \
      }                                                                       \
                                                                              \
      switch (gen_range(int, 0, 2)) {                                         \
      case 0:                                                                 \
        bool fresh;                                                           \
        e = kc__hmap_claim(&t, &key, h, es, M##__eq_entry, M##__hash_entry,   \
                           &fresh);                                           \
        require_eq(fresh, !in[key]);                                          \
                                                                              \
        if (fresh) {                                                          \
          memcpy(e, &(struct M##_entry) { key, gen(int) }, es);               \
          in[key] = true;                                                     \
          vals[key] = e->val;                                                 \
          ++n;                                                                \
        }                                                                     \
                                                                              \
        require(e->key == key && e->val == vals[key]);                        \
        break;                                                                \
      case 1:                                                                 \
        if (!e) {                                                             \
          break;                                                              \
        }                                                                     \
                                                                              \
        kc__hmap_erase(&t, e, h, es);                                         \
        in[key] = false;                                                      \
        --n;                                                                  \
        break;                                                                \
      case 2: break;                                                          \
      }                                                                       \
                                                                              \
      require_eq(t.len, n);                                                   \
      require(kc__hmap_valid_all(&t, es, M##__eq_entry, M##__hash_entry));    \
    }                                                                         \
                                                                              \
    range_foreach(int key, 0, 64) {                                           \
      int k = key;                                                            \
      bool found                                                              \
        = kc__hmap_find(&t, &k, M##__hash(&k), es, M##__eq_entry) != nullptr; \
      checkf(found == in[key], "key %d", key);                                \
    }                                                                         \
                                                                              \
    kc__hmap_free(&t);                                                        \
  } while (0)

TEST(hmap, core_model, r) {
  IGNORE(r);
  CORE_MODEL(core_int);
}

TEST(hmap, core_model_clash, r) {
  IGNORE(r);
  CORE_MODEL(core_clash);
}

// The invariant holds after init, and fails without memory, for a group count
// not a power of two, or for more entries than the load.
TEST(hmap, valid, r) {
  IGNORE(r);
  struct kc__hmap t = {};
  check(!kc__hmap_valid(&t) && !kc__hmap_valid(nullptr));
  kc__hmap_init(&t, 4, sizeof(int));
  check(kc__hmap_valid(&t));
  check_eq(t.left, kc__hmap_load(4));
  check_eq(kc__hmap_load(1), 13UL);
  struct kc__hmap u = t;
  u.mask = 2;
  check(!kc__hmap_valid(&u));
  u = t;
  u.len = kc__hmap_load(4) + 1;
  check(!kc__hmap_valid(&u));
  u = t;
  u.len = 1;
  check(!kc__hmap_valid(&u)); // len + left past the load
  kc__hmap_free(&t);
  check(!kc__hmap_valid(&t));
}

// Operations on a freed map, freeing twice, erasing what is not an entry of
// the map, and placing without room all fail their preconditions.
TEST(hmap, contracts, r) {
  IGNORE(r);
#ifndef NDEBUG
  const size_t es = sizeof(struct core_int_entry);
  struct kc__hmap t;
  kc__hmap_init(&t, 1, es);
  int key = 1;
  uint64_t h = core_int__hash(&key);
  bool fresh;
  struct core_int_entry* e = kc__hmap_claim(&t, &key, h, es, core_int__eq_entry,
                                            core_int__hash_entry, &fresh);
  memcpy(e, &(struct core_int_entry){ key, 2 }, es);

  struct core_int_entry outside = { key, 2 };
  check_dies(kc__hmap_erase(&t, &outside, h, es));
  check_dies(kc__hmap_erase(&t, (char*) e + 1, h, es));
  check_dies(kc__hmap_erase(&t, e + 1, h, es)); // an empty slot
  check_dies(kc__hmap_erase(&t, e, h + 1, es)); // another tag

  struct kc__hmap full = t;
  full.left = 0;
  check_dies(IGNORE(kc__hmap_place(&full, h, es)));

  struct kc__hmap freed = t;
  kc__hmap_free(&freed);
  check_dies(IGNORE(kc__hmap_find(&freed, &key, h, es, core_int__eq_entry)));
  check_dies(kc__hmap_free(&freed));
  check_dies(IGNORE(core_int__hash(nullptr)));
#endif
}

////////////////////////////////////////////////////////////////////////////////
// Maps and sets

HSET_DECL(int_set, int);
HSET_DECL(clash_set, int, clash_hash, int_eq);

// Random calls agree with an array of the present keys and their values,
// including each call's result: set's replaced value, add's value, and del's
// removed entry.
TEST(hmap, map_model, r) {
  IGNORE(r);
  struct int_map m = int_map_new();
  bool in[64] = {};
  int vals[64];
  size_t n = 0, steps = gen_size(500);

  for (size_t k = 0; k < steps; ++k) {
    int key = gen_range(int, 0, 63), v = gen(int);

    switch (gen_range(int, 0, 4)) {
    case 0: {
      struct int_map_set s = int_map_set(&m, key, v);

      if (in[key]) {
        require(sum_is(&s, replaced) && s.replaced == vals[key]);
      } else {
        require(sum_is(&s, inserted));
        in[key] = true;
        ++n;
      }

      vals[key] = v;
      break;
    }
    case 1: {
      struct int_map_add a = int_map_add(&m, key, v);

      if (in[key]) {
        require(is_error(&a) && *a.exists == vals[key]);
      } else {
        require(!is_error(&a) && *a.ok == v);
        in[key] = true;
        vals[key] = v;
        ++n;
      }

      break;
    }
    case 2: {
      int* p = int_map_get(&m, key);
      require_eq(p != nullptr, in[key]);

      if (p) {
        require_eq(*p, vals[key]);
      }

      break;
    }
    case 3: {
      struct int_map_del d = int_map_del(&m, key);

      if (in[key]) {
        require(sum_is(&d, removed) && d.removed.key == key
                && d.removed.val == vals[key]);
        in[key] = false;
        --n;
      } else {
        require(sum_is(&d, absent));
      }

      break;
    }
    case 4: int_map_reserve(&m, gen_size(200)); break;
    }

    require_eq(int_map_len(&m), n);
    require(int_map_valid(&m));
  }

  int_map_destroy(&m);
}

TEST(hmap, set_model, r) {
  IGNORE(r);
  struct int_set s = int_set_new();
  bool in[64] = {};
  size_t steps = gen_size(500);

  for (size_t k = 0; k < steps; ++k) {
    int key = gen_range(int, 0, 63);

    switch (gen_range(int, 0, 2)) {
    case 0: {
      struct int_set_add a = int_set_add(&s, key);
      require_eq(is_error(&a), in[key]);
      in[key] = true;
      break;
    }
    case 1: require_eq(int_set_has(&s, key), in[key]); break;
    case 2: {
      struct int_set_del d = int_set_del(&s, key);
      require_eq(sum_is(&d, removed), in[key]);

      if (in[key]) {
        require_eq(d.removed, key);
      }

      in[key] = false;
      break;
    }
    }

    require(int_set_valid(&s));
  }

  int_set_destroy(&s);
}

// Churn at a steady size reflows instead of growing: 20 colliding keys, under
// half the load of 4 groups, overflow group 0 and exhaust the inserts left
// as they are erased, yet the map keeps its 4 groups and finds every key.
TEST(hmap, churn, r) {
  IGNORE(r);
  struct clash_set s = clash_set_new();
  clash_set_reserve(&s, 40);
  require_eq(s.core.mask, 3UL);

  for (int i = 0; i < 10000; ++i) {
    struct clash_set_add a = clash_set_add(&s, i);
    require(!is_error(&a));

    if (i >= 20) {
      struct clash_set_del d = clash_set_del(&s, i - 20);
      require(sum_is(&d, removed));
    }

    require_eq(s.core.mask, 3UL);
    require(clash_set_valid(&s));
  }

  for (int i = 10000 - 20; i < 10000; ++i) {
    require(clash_set_has(&s, i));
  }

  check_eq(clash_set_len(&s), 20UL);
  clash_set_destroy(&s);
}

// Many keys, through many doublings: all found, others not, and after
// removing half, the rest still found.
TEST(hmap, large, r) {
  IGNORE(r);
#ifdef KC_VALGRIND
  enum { N = 10000 };
#else
  enum { N = 100000 };
#endif
  struct int_map m = int_map_new();

  for (int i = 0; i < N; ++i) {
    struct int_map_set set = int_map_set(&m, i, -i);
    require(sum_is(&set, inserted));
  }

  check_eq(int_map_len(&m), (size_t) N);

  for (int i = 0; i < N; ++i) {
    int* p = int_map_get(&m, i);
    require(p && *p == -i);
    require(!int_map_get(&m, N + i));
  }

  for (int i = 0; i < N; i += 2) {
    struct int_map_del d = int_map_del(&m, i);
    require(sum_is(&d, removed));
  }

  for (int i = 0; i < N; ++i) {
    require_eq(int_map_get(&m, i) != nullptr, i % 2);
  }

  int_map_destroy(&m);
}

// Regression (old hmap): sizes beyond its table indexed out of bounds; a
// reserve too large to allocate panics.
TEST(hmap, reserve_too_large, r) {
  IGNORE(r);
  struct int_map m = int_map_new();
  check_dies(int_map_reserve(&m, SIZE_MAX));
  int_map_destroy(&m);
}

// Destroying twice, or using a destroyed map, fails rather than freeing or
// reading freed memory.
TEST(hmap, destroy_twice, r) {
  IGNORE(r);
#ifndef NDEBUG
  struct int_map m = int_map_new();
  int_map_destroy(&m);
  check_dies(int_map_destroy(&m));
  check_dies(IGNORE(int_map_get(&m, 1)));
#endif
}

TEST(hmap, strings, r) {
  IGNORE(r);
  static const char* words[]
    = { "a", "rose", "is", "a", "rose", "is", "a", "rose" };
  struct word_count wc = word_count_new();

  range_foreach(size_t i, 0UL, kc_array_len(words)) {
    string_t w = string(words[i], strlen(words[i]));
    struct word_count_add a = word_count_add(&wc, w, 0);
    ++*(is_error(&a) ? a.exists : a.ok);
  }

  check_eq(*word_count_get(&wc, as_string_t("a")), 3);
  check_eq(*word_count_get(&wc, as_string_t("rose")), 3);
  check_eq(*word_count_get(&wc, as_string_t("is")), 2);
  check_eq(word_count_get(&wc, as_string_t("violet")), nullptr);
  word_count_destroy(&wc);
}

////////////////////////////////////////////////////////////////////////////////
// Iteration

HMAP_DECL(clash_map, int, int, clash_hash, int_eq);

// The marker for the entry type takes no space.
static_assert(sizeof(struct int_map) == sizeof(struct kc__hmap));

// Every entry is visited once, with its value, for spread and clashing keys.
#define FOREACH_ONCE(M)                                             \
  do {                                                              \
    struct M m = M##_new();                                         \
    bool in[1000] = {}, seen[1000] = {};                            \
    size_t n = gen_size(300), visits = 0;                           \
                                                                    \
    for (size_t k = 0; k < n; ++k) {                                \
      int key = gen_range(int, 0, 999);                             \
      IGNORE(M##_set(&m, key, key * 2));                            \
      in[key] = true;                                               \
    }                                                               \
                                                                    \
    hmap_foreach(auto e, &m) {                                      \
      require(in[e->key] && !seen[e->key] && e->val == e->key * 2); \
      seen[e->key] = true;                                          \
      ++visits;                                                     \
    }                                                               \
                                                                    \
    check_eq(visits, M##_len(&m));                                  \
    M##_destroy(&m);                                                \
  } while (0)

TEST(hmap, foreach, r) {
  IGNORE(r);
  FOREACH_ONCE(int_map);
  FOREACH_ONCE(clash_map);
}

// Erasing the current entry visits the rest, and leaves the others.
TEST(hmap, foreach_erase, r) {
  IGNORE(r);
  struct int_map m = int_map_new();
  int n = gen_range(int, 0, 500);

  for (int i = 0; i < n; ++i) {
    IGNORE(int_map_set(&m, i, i));
  }

  int visits = 0;

  hmap_foreach(auto e, &m) {
    ++visits;

    if (e->key % 2 == 0) {
      IGNORE(int_map_del(&m, e->key));
    }
  }

  check_eq(visits, n);
  check_eq(int_map_len(&m), (size_t) n / 2);

  for (int i = 0; i < n; ++i) {
    require_eq(int_map_get(&m, i) != nullptr, i % 2);
  }

  int_map_destroy(&m);
}

TEST(hmap, foreach_set, r) {
  IGNORE(r);
  struct int_set s = int_set_new();
  int sum = 0;

  hmap_foreach(auto e, &s) {
    sum += e->key;
  }

  check_eq(sum, 0);

  for (int i = 1; i <= 100; ++i) {
    IGNORE(int_set_add(&s, i));
  }

  hmap_foreach(auto e, &s) {
    sum += e->key;
  }

  check_eq(sum, 5050);
  int_set_destroy(&s);
}

// Inserting, or erasing an entry not yet reached, fails in debug builds; so
// does erasing the entry reached and inserting another, keeping the length.
TEST(hmap, foreach_misuse, r) {
  IGNORE(r);
#ifndef NDEBUG
  struct int_map m = int_map_new();
  IGNORE(int_map_set(&m, 1, 1));
  IGNORE(int_map_set(&m, 2, 2));
  check_dies(hmap_foreach(auto e, &m) IGNORE(int_map_set(&m, e->key + 10, 0)));
  check_dies(hmap_foreach(auto e, &m) IGNORE(int_map_del(&m, 3 - e->key)));
  check_dies(hmap_foreach(auto e, &m) {
    int k = e->key;
    IGNORE(int_map_del(&m, k));
    IGNORE(int_map_set(&m, k + 10, 0));
  });

  int_map_destroy(&m);
#endif
}

////////////////////////////////////////////////////////////////////////////////
// Inspection

// The linear check finds a wrong tag, a wrong length, and a cleared overflow
// bit which an entry's probe needs.
TEST(hmap, valid_all, r) {
  IGNORE(r);
  struct clash_map m = clash_map_new();

  for (int i = 0; i < 40; ++i) {
    IGNORE(clash_map_set(&m, i, i));
  }

  require(clash_map_valid(&m));
  check(!clash_map_valid(nullptr));

  unsigned char* w = m.core.mem; // Group 0, where every key starts.
  unsigned char tag = w[0];
  w[0] = tag == 1 ? 2 : 1;
  check(!clash_map_valid(&m));
  w[0] = tag;

  ++m.core.len;
  --m.core.left;
  check(!clash_map_valid(&m));
  --m.core.len;
  ++m.core.left;

  unsigned char over = w[KC__HMAP_SLOTS];
  require(over != 0);
  w[KC__HMAP_SLOTS] = 0;
  check(!clash_map_valid(&m));
  w[KC__HMAP_SLOTS] = over;
  check(clash_map_valid(&m));
  clash_map_destroy(&m);
}

// Spread keys sit mostly in their first group; clashing keys probe further.
TEST(hmap, stats, r) {
  IGNORE(r);
  struct int_map m = int_map_new();
  struct clash_map c = clash_map_new();

  for (int i = 0; i < 1000; ++i) {
    IGNORE(int_map_set(&m, i, i));
    IGNORE(clash_map_set(&c, i, i));
  }

  struct kc_hmap_stats s = int_map_stats(&m), t = clash_map_stats(&c);
  check(s.len == 1000 && s.groups * KC__HMAP_SLOTS >= 1000);
  check(s.load > 0.4 && s.load <= 7.0 / 8);
  check(s.probe_mean < 1.1 && s.probe_max >= 1);
  check(t.probe_mean > 10 && t.overflowed > 0);
  check_eq(s.bytes, s.groups * (16 + 15 * sizeof(struct int_map_entry)));
  int_map_destroy(&m);
  clash_map_destroy(&c);
}
