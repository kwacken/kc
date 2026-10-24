#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// type.h - Useful macros for manipulating types.
//
// Included in "prelude.h".
//
////////////////////////////////////////////////////////////////////////////////

#include <stddef.h>

// Get TYPE as a pointer type. TYPE is used through typeof, so declarator
// types such as void (*)(void) work.
/////
// pointer(int) i.e. int*
#define kc_pointer(TYPE) \
  typeof(typeof(TYPE) *)

// Get the type of a pointer to a const TYPE: the pointee is const, even when
// TYPE is itself a pointer.
/////
// const_pointer(int) i.e. const int*
// const_pointer(int*) i.e. int* const*, not const int**
#define kc_const_pointer(TYPE) \
  typeof(const typeof(TYPE) *)

// Check whether TYPE is a pointer type, including function pointers, as an
// integer constant expression. (Array types decay, so count as pointers.)
/////
// static_assert(is_pointer(struct node*) && !is_pointer(int));
#define kc_is_pointer(TYPE) \
  (__builtin_classify_type((typeof(TYPE)) {}) == KC__POINTER_TYPE_CLASS)

// Get a (null) pointer value of TYPE.
/////
// pointer(int) x = pointer_val(int);
//   i.e. int* x = NULL;
#define kc_pointer_val(TYPE) \
  ((kc_pointer(TYPE)) NULL)

// Get TYPE as the type of an array of length LEN.
/////
// array(int, 2) x = { 1, 2 };
#define kc_array(TYPE, LEN) \
  typeof(typeof(TYPE) [ LEN ])

// Get the type of the value under pointer PTR.
/////
// int* x;
// derefed(x) i.e. int
#define kc_derefed(PTR) \
  typeof(*(PTR))

// Cast VAL to TYPE.
/////
// int x; char* p = cast(char*, &x);
#define kc_cast(TYPE, ...) \
  ((TYPE) (__VA_ARGS__))

// View PTR as a pointer to bytes.
// NOTE: char is the only type which may alias any other under strict aliasing.
/////
// int x = 5; const char* p = as_bytes(&x);
#define kc_as_bytes(PTR) \
  (kc_cast(kc_pointer(const char), (PTR)))

// Get the type of the field MEMBER of TYPE.
/////
// struct coord { int x, y; };
// member_typeof(struct coord, x) i.e. int
#define kc_member_typeof(TYPE, MEMBER) \
  typeof(kc_pointer_val(TYPE)->MEMBER)

// Get the type of the ARRAY_TYPE's elements.
/////
// array_elem_typeof(array(int, 5)) i.e. int
#define kc_array_elem_typeof(ARRAY_TYPE) \
  typeof(**(kc_pointer_val(ARRAY_TYPE)))

// Get the size of the field MEMBER of TYPE.
/////
// struct coord { int x, y; };
// member_sizeof(struct coord, x) i.e. sizeof(int)
#define kc_member_sizeof(TYPE, MEMBER) \
  (sizeof(kc_member_typeof(TYPE, MEMBER)))

// Get the size of the ARRAY_TYPE's elements.
/////
// array_elem_sizeof(array(int, 5)) i.e. sizeof(int)
#define kc_array_elem_sizeof(ARRAY_TYPE) \
  (sizeof(kc_array_elem_typeof(ARRAY_TYPE)))

// Get pointer to base TYPE from pointer PTR to its field MEMBER.
/////
// struct coord { int x, y; };
// struct coord pt = { .x = 4, .y = 3 };
// containerof(&pt.y, struct coord, y) i.e. &pt
#define kc_containerof(PTR, TYPE, MEMBER) ({                               \
  const kc_pointer(kc_member_typeof(TYPE, MEMBER)) kc__co_m = (PTR);       \
  kc_cast(kc_pointer(TYPE),                                                \
          (const void*) (kc_as_bytes(kc__co_m) - offsetof(TYPE, MEMBER))); \
})

////////////////////////////////////////////////////////////////////////////////
// Private

// GCC's (and Clang's) __builtin_classify_type of a pointer type.
#define KC__POINTER_TYPE_CLASS 5

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_TYPE)
#define pointer           kc_pointer
#define const_pointer     kc_const_pointer
#define is_pointer        kc_is_pointer
#define pointer_val       kc_pointer_val
#define array             kc_array
#define derefed           kc_derefed
#define cast              kc_cast
#define as_bytes          kc_as_bytes
#define member_typeof     kc_member_typeof
#define array_elem_typeof kc_array_elem_typeof
#define member_sizeof     kc_member_sizeof
#define array_elem_sizeof kc_array_elem_sizeof
#define containerof       kc_containerof
#endif
