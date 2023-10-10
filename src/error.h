#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// error.h - Simple error handling type and utilities.
//
// The basic interface of this header relies on "subtyping" the struct error
// type. This is done by defining an error subtype as follows:
//
// struct my_error {
//   ERROR_SUBTYPE(MY_ERROR1, MY_ERROR2, ...) tag;
//   ...
// };
//
// This allows non-error status to be represented by a tag of 0, ERROR_NONE,
// created with the error_none macro.
//
////////////////////////////////////////////////////////////////////////////////
//
// TODO:
//  - Create a printable and castable version for use with setjmp.
//  - Add setjmp capabilities.

#include <setjmp.h>
#include <errno.h>

#include "basic.h"

////////////////////////////////////////////////////////////////////////////////
// Simple error type

typedef bool err_t;
static const err_t __attribute__((unused)) ERR = true;
static const err_t __attribute__((unused)) OK  = false;

////////////////////////////////////////////////////////////////////////////////

#define ERROR_SUBTYPE(FIRST, ...)                                              \
  jmp_buf __exception_buffer;                                                  \
  enum {                                                                       \
    FIRST = ERROR_FIRST,                                                       \
    __VA_ARGS__                                                                \
  } tag

// Create handle to a new error on the local stack.
#define error_create(NAME, TYPE)	   									\
  struct TYPE __impl_ ## TYPE = (struct TYPE) { .tag = (member_typeof(struct TYPE, tag)) ERROR_NONE };	\
  struct TYPE* NAME = & __impl_ ## TYPE

#define error_set(ERR, ...)												\
  do {																	\
    typeof(*(ERR)) __error_tmp_val = (__VA_ARGS__);						\
	memcpy(&((ERR) ->tag), &__error_tmp_val.tag, sizeof(*(ERR)) - sizeof(jmp_buf)); \
  } while(0)


// Evaluate an expression which evals to an error value, return from surrounding
// function if error.
/////
// struct my_error foo() { try_ret(may_error()); ... }
#define try_ret(ERR, ...)                                                      \
  do {                                                                         \
    error_set((ERR), __VA_ARGS__);										\
    if(is_error((ERR))) {                                                     \
      return *(ERR);                                                            \
    }                                                                          \
  } while(0)

// Evaluate an expression which evals to an error value assigned to ERR, jump to
// LABEL if it is an error.
/////
// struct my_error foo() {
//   struct my_error err = error_none(my_error);
//   struct contains_resource x = ...;
//   try_jmp(err, cleanup, may_error());
//   // ...
//   cleanup:
//   free_resource(x);
//   return err;
// }
/////
#define try_jmp(ERR, LABEL, ...)                                               \
  do {                                                                         \
    error_set((ERR), __VA_ARGS__);										\
    if(is_error((ERR)))                                                       \
      goto LABEL;                                                              \
  } while(0)


// Evaluate a block which may assign to ERR and immediately return with longjmp.
/////
// void foo() {
//   struct my_error err = error_none(my_error);
//   struct contains_resource x = ...;
//   try_except(err) {
//     // ...
//   } catch {
//     // Report err
//   }
//
//   free_resource(x);
// }
/////
#define try_except(ERR)							\
  if (setjmp((ERR) ->__exception_buffer) == 0)

#define catch else

#define raise(ERR, ...)							\
  do {											\
    error_set((ERR), __VA_ARGS__);				\
    longjmp((ERR) ->__exception_buffer, 1);		\
  } while(0)

// Converts an error type into the error supertype.
static inline union error_all as_error(void*);

// Checks if the error value represents an error.
static inline bool is_error(void* err);

////////////////////////////////////////////////////////////////////////////////
// Private

struct error {
  jmp_buf __exception_buffer;
  enum {
    ERROR_NONE  = 0,
    ERROR_FIRST = 1
  } tag;
};

union error_all {
  void*         any;
  struct error* error;
};

////////////////////////////////////////////////////////////////////////////////


static inline union error_all __attribute__((const, unused, always_inline))
as_error(void* v) {
  return (union error_all) {.any = v};
}

static inline bool __attribute__((const, unused, always_inline))
is_error(void* err) {
  return as_error(err).error->tag != ERROR_NONE;
}
