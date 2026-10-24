#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// sum.h - Sum types (tagged unions).
//
// SUM_DECL(shape,
//   (circle, double),
//   (rect,   struct { double w, h; }),
//   (empty));
//
// struct shape s = sum_new(struct shape, rect, .w = 2, .h = 3);
//
// switch (s.tag) {
// case sum_tag(&s, circle): ... s.circle ...; break;
// case sum_tag(&s, rect):   ... s.rect.w ...; break;
// case sum_tag(&s, empty):  break;
// }
//
// A zero-initialized sum holds its first variant. Variant names are local to
// their sum, and -Wswitch-enum reports variants missing from a switch. An
// array payload cannot be initialized by sum_new; set the variant, then fill
// it, or wrap the array in a struct.
//
////////////////////////////////////////////////////////////////////////////////

#include "prelude.h"
#include "pp.h"

// Declare sum type NAME with variants (VARIANT, TYPE) or payload-less
// (VARIANT).
#define KC_SUM_DECL(NAME, ...)                                     \
  struct NAME {                                                    \
    enum : unsigned char {                                         \
      KC__FOR_EACH(KC__SUM_ENUM, NAME, __VA_ARGS__)                \
    } tag;                                                         \
    union {                                                        \
      KC__FOR_EACH(KC__SUM_FIELD, NAME, __VA_ARGS__)               \
      KC__SUM_TAGS(KC__FOR_EACH(KC__SUM_MARK, NAME, __VA_ARGS__)); \
    };                                                             \
  }

// Get the tag of VARIANT for the sum at S, as a constant expression.
/////
// case sum_tag(&s, rect): ...
#define kc_sum_tag(S, VARIANT) \
  (sizeof(*(S)->kc__tags[0].VARIANT) - 1)

// Check the invariant of the sum at S: it holds one of its variants.
#define kc_sum_valid(S) ({                                 \
  auto kc__sv_s = (S);                                     \
  kc__sv_s != NULL && (size_t) kc__sv_s->tag               \
    < sizeof(kc__sv_s->kc__tags[0]) / sizeof(char (*)[1]); \
})

// Create a sum of TYPE holding VARIANT, with payload initializer ....
/////
// sum_new(struct shape, circle, 1.0)
// sum_new(struct shape, rect, .w = 2, .h = 3)
// sum_new(struct shape, empty)
#define kc_sum_new(TYPE, VARIANT, ...)                                         \
  ((TYPE) {                                                                    \
    .tag = kc_sum_tag(kc_pointer_val(TYPE), VARIANT)                           \
    __VA_OPT__(, .VARIANT = (kc_member_typeof(TYPE, VARIANT)) { __VA_ARGS__ }) \
  })

// Set the sum at S to VARIANT, with payload initializer ....
#define kc_sum_set(S, VARIANT, ...)                                            \
  do {                                                                         \
    auto kc__ss_s = (S);                                                       \
                                                                               \
    kc_requires_valid(kc__ss_s);                                               \
                                                                               \
    *kc__ss_s = kc_sum_new(typeof(*kc__ss_s), VARIANT __VA_OPT__(,) __VA_ARGS__); \
  } while (0)

// Check if the sum at S holds VARIANT.
#define kc_sum_is(S, VARIANT) ({                  \
  auto kc__si_s = (S);                            \
                                                  \
  kc_requires(kc_sum_valid(kc__si_s));            \
                                                  \
  kc__si_s->tag == kc_sum_tag(kc__si_s, VARIANT); \
})

// Get a pointer to the payload of VARIANT in the sum at S, which must hold it.
#define kc_sum_get(S, VARIANT) ({                                          \
  auto kc__sg_s = (S);                                                     \
                                                                           \
  kc_assertf(kc_sum_is(kc__sg_s, VARIANT), "Sum does not hold " #VARIANT); \
                                                                           \
  &kc__sg_s->VARIANT;                                                      \
})

////////////////////////////////////////////////////////////////////////////////
// Private
//
// Each variant has a marker member whose type, pointer to char[TAG + 1],
// encodes its tag. sizeof reads it back without evaluating anything, giving a
// constant from only a value and a variant name. The markers occupy no space:
// they are a zero-length array, packed so they impose no alignment. Being all
// pointers, their struct's size also counts the variants.

#define KC__SUM_TAGS(...) struct [[gnu::packed]] { __VA_ARGS__ } kc__tags[0]

#define KC__SUM_NAME(VARIANT, ...) VARIANT
#define KC__SUM_CONST(NAME, V) KC__CAT(NAME, KC__CAT(__, KC__SUM_NAME V))

#define KC__SUM_ENUM(NAME, V) KC__SUM_CONST(NAME, V),
#define KC__SUM_MARK(NAME, V) char (*KC__SUM_NAME V)[KC__SUM_CONST(NAME, V) + 1];
#define KC__SUM_FIELD(NAME, V) KC__SUM_FIELD_ V
#define KC__SUM_FIELD_(VARIANT, ...) __VA_OPT__(typeof(__VA_ARGS__) VARIANT;)

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_SUM)
#define SUM_DECL KC_SUM_DECL
#define sum_tag  kc_sum_tag
#define sum_new  kc_sum_new
#define sum_set  kc_sum_set
#define sum_is   kc_sum_is
#define sum_get   kc_sum_get
#define sum_valid kc_sum_valid
#endif
