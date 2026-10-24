#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// str.h - Non-owning, non-null-terminated strings.
//
// A string is a parray of const char, so all parray operations apply to it.
//
////////////////////////////////////////////////////////////////////////////////

#include <string.h>

#include "prelude.h"
#include "parray.h"

typedef kc_parray_t(const char) kc_string_t;

[[maybe_unused]]
static const kc_string_t KC_NULL_STRING = kc_parray_null;

#define kc_string_fmt "%.*s"

// Expand STR into the arguments for kc_string_fmt.
/////
// printf("name: " string_fmt "\n", string_fmt_arg(name));
#define kc_string_fmt_arg(STR) \
  (int)kc_string_len((STR)), kc_string_raw((STR))

// Convert constant string literal into a string.
/////
// string_t msg = as_string_t("Hello, world!");
#define kc_as_string_t(CST) \
  kc_string((CST), kc_array_len((CST)) - 1)

// Create a new string.
/////
// Return value relies on the resources in str.
static inline kc_string_t
kc_string(const char* str, size_t);

// Return underlying char array pointer.
static inline const char* kc_string_raw(kc_string_t);

// Return the length of the string.
static inline size_t kc_string_len(kc_string_t);

// Check if two strings are equal.
static inline bool kc_string_eq(kc_string_t, kc_string_t);

// Check the invariant of the string: its pointer is null only if it is empty.
#define kc_string_valid(STR) ({  \
  kc_string_t kc__stv_s = (STR); \
  kc_parray_valid(&kc__stv_s);   \
})

// Iterate over contents of the string at STR using VAR.
/////
// const char* c; string_foreach(c, &str) { ... }
#define kc_string_foreach(VAR, STR) \
  kc_parray_foreach(VAR, STR)

////////////////////////////////////////////////////////////////////////////////
// Private

[[nodiscard, maybe_unused]] static inline kc_string_t
kc_string(const char* val, size_t len) {
  kc_requires_valid_n(val, len);
  kc_assigns();
  kc_ensures(kc_result.val == val && kc_result.len == len);

  kc_string_t res;
  kc_parray_init(&res, val, len);
  return res;
}

[[nodiscard, maybe_unused]] static inline const char*
kc_string_raw(kc_string_t str) {
  kc_assigns();
  kc_ensures(kc_result == str.val);

  return kc_parray_raw(&str);
}

[[nodiscard, maybe_unused]] static inline size_t
kc_string_len(kc_string_t str) {
  kc_assigns();
  kc_ensures(kc_result == str.len);

  return kc_parray_len(&str);
}

[[nodiscard, maybe_unused]] static inline bool
kc_string_eq(kc_string_t str1, kc_string_t str2) {
  kc_requires(kc_string_valid(str1) && kc_string_valid(str2));
  kc_assigns();
  kc_ensures(kc_result
             == (str1.len == str2.len
                 && (str1.len == 0 || !memcmp(str1.val, str2.val, str1.len))));

  // memcmp requires valid pointers even for length 0, e.g. NULL_STRING.
  return kc_string_len(str1) == kc_string_len(str2)
         && (kc_string_len(str1) == 0
             || !memcmp(kc_string_raw(str1), kc_string_raw(str2),
                        kc_string_len(str1)));
}

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_STRING)
#define string_t       kc_string_t
#define NULL_STRING    KC_NULL_STRING
#define string_fmt     kc_string_fmt
#define string_valid   kc_string_valid
#define string_fmt_arg kc_string_fmt_arg
#define as_string_t    kc_as_string_t
#define string         kc_string
#define string_raw     kc_string_raw
#define string_len     kc_string_len
#define string_eq      kc_string_eq
#define string_foreach kc_string_foreach
#endif
