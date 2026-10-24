#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// list.h - Defines generic, instrinsic linked list definitions and manipulation
// functions.
//
////////////////////////////////////////////////////////////////////////////////

#include "prelude.h"

////////////////////////////////////////////////////////////////////////////////
// Singly linked list (slist)
//
// All HEAD and ENTRY arguments expect a pointer.
//
// SLIST_DECL(integer_list, struct integer);
// struct integer { int val; slist_field_t(struct integer) next; };
//
// struct integer_list mylist;
// slist_init(&mylist);
//
// struct integer integer0 = { 0, slist_field_new(&integer0) };
// slist_insert(&mylist, &integer0, next);
// assert(!slist_is_empty(&mylist));

// Declare a slist NAME of elements TYPE.
//
// An /anonymous/ slist may be declared by eliding NAME,
// e.g. SLIST_DECL(, TYPE).
#define KC_SLIST_DECL(NAME, TYPE) \
  struct NAME { TYPE* slisth_head; }

#define kc_slist_t(TYPE) KC_SLIST_DECL(, TYPE)

// Declares the field in a struct to use for the slist field.
/////
// SLIST_DECL(foo_slist, struct foo);
// struct foo { ...; slist_field_t(struct foo) next; };
#define kc_slist_field_t(TYPE) \
  struct { TYPE* sliste_next; }

// Initialize a slist list.
/////
// slist_t(struct foo) mylist; slist_init(&mylist);
#define kc_slist_init(HEAD)           \
  do {                                \
    auto kc__sli_h = (HEAD);          \
                                      \
    kc_requires_valid(kc__sli_h);     \
                                      \
    kc_slist_first(kc__sli_h) = NULL; \
  } while (0)

// Initialize the slist field FIELD of entry S.
#define kc_slist_field_init(S, FIELD)        \
  do {                                       \
    auto kc__slfi_s = (S);                   \
                                             \
    kc_requires_valid(kc__slfi_s);           \
                                             \
    kc_slist_next(kc__slfi_s, FIELD) = NULL; \
  } while (0)

// Initialize a slist list.
/////
// slist_t(struct foo) mylist; mylist = slist_new(&mylist);
#define kc_slist_new(HEAD) \
  { NULL }

// Initialize a slist entry field using assignment.
#define kc_slist_field_new(ENTRY) \
  { NULL }

// Check if the slist is empty.
#define kc_slist_is_empty(HEAD) \
  ((HEAD)->slisth_head == NULL)

// Get the first element of the slist.
#define kc_slist_first(HEAD) \
  ((HEAD)->slisth_head)

// Get the next element of a slist after ENTRY, using FIELD.
#define kc_slist_next(ENTRY, FIELD) \
  ((ENTRY)->FIELD.sliste_next)

// Get the rest of a list, creating a new slist.
#define kc_slist_rest(HEAD, FIELD) \
  (kc_derefed(HEAD)) { kc_slist_next(kc_slist_first(HEAD), FIELD) }

// Insert the value ENTRY at HEAD using FIELD.
#define kc_slist_insert(HEAD, ENTRY, FIELD)                        \
  do {                                                             \
    auto kc__slin_h = (HEAD);                                      \
    auto kc__slin_e = (ENTRY);                                     \
                                                                   \
    kc_requires_valid(kc__slin_h, kc__slin_e);                     \
                                                                   \
    kc_slist_next(kc__slin_e, FIELD) = kc_slist_first(kc__slin_h); \
    kc_slist_first(kc__slin_h) = kc__slin_e;                       \
  } while (0)

// Remove the first element of the slist, which must not be empty.
#define kc_slist_remove_head(HEAD, FIELD)           \
  do {                                              \
    auto kc__slrh_h = (HEAD);                       \
                                                    \
    kc_requires_valid(kc__slrh_h);                  \
    kc_requires(!kc_slist_is_empty(kc__slrh_h));    \
                                                    \
    *kc__slrh_h = kc_slist_rest(kc__slrh_h, FIELD); \
  } while (0)

// Remove the first element of the slist, storing it in FIRST.
#define kc_slist_pop(HEAD, FIRST, FIELD) \
  do {                                   \
    FIRST = kc_slist_first((HEAD));      \
    kc_slist_remove_head((HEAD), FIELD); \
  } while (0)

// Drop all elements of a list and make it empty.
/////
// Alias for slist_init
#define kc_slist_dropall(HEAD) \
  kc_slist_init(HEAD)

// Check the invariant of the slist at HEAD using FIELD: it has no cycle.
// Takes time linear in its length.
#define kc_slist_valid(HEAD, FIELD) ({                                 \
  auto kc__slv_h = (HEAD);                                             \
  bool kc__slv_ok = kc__slv_h != NULL;                                 \
  typeof_unqual(kc_slist_first(kc__slv_h)) kc__slv_s                   \
    = kc__slv_ok ? kc_slist_first(kc__slv_h) : NULL;                   \
  typeof_unqual(kc__slv_s) kc__slv_f = kc__slv_s;                      \
                                                                       \
  while (kc__slv_ok && kc__slv_f != NULL                               \
         && kc_slist_next(kc__slv_f, FIELD) != NULL) {                 \
    kc__slv_s = kc_slist_next(kc__slv_s, FIELD);                       \
    kc__slv_f = kc_slist_next(kc_slist_next(kc__slv_f, FIELD), FIELD); \
    kc__slv_ok = kc__slv_s != kc__slv_f;                               \
  }                                                                    \
                                                                       \
  kc__slv_ok;                                                          \
})

// Reverse a slist using FIELD.
#define kc_slist_reverse(HEAD, FIELD)                  \
  do {                                                 \
    kc_derefed(HEAD) kc__slr_l;                        \
                                                       \
    kc_requires(kc_slist_valid((HEAD), FIELD));        \
                                                       \
    kc_slist_init(&kc__slr_l);                         \
                                                       \
    while (!kc_slist_is_empty((HEAD))) {               \
      typeof_unqual(kc_slist_first((HEAD))) kc__slr_t; \
      kc_slist_pop((HEAD), kc__slr_t, FIELD);          \
      kc_slist_insert(&kc__slr_l, kc__slr_t, FIELD);   \
    }                                                  \
                                                       \
    *(HEAD) = kc__slr_l;                               \
  } while (0)

// Iterator for slists using FIELD. VAR may be a declaration (see iter.h).
#define kc_slist_foreach(VAR, HEAD, FIELD)                                     \
  KC__FOREACH(VAR, kc__fe_p,                                                   \
              (typeof_unqual(kc_slist_first(HEAD)) kc__fe_p = kc_slist_first(HEAD)), \
              kc__fe_p != NULL, kc__fe_p = kc_slist_next(kc__fe_p, FIELD))

// Checks if this is the last entry in the iterator.
#define kc_slist_foreach_is_last(ENTRY, FIELD) \
  (kc_slist_next((ENTRY), FIELD) == NULL)

// Iterator for slists, starting from ENTRY, rather than HEAD.
#define kc_slist_foreach_entry(VAR, ENTRY, FIELD)                \
  KC__FOREACH(VAR, kc__fe_p, (typeof(ENTRY) kc__fe_p = (ENTRY)), \
              kc__fe_p != NULL, kc__fe_p = kc_slist_next(kc__fe_p, FIELD))

// Iterator for slists using FIELD, returns a 2-star reference for use with
// slist_remove.
#define kc_slist_mut_foreach(VAR, HEAD, FIELD)                                 \
  KC__FOREACH(VAR, kc__fe_p,                                                   \
              (typeof_unqual(&kc_slist_first(HEAD)) kc__fe_p = &kc_slist_first(HEAD)), \
              *kc__fe_p != NULL, kc__fe_p = &kc_slist_next(*kc__fe_p, FIELD))

// Removes the given entry from the list.
#define kc_slist_remove(ENTRY_PTR, FIELD)            \
  do {                                               \
    auto kc__slr_p = (ENTRY_PTR);                    \
                                                     \
    kc_requires_valid(kc__slr_p);                    \
                                                     \
    if (*kc__slr_p != NULL) {                        \
      *kc__slr_p = kc_slist_next(*kc__slr_p, FIELD); \
    }                                                \
  } while (0)

// Get the length of the slist using FIELD.
#define kc_slist_len(HEAD, FIELD)                                      \
  ({                                                                   \
    size_t kc__sll_n = 0;                                              \
                                                                       \
    kc_requires(kc_slist_valid((HEAD), FIELD));                        \
                                                                       \
    kc_slist_foreach([[maybe_unused]] auto kc__sll_e, (HEAD), FIELD) { \
      ++kc__sll_n;                                                     \
    }                                                                  \
                                                                       \
    kc__sll_n; })

////////////////////////////////////////////////////////////////////////////////
// Doubly linked list (dlist)
//
// As BSD's LIST (sys/queue.h): an entry links to the next entry, and back to
// the pointer which points to it, the previous entry's next or the head's
// first. So any entry is removed in constant time, without the head.
//
// DLIST_DECL(block_list, struct block);
// struct block { ...; dlist_field_t(struct block) link; };
//
// struct block_list free;
// dlist_init(&free);
// dlist_insert(&free, b, link);
// dlist_remove(b, link);
//
// Checks follow BSD's QUEUEDEBUG: an operation requires its entries' links to
// point back at them, and removing clears an entry's links, so removing it
// again fails.

// Declare a dlist NAME of elements TYPE (or an anonymous one, eliding NAME).
#define KC_DLIST_DECL(NAME, TYPE) \
  struct NAME { TYPE* dlisth_head; }

#define kc_dlist_t(TYPE) KC_DLIST_DECL(, TYPE)

// Declare the field in a struct for its dlist links.
#define kc_dlist_field_t(TYPE) \
  struct { TYPE* dliste_next; TYPE** dliste_prev; }

// Initialize the dlist at HEAD, empty.
#define kc_dlist_init(HEAD)           \
  do {                                \
    auto kc__dli_h = (HEAD);          \
                                      \
    kc_requires_valid(kc__dli_h);     \
                                      \
    kc_dlist_first(kc__dli_h) = NULL; \
  } while (0)

// Initialize the dlist field FIELD of entry E, unlinked. An entry must start
// unlinked to be inserted, so inserting it twice is caught.
#define kc_dlist_field_init(E, FIELD)         \
  do {                                        \
    auto kc__dlfi_e = (E);                    \
                                              \
    kc_requires_valid(kc__dlfi_e);            \
                                              \
    kc_dlist_next(kc__dlfi_e, FIELD) = NULL;  \
    kc__dlist_back(kc__dlfi_e, FIELD) = NULL; \
  } while (0)

// Initialize a dlist entry field, unlinked, using assignment.
#define kc_dlist_field_new(ENTRY) \
  { NULL, NULL }

// Check if the dlist is empty.
#define kc_dlist_is_empty(HEAD) \
  ((HEAD)->dlisth_head == NULL)

// Get the first element of the dlist.
#define kc_dlist_first(HEAD) \
  ((HEAD)->dlisth_head)

// Get the element after ENTRY, using FIELD.
#define kc_dlist_next(ENTRY, FIELD) \
  ((ENTRY)->FIELD.dliste_next)

// Check whether ENTRY is in a dlist, by FIELD: removing clears its links.
#define kc_dlist_linked(ENTRY, FIELD) \
  ((ENTRY)->FIELD.dliste_prev != NULL)

// Insert ENTRY first in the dlist at HEAD, using FIELD.
#define kc_dlist_insert(HEAD, ENTRY, FIELD)                          \
  do {                                                               \
    auto kc__dlin_h = (HEAD);                                        \
    auto kc__dlin_e = (ENTRY);                                       \
                                                                     \
    kc_requires_valid(kc__dlin_h, kc__dlin_e);                       \
    kc_requires(!kc_dlist_linked(kc__dlin_e, FIELD));                \
    kc_requires(kc_dlist_is_empty(kc__dlin_h)                        \
                || kc__dlist_back(kc_dlist_first(kc__dlin_h), FIELD) \
                     == &kc_dlist_first(kc__dlin_h));                \
                                                                     \
    kc__dlist_link(&kc_dlist_first(kc__dlin_h), kc__dlin_e, FIELD);  \
  } while (0)

// Insert ENTRY after AT, which is in a dlist, using FIELD.
#define kc_dlist_insert_after(AT, ENTRY, FIELD)                           \
  do {                                                                    \
    auto kc__dlia_a = (AT);                                               \
    auto kc__dlia_e = (ENTRY);                                            \
                                                                          \
    kc_requires_valid(kc__dlia_a, kc__dlia_e);                            \
    kc_requires(!kc_dlist_linked(kc__dlia_e, FIELD));                     \
    kc_requires(kc__dlist_linked_back(kc__dlia_a, FIELD));                \
                                                                          \
    kc__dlist_link(&kc_dlist_next(kc__dlia_a, FIELD), kc__dlia_e, FIELD); \
  } while (0)

// Insert ENTRY before AT, which is in a dlist, using FIELD.
#define kc_dlist_insert_before(AT, ENTRY, FIELD)                          \
  do {                                                                    \
    auto kc__dlib_a = (AT);                                               \
    auto kc__dlib_e = (ENTRY);                                            \
                                                                          \
    kc_requires_valid(kc__dlib_a, kc__dlib_e);                            \
    kc_requires(!kc_dlist_linked(kc__dlib_e, FIELD));                     \
    kc_requires(kc__dlist_linked_back(kc__dlib_a, FIELD));                \
                                                                          \
    kc__dlist_link(kc__dlist_back(kc__dlib_a, FIELD), kc__dlib_e, FIELD); \
  } while (0)

// Remove ENTRY, which is in a dlist, from it, using FIELD; its links are
// cleared.
#define kc_dlist_remove(ENTRY, FIELD)                                      \
  do {                                                                     \
    auto kc__dlr_e = (ENTRY);                                              \
                                                                           \
    kc_requires_valid(kc__dlr_e);                                          \
    kc_requires(kc__dlist_linked_back(kc__dlr_e, FIELD));                  \
                                                                           \
    auto kc__dlr_n = kc_dlist_next(kc__dlr_e, FIELD);                      \
                                                                           \
    if (kc__dlr_n != NULL) {                                               \
      kc__dlist_back(kc__dlr_n, FIELD) = kc__dlist_back(kc__dlr_e, FIELD); \
    }                                                                      \
                                                                           \
    *kc__dlist_back(kc__dlr_e, FIELD) = kc__dlr_n;                         \
    kc_dlist_next(kc__dlr_e, FIELD) = NULL;                                \
    kc__dlist_back(kc__dlr_e, FIELD) = NULL;                               \
  } while (0)

// Remove the first element of the dlist at HEAD, which must not be empty,
// storing it in FIRST.
#define kc_dlist_pop(HEAD, FIRST, FIELD)               \
  do {                                                 \
    auto kc__dlp_h = (HEAD);                           \
                                                       \
    kc_requires_valid(kc__dlp_h);                      \
    kc_requires(!kc_dlist_is_empty(kc__dlp_h));        \
                                                       \
    FIRST = kc_dlist_first(kc__dlp_h);                 \
    kc_dlist_remove(kc_dlist_first(kc__dlp_h), FIELD); \
  } while (0)

// Iterate over the dlist at HEAD using FIELD, setting VAR (which may be a
// declaration). The next element is read before the body, so the body may
// remove the current one.
#define kc_dlist_foreach(VAR, HEAD, FIELD)                                     \
  KC__FOREACH(VAR, kc__fe_p,                                                   \
              (typeof_unqual(kc_dlist_first(HEAD)) kc__fe_p = kc_dlist_first(HEAD), \
               kc__fe_n = kc__fe_p ? kc_dlist_next(kc__fe_p, FIELD) : NULL),   \
              kc__fe_p != NULL,                                                \
              (kc__fe_p = kc__fe_n,                                            \
               kc__fe_n = kc__fe_p ? kc_dlist_next(kc__fe_p, FIELD) : NULL))

// Check the invariant of the dlist at HEAD using FIELD: each element's back
// link points at the pointer to it, and it has no cycle. Takes time linear
// in its length.
#define kc_dlist_valid(HEAD, FIELD) ({                                    \
  auto kc__dlv_h = (HEAD);                                                \
  bool kc__dlv_ok = kc__dlv_h != NULL;                                    \
  typeof_unqual(kc_dlist_first(kc__dlv_h)) kc__dlv_s                      \
    = kc__dlv_ok ? kc_dlist_first(kc__dlv_h) : NULL;                      \
  typeof_unqual(kc__dlv_s) kc__dlv_f = kc__dlv_s;                         \
                                                                          \
  if (kc__dlv_ok && kc__dlv_s != NULL) {                                  \
    kc__dlv_ok = kc__dlist_back(kc__dlv_s, FIELD)                         \
                 == &kc_dlist_first(kc__dlv_h);                           \
  }                                                                       \
                                                                          \
  /* S checks links one step at a time; F, two steps, finds a cycle. */   \
  while (kc__dlv_ok && kc__dlv_s != NULL) {                               \
    typeof_unqual(kc__dlv_s) kc__dlv_n = kc_dlist_next(kc__dlv_s, FIELD); \
                                                                          \
    kc__dlv_ok = kc__dlv_n == NULL                                        \
                 || kc__dlist_back(kc__dlv_n, FIELD)                      \
                      == &kc_dlist_next(kc__dlv_s, FIELD);                \
    kc__dlv_s = kc__dlv_n;                                                \
                                                                          \
    if (kc__dlv_f != NULL && kc_dlist_next(kc__dlv_f, FIELD) != NULL) {   \
      kc__dlv_f = kc_dlist_next(kc_dlist_next(kc__dlv_f, FIELD), FIELD);  \
      kc__dlv_ok = kc__dlv_ok && kc__dlv_s != kc__dlv_f;                  \
    }                                                                     \
  }                                                                       \
                                                                          \
  kc__dlv_ok;                                                             \
})

// Get the length of the dlist at HEAD using FIELD.
#define kc_dlist_len(HEAD, FIELD)                                      \
  ({                                                                   \
    size_t kc__dll_n = 0;                                              \
                                                                       \
    kc_requires(kc_dlist_valid((HEAD), FIELD));                        \
                                                                       \
    kc_dlist_foreach([[maybe_unused]] auto kc__dll_e, (HEAD), FIELD) { \
      ++kc__dll_n;                                                     \
    }                                                                  \
                                                                       \
    kc__dll_n; })

// The back link of ENTRY: the pointer which points to it.
#define kc__dlist_back(ENTRY, FIELD) \
  ((ENTRY)->FIELD.dliste_prev)

// Whether ENTRY is linked, with its neighbours' links pointing back at it.
#define kc__dlist_linked_back(ENTRY, FIELD)                    \
  (kc_dlist_linked((ENTRY), FIELD)                             \
   && *kc__dlist_back((ENTRY), FIELD) == (ENTRY)               \
   && (kc_dlist_next((ENTRY), FIELD) == NULL                   \
       || kc__dlist_back(kc_dlist_next((ENTRY), FIELD), FIELD) \
            == &kc_dlist_next((ENTRY), FIELD)))

// Link ENTRY in where *AT points: before *AT, after the pointer AT.
#define kc__dlist_link(AT, ENTRY, FIELD)                                     \
  do {                                                                       \
    auto kc__dll_at = (AT);                                                  \
    auto kc__dll_e = (ENTRY);                                                \
                                                                             \
    kc_dlist_next(kc__dll_e, FIELD) = *kc__dll_at;                           \
                                                                             \
    if (*kc__dll_at != NULL) {                                               \
      kc__dlist_back(*kc__dll_at, FIELD) = &kc_dlist_next(kc__dll_e, FIELD); \
    }                                                                        \
                                                                             \
    *kc__dll_at = kc__dll_e;                                                 \
    kc__dlist_back(kc__dll_e, FIELD) = kc__dll_at;                           \
  } while (0)

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_LIST)
#define SLIST_DECL              KC_SLIST_DECL
#define slist_t                 kc_slist_t
#define slist_field_t           kc_slist_field_t
#define slist_init              kc_slist_init
#define slist_field_init        kc_slist_field_init
#define slist_new               kc_slist_new
#define slist_field_new         kc_slist_field_new
#define slist_is_empty          kc_slist_is_empty
#define slist_first             kc_slist_first
#define slist_next              kc_slist_next
#define slist_rest              kc_slist_rest
#define slist_insert            kc_slist_insert
#define slist_remove_head       kc_slist_remove_head
#define slist_pop               kc_slist_pop
#define slist_dropall           kc_slist_dropall
#define slist_reverse           kc_slist_reverse
#define slist_foreach           kc_slist_foreach
#define slist_foreach_is_last   kc_slist_foreach_is_last
#define slist_foreach_entry     kc_slist_foreach_entry
#define slist_mut_foreach       kc_slist_mut_foreach
#define slist_remove            kc_slist_remove
#define slist_len               kc_slist_len
#define slist_valid             kc_slist_valid
#define DLIST_DECL              KC_DLIST_DECL
#define dlist_t                 kc_dlist_t
#define dlist_field_t           kc_dlist_field_t
#define dlist_init              kc_dlist_init
#define dlist_field_init        kc_dlist_field_init
#define dlist_field_new         kc_dlist_field_new
#define dlist_is_empty          kc_dlist_is_empty
#define dlist_first             kc_dlist_first
#define dlist_next              kc_dlist_next
#define dlist_linked            kc_dlist_linked
#define dlist_insert            kc_dlist_insert
#define dlist_insert_after      kc_dlist_insert_after
#define dlist_insert_before     kc_dlist_insert_before
#define dlist_remove            kc_dlist_remove
#define dlist_pop               kc_dlist_pop
#define dlist_foreach           kc_dlist_foreach
#define dlist_valid             kc_dlist_valid
#define dlist_len               kc_dlist_len
#endif
