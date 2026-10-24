#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// attr.h - Attributes which not every supported compiler has.
//
// Each expands to nothing where unsupported. Attributes which both GCC and
// Clang support are written directly, e.g. [[gnu::nonnull]],
// [[gnu::returns_nonnull]], [[gnu::alloc_size(1)]].
//
// Included in "prelude.h".
//
////////////////////////////////////////////////////////////////////////////////

// The flexible array member is counted by member F, for bounds checks.
/////
// struct buf { size_t n; char data[] KC_COUNTED_BY(n); };
#if __has_c_attribute(gnu::counted_by)
#  define KC_COUNTED_BY(F) [[gnu::counted_by(F)]]
#else
#  define KC_COUNTED_BY(F)
#endif

// The function returns memory to be released by DEALLOC, which takes it as
// argument I. The analyzer (-fanalyzer) reports leaks, double releases, and
// releases by the wrong function. Both functions become noinline, and must be
// defined in another translation unit: when it sees their bodies, GCC 14's
// analyzer reports false leaks and mismatches.
/////
// KC_DEALLOC(buf_destroy, 1) struct buf* buf_create();
#if defined(__GNUC__) && !defined(__clang__)
#  define KC_DEALLOC(DEALLOC, I) [[gnu::malloc(DEALLOC, I)]]
#else
#  define KC_DEALLOC(DEALLOC, I)
#endif

// The function accesses the pointer argument P with MODE (read_only,
// write_only, read_write, none), optionally with its size in argument N.
/////
// KC_ACCESS(read_only, 1, 2) size_t hash(const void* key, size_t len);
#if __has_c_attribute(gnu::access)
#  define KC_ACCESS(MODE, ...) [[gnu::access(MODE, __VA_ARGS__)]]
#else
#  define KC_ACCESS(MODE, ...)
#endif
