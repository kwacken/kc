#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// rc.h - A simple reference counted pointer implementation, non-atomic (TODO)
//
////////////////////////////////////////////////////////////////////////////////

#include "type.h"

// Declare a reference counted pointer type
#define RC_DECL(NAME, TYPE)						\
  struct NAME { TYPE val; size_t count; void (*destructor)(struct NAME*); }

#define rc_t(TYPE)								\
  RC_DECL(, TYPE)

#define rc_new(RC_TYPE, DESTRUCTOR, ...)								\
  (new(RC_TYPE, .val = new(member_typeof(RC_TYPE, val), __VA_ARGS__), .count = 1, .destructor = (DESTRUCTOR)))

#define rc_deref(RC)								\
  ((RC)->val)

#define rc_copy(RC)	({							\
  __auto_type __rc = (RC);						\
  ++__rc->count;								\
  __rc;											\
  })

#define rc_free(RC)								\
  do {											\
	__auto_type __rc = (RC);					\
	__rc->count--;								\
	if (__rc->count <= 0) __rc->destructor(__rc);	\
  } while (0)





