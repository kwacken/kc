#include <string.h>

#include "kc/gen.h"
#include "kc/list.h"
#include "kc/test.h"

struct node {
  int val;
  slist_field_t(struct node) next;
};

SLIST_DECL(node_list, struct node);

static void
fill(struct node_list* l, struct node* ns, int n) {
  slist_init(l);

  range_foreach_rev(int i, 0, n) {
    ns[i].val = i;
    slist_insert(l, &ns[i], next);
  }
}

TEST(list, foreach, r) {
  IGNORE(r);
  struct node ns[5];
  struct node_list l;
  fill(&l, ns, 5);
  check_eq(slist_len(&l, next), 5UL);

  int expect = 0;

  slist_foreach(struct node* n, &l, next) {
    check_eq(n->val, expect++);
  }

  check_eq(expect, 5);

  int seen = 0;

  slist_foreach(auto n, &l, next) {
    if (n->val == 1) {
      continue;
    }

    if (n->val == 3) {
      break;
    }

    seen += n->val + 1;
  }

  check_eq(seen, 1 + 3);

  seen = 0;

  slist_foreach_entry(auto n, &ns[2], next) {
    seen += n->val;
  }

  check_eq(seen, 2 + 3 + 4);
}

TEST(list, remove, r) {
  IGNORE(r);
  struct node ns[5];
  struct node_list l;
  fill(&l, ns, 5);

  slist_mut_foreach(auto p, &l, next) {
    if ((*p)->val == 2) {
      slist_remove(p, next);
      break;
    }
  }

  check_eq(slist_len(&l, next), 4UL);

  slist_foreach(auto n, &l, next) {
    check(n->val != 2);
  }
}

// Regression: breaking after removing the tail still advanced past it, taking
// the address of a field of null (caught by make test-san).
TEST(list, remove_tail_break, r) {
  IGNORE(r);
  struct node ns[3];
  struct node_list l;
  fill(&l, ns, 3);

  slist_mut_foreach(auto p, &l, next) {
    if ((*p)->val == 2) {
      slist_remove(p, next);
      break;
    }
  }

  check_eq(slist_len(&l, next), 2UL);
}

TEST(list, reverse_pop, r) {
  IGNORE(r);
  struct node ns[3];
  struct node_list l;
  fill(&l, ns, 3);
  slist_reverse(&l, next);
  struct node* first;
  slist_pop(&l, first, next);
  check_eq(first->val, 2);
  check_eq(slist_first(&l)->val, 1);
}

TEST(list, pop_empty, r) {
  IGNORE(r);
  struct node_list l;
  slist_init(&l);
#ifndef NDEBUG
  check_dies(slist_remove_head(&l, next));
#endif
}

TEST(list, valid, r) {
  IGNORE(r);
  struct node a = { 1, slist_field_new(&a) }, b = { 2, slist_field_new(&b) };
  struct node_list l;
  slist_init(&l);
  check(slist_valid(&l, next));
  slist_insert(&l, &a, next);
  slist_insert(&l, &b, next);
  check(slist_valid(&l, next));

  // Corrupt: a cycle, b -> a -> b.
  slist_next(&a, next) = &b;
  check(!slist_valid(&l, next));
#ifndef NDEBUG
  // Fails instead of looping forever.
  check_dies(IGNORE(slist_len(&l, next)));
#endif
}

// Random operations agree with an array model, head first.
TEST(list, model, r) {
  IGNORE(r);
  struct node ns[64];
  int m[64];
  size_t used = 0, n = 0, steps = gen_size(kc_array_len(ns));
  struct node_list l;
  slist_init(&l);

  for (size_t k = 0; k < steps; ++k) {
    switch (gen_range(int, 0, 6)) {
    case 0:
    case 1:
    case 2: {
      struct node* e = &ns[used++];
      e->val = gen(int);
      slist_insert(&l, e, next);
      memmove(m + 1, m, n++ * sizeof(*m));
      m[0] = e->val;
      break;
    }
    case 3:
      if (n > 0) {
        struct node* e;
        slist_pop(&l, e, next);
        require_eq(e->val, m[0]);
        memmove(m, m + 1, --n * sizeof(*m));
      }

      break;
    case 4:
      slist_reverse(&l, next);

      for (size_t i = 0; i < n / 2; ++i) {
        int t = m[i];
        m[i] = m[n - 1 - i];
        m[n - 1 - i] = t;
      }

      break;
    case 5:
      if (n > 0) {
        size_t i = gen_range(size_t, 0, n - 1), j = 0;

        slist_mut_foreach(auto p, &l, next) {
          if (j++ == i) {
            slist_remove(p, next);
            break;
          }
        }

        memmove(m + i, m + i + 1, (--n - i) * sizeof(*m));
      }

      break;
    case 6:
      slist_dropall(&l);
      n = 0;
      break;
    }

    require(slist_valid(&l, next));
    require_eq(slist_len(&l, next), n);
    size_t i = 0;

    slist_foreach(auto e, &l, next) {
      require_eq(e->val, m[i++]);
    }
  }
}

////////////////////////////////////////////////////////////////////////////////
// Doubly linked list

struct dnode {
  int val;
  dlist_field_t(struct dnode) link;
};

DLIST_DECL(dnode_list, struct dnode);

// The values of L, in order, into OUT; returns how many.
static size_t
dvals(struct dnode_list* l, int* out) {
  size_t n = 0;

  dlist_foreach(struct dnode* e, l, link) {
    out[n++] = e->val;
  }

  return n;
}

TEST(list, dlist_insert, r) {
  IGNORE(r);
  struct dnode ns[4] = { { 0, dlist_field_new(&ns[0]) },
                         { 1, dlist_field_new(&ns[1]) },
                         { 2, dlist_field_new(&ns[2]) },
                         { 3, dlist_field_new(&ns[3]) } };
  struct dnode_list l;
  dlist_init(&l);
  check(dlist_is_empty(&l) && dlist_valid(&l, link));

  dlist_insert(&l, &ns[1], link);            // 1
  dlist_insert_after(&ns[1], &ns[3], link);  // 1 3
  dlist_insert_before(&ns[3], &ns[2], link); // 1 2 3
  dlist_insert_before(&ns[1], &ns[0], link); // 0 1 2 3
  require(dlist_valid(&l, link));

  int v[4];
  require_eq(dvals(&l, v), 4UL);

  range_foreach(int i, 0, 4) {
    check_eq(v[i], i);
  }

  check_eq(dlist_first(&l), &ns[0]);
  check_eq(dlist_len(&l, link), 4UL);
}

// Removing any entry, including the first and last, keeps the rest linked,
// and clears the entry's links.
TEST(list, dlist_remove, r) {
  IGNORE(r);
  struct dnode ns[3];
  struct dnode_list l;
  dlist_init(&l);

  range_foreach(int i, 0, 3) {
    ns[i].val = i;
    dlist_field_init(&ns[i], link);
    dlist_insert(&l, &ns[i], link); // 2 1 0
  }

  dlist_remove(&ns[1], link);
  check(!dlist_linked(&ns[1], link) && dlist_valid(&l, link));
  dlist_remove(&ns[2], link);
  check(dlist_first(&l) == &ns[0] && dlist_valid(&l, link));

  struct dnode* e;
  dlist_pop(&l, e, link);
  check(e == &ns[0] && dlist_is_empty(&l) && dlist_valid(&l, link));
}

// The body of dlist_foreach may remove the current entry.
TEST(list, dlist_foreach_remove, r) {
  IGNORE(r);
  struct dnode ns[10];
  struct dnode_list l;
  dlist_init(&l);

  range_foreach(int i, 0, 10) {
    ns[i].val = i;
    dlist_field_init(&ns[i], link);
    dlist_insert(&l, &ns[i], link);
  }

  int visits = 0;

  dlist_foreach(struct dnode* e, &l, link) {
    ++visits;

    if (e->val % 2 == 0) {
      dlist_remove(e, link);
    }
  }

  check_eq(visits, 10);
  check(dlist_len(&l, link) == 5 && dlist_valid(&l, link));
}

// Removing twice, inserting a linked entry, and corrupted links are caught.
TEST(list, dlist_misuse, r) {
  IGNORE(r);
  struct dnode a = { 1, dlist_field_new(&a) }, b = { 2, dlist_field_new(&b) };
  struct dnode_list l, m;
  dlist_init(&l);
  dlist_init(&m);
  dlist_insert(&l, &a, link);
  dlist_insert(&l, &b, link);

#ifndef NDEBUG
  check_dies(dlist_insert(&m, &a, link));
  struct dnode c = { 3, dlist_field_new(&c) };
  check_dies(dlist_remove(&c, link));
#endif

  // Corrupt: a's back link no longer points at b's next.
  struct dnode* x = nullptr;
  a.link.dliste_prev = &x;
  check(!dlist_valid(&l, link));

#ifndef NDEBUG
  check_dies(dlist_remove(&a, link));
#endif

  a.link.dliste_prev = &dlist_next(&b, link);
  check(dlist_valid(&l, link));
  dlist_remove(&a, link);

#ifndef NDEBUG
  check_dies(dlist_remove(&a, link));
#endif
}

// Random inserts, at the front and next to entries, and removals agree with
// an array of the entries' order.
TEST(list, dlist_model, r) {
  IGNORE(r);
  enum { N = 64 };
  struct dnode ns[N];
  int order[N];
  size_t n = 0, steps = gen_size(400);
  struct dnode_list l;
  dlist_init(&l);

  range_foreach(int i, 0, N) {
    ns[i].val = i;
    dlist_field_init(&ns[i], link);
  }

  for (size_t k = 0; k < steps; ++k) {
    int i = gen_range(int, 0, N - 1);
    size_t at = n ? gen_range(size_t, 0, n - 1) : 0;

    if (dlist_linked(&ns[i], link)) {
      // Remove I.
      size_t p = 0;

      while (order[p] != i) {
        ++p;
      }

      memmove(order + p, order + p + 1, (--n - p) * sizeof(*order));
      dlist_remove(&ns[i], link);
    } else if (n == 0 || gen_range(int, 0, 2) == 0) {
      memmove(order + 1, order, n++ * sizeof(*order));
      order[0] = i;
      dlist_insert(&l, &ns[i], link);
    } else if (gen_bool()) {
      // After the entry at AT.
      memmove(order + at + 2, order + at + 1, (n++ - at - 1) * sizeof(*order));
      order[at + 1] = i;
      dlist_insert_after(&ns[order[at]], &ns[i], link);
    } else {
      // Before it.
      memmove(order + at + 1, order + at, (n++ - at) * sizeof(*order));
      order[at] = i;
      dlist_insert_before(&ns[order[at + 1]], &ns[i], link);
    }

    require(dlist_valid(&l, link));
    int v[N];
    require_eq(dvals(&l, v), n);
    require(memcmp(v, order, n * sizeof(*order)) == 0);
  }
}

// Regression: through a const pointer, GCC typed the iteration pointer as the
// head's const member, so it could not advance (typeof_unqual now).
static size_t
count_const(const struct node_list* s, const struct dnode_list* d) {
  size_t n = 0;

  slist_foreach(struct node* e, s, next) {
    n += (size_t) e->val;
  }

  dlist_foreach(struct dnode* e, d, link) {
    n += (size_t) e->val;
  }

  return n + slist_valid(s, next) + dlist_valid(d, link);
}

TEST(list, const_lists, r) {
  IGNORE(r);
  struct node a = { 1, slist_field_new(&a) };
  struct dnode b = { 2, dlist_field_new(&b) };
  struct node_list s;
  struct dnode_list d;
  slist_init(&s);
  dlist_init(&d);
  slist_insert(&s, &a, next);
  dlist_insert(&d, &b, link);
  check_eq(count_const(&s, &d), 5UL);
}
