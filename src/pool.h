#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// pool.h - A pool allocator
//
// All functions on the ppol have the name form POOL_NAME ## _"function".
//
// Parameters:
//   - POOL_NAME        :: Name of pool allocator
//   - POOL_SIZE        :: Size of elements
//   - POOL_BLOCK_SIZE  :: Block size *in number of elements*
//                           (default: 2024/POOL_SIZE)
//   - POOL_DESTRUCTOR  :: Run on object on every free (default: none)
//   - POOL_COMPACT     :: Automatically compact the pool (default: undefined)
//
////////////////////////////////////////////////////////////////////////////////
// TODO, do not use regions directly for allocation (we want to shrink pull as needed)
// However, allow pools as structures attached to regions so we can unload all when needed
//

#include "basic.h"

////////////////////////////////////////////////////////////////////////////////
// Parameters

#ifndef POOL_NAME
#error "Must provide name for pool allocator."
#define POOL_NAME debug // Debug
#endif

#ifndef POOL_SIZE
#error "Must provide size for pool elements."
#define POOL_SIZE 8 // Debug
#endif

#ifndef POOL_BLOCK_SIZE
#define POOL_BLOCK_SIZE (2024 / POOL_SIZE)
#endif

#ifndef POOL_DESTRUCTOR
#endif

#ifndef POOL_COMPACT
#endif

#define POOL__(NS, ID) NS ## _ ## ID
#define POOL_(NS, ID)  POOL__(NS, ID)
#define POOL(ID)       POOL_(POOL_NAME, ID)

// Create a new pool.
static inline
struct POOL_NAME POOL(new)();


// Allocate in pool.
static inline
void* POOL(alloc)(struct POOL_NAME*);

// Deallocate in pool.
static inline
void POOL(free)(struct POOL_NAME*, void*);

// Attempt to compactify pool.
static inline
void POOL(compact)(struct POOL_NAME*);

// Destroy entire pool, freeing all objects.
static inline
void POOL(destroy)(struct POOL_NAME*);

////////////////////////////////////////////////////////////////////////////////
// Private

#include "list.h"

SLIST_DECL(POOL(free_slist), struct POOL(free_elem));
struct POOL(free_elem) {
  SLIST_ENTRY(struct POOL(free_elem)) slist;
};

static const size_t POOL(REAL_POOL_SIZE) = POOL_BLOCK_SIZE * POOL_SIZE;

SLIST_DECL(POOL(block_slist), struct POOL(block));
struct POOL(block) {
  SLIST_ENTRY(struct POOL(block)) slist;
  char bytes[];
};

struct POOL_NAME {
  struct POOL(block_slist) blocks;
  struct POOL(free_slist)  frees;
};

static inline struct POOL_NAME
POOL(new)() {
  struct POOL_NAME res;
  res = new (
    struct POOL_NAME,
    .blocks = SLIST_HEAD_INIT(&res->blocks),
    .frees  = SLIST_HEAD_INIT(&res->frees)
  );
  return res;
}

// Allocate in pool.
static inline void*
POOL(alloc)(struct POOL_NAME* pool) {
  struct POOL(free_elem)* available;
  struct POOL(block)* new_block;

  if (slist_is_empty(&pool->frees)) {
    new_block = sys_malloc_flex(struct POOL(block), POOL(REAL_POOL_SIZE));
    slist_insert(&pool->blocks, new_block, slist);

    char* p = new_block->bytes;
	char* end = p + POOL(REAL_POOL_SIZE);
	for (; p != end; p += POOL_SIZE) {
	  slist_insert(&pool->frees, cast(struct POOL(free_elem)*, p), slist);
	}
  }
  slist_pop(&pool->frees, available, slist);
  return available;
}

// Deallocate in pool.
static inline void
POOL(free)(struct POOL_NAME* pool, void* ptr) {
#ifdef POOL_DESTRUCTOR
  POOL_DESTRUCTOR(ptr);
#endif
  slist_insert(&pool->frees, cast(struct POOL(free_elem)*, ptr), slist);
#ifdef POOL_COMPACT
  POOL(compact)(pool);
#endif
}

// Attempt to compactify pool.
static inline void
POOL(compact)(struct POOL_NAME* pool) {
  cast(void, pool);
  // TODO
}

// Destroy entire pool, freeing all objects.
static inline void
POOL(destroy)(struct POOL_NAME* pool) {
  struct POOL(block) * curr;
  slist_foreach(curr, &pool->blocks, slist) {
#ifdef POOL_DESTRUCTOR
/*  // TODO Run destructor on allocated.
    char* p = curr->bytes;
	char* end = p + POOL(REAL_POOL_SIZE);
	for (; p != end; p += POOL_SIZE) {
	  slist_insert(&pool->frees, cast(struct POOL(free_elem)*, p), slist);
	}
*/
#endif
	sys_free(curr);
  }
}



