// char* keys have no default: hashing a C string by address is rarely meant.
#include "kc/hmap.h"

#ifdef KC_FAIL
HSET_DECL(names, const char*);
#else
HSET_DECL(names, string_t);
#endif
