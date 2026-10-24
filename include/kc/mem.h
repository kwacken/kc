#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// mem.h - Memory annotations for AddressSanitizer and valgrind.
//
// Allocators which carve objects out of larger blocks hide overflows between
// those objects from the tools. Annotations mark the unused bytes as
// inaccessible, so the tools report any access to them.
//
// Annotations are enabled under AddressSanitizer automatically (KC_ASAN), and
// under valgrind with -DKC_VALGRIND (requires <valgrind/memcheck.h>). Otherwise
// they compile to nothing.
//
////////////////////////////////////////////////////////////////////////////////

#include <stddef.h>

#include "contract.h"

#if defined(__SANITIZE_ADDRESS__)
#  define KC_ASAN 1
#elif defined(__has_feature)
#  if __has_feature(address_sanitizer)
#    define KC_ASAN 1
#  endif
#endif

#ifdef KC_ASAN
#  include <sanitizer/asan_interface.h>
#  include <sanitizer/common_interface_defs.h>
#endif

#ifdef KC_VALGRIND
#  include <valgrind/memcheck.h>
#endif

// Whether annotations are enabled.
#if defined(KC_ASAN) || defined(KC_VALGRIND)
#  define KC_MEM_ANNOTATE 1
#else
#  define KC_MEM_ANNOTATE 0
#endif

// Mark the N bytes at P inaccessible.
[[maybe_unused]] static inline void
kc_mem_poison([[maybe_unused]] const void* p, [[maybe_unused]] size_t n) {
  kc_requires_valid_n((const char*) p, n);
  kc_assigns();

#ifdef KC_ASAN
  __asan_poison_memory_region(p, n);
#endif
#ifdef KC_VALGRIND
  VALGRIND_MAKE_MEM_NOACCESS(p, n);
#endif
}

// Mark the N bytes at P accessible, with undefined contents.
[[maybe_unused]] static inline void
kc_mem_unpoison([[maybe_unused]] const void* p, [[maybe_unused]] size_t n) {
  kc_requires_valid_n((const char*) p, n);
  kc_assigns();

#ifdef KC_ASAN
  __asan_unpoison_memory_region(p, n);
#endif
#ifdef KC_VALGRIND
  VALGRIND_MAKE_MEM_UNDEFINED(p, n);
#endif
}

////////////////////////////////////////////////////////////////////////////////
// Private

// Annotate the array A of CAP elements of SIZE bytes, whose first I elements
// were accessible, so that its first J elements are.
[[maybe_unused]] static inline void
kc__mem_array([[maybe_unused]] const void* a, [[maybe_unused]] size_t cap,
              [[maybe_unused]] size_t i, [[maybe_unused]] size_t j,
              [[maybe_unused]] size_t size) {
  kc_requires_valid_n((const char*) a, cap * size);
  kc_requires(i <= cap && j <= cap);
  kc_assigns();

#if KC_MEM_ANNOTATE
  if (a == NULL || i == j) {
    return;
  }

  const char* p = a;
#  ifdef KC_ASAN
  __sanitizer_annotate_contiguous_container(p, p + cap * size, p + i * size,
                                            p + j * size);
#  endif
#  ifdef KC_VALGRIND
  if (j < i) {
    VALGRIND_MAKE_MEM_NOACCESS(p + j * size, (i - j) * size);
  } else {
    VALGRIND_MAKE_MEM_UNDEFINED(p + i * size, (j - i) * size);
  }
#  endif
#endif
}

////////////////////////////////////////////////////////////////////////////////
// Aliases

#if !defined(KC_NO_ALIAS) && !defined(KC_NO_ALIAS_MEM)
#define mem_poison   kc_mem_poison
#define mem_unpoison kc_mem_unpoison
#endif
