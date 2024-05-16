#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// byte_vec.h - A byte vector implementation based on vec.h
//
////////////////////////////////////////////////////////////////////////////////

#include "vec.h"
#include "basic.h"
#include <limits.h>



VEC_DECL(byte_vec, unsigned char);

static inline
bool byte_vec_get(struct byte_vec* vec, size_t idx) {
  size_t index = idx / CHAR_BIT;
  unsigned char point = vec_get(vec, index);
  idx                 = idx & (CHAR_BIT - 1);
  return (point >> idx) & 0x1;
}

static inline void
byte_vec_set(struct byte_vec* vec, size_t idx, bool val) {
  size_t index = idx / CHAR_BIT;
  unsigned char* point = &vec_get(vec, index);
  idx                  = idx & (CHAR_BIT - 1);
  unsigned char pt     = *point;
  pt &= ~(0x1 << idx);
  pt |= (val << idx);
  *point = pt;
}


