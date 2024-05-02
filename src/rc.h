#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// rc.h - A simple reference counted pointer implementation, non-atomic (TODO)
//
////////////////////////////////////////////////////////////////////////////////

#include "type.h"

// Declare a reference counted pointer type
#define RC_DECL(NAME, TYPE)						\
  struct NAME { size_t count; void (*destructor)(NAME*); pointer(TYPE) ptr; }

#define rc_t(TYPE)								\
  RC_DECL(, TYPE)

#define rc_new(RC_TYPE, DESTRUCTOR, PTR)								\
  (new(RC_TYPE, .count = 1, .destructor = (DESTRUCTOR), .ptr = (PTR)))

#define rc_deref(RC)								\
  (*((RC)->ptr))

#define rc_copy(RC)								\
  (++((RC)->count), (RC))

#define rc_free(RC)								\
  do {											\
	__auto_type __rc = (RC);					\
	__rc->count--;								\
	if (__rc->count <= 0) destructor(__rc);		\
  } while (0)





