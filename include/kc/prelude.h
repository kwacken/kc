#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// prelude.h - Core macros expected everywhere.
//
// Requires C23 with GNU extensions (GCC or Clang).
//
// Every public name is prefixed with kc_ (or KC_), and private names with kc__.
// Each header also defines unprefixed aliases, e.g. vec_push for kc_vec_push.
// Define KC_NO_ALIAS to disable all aliases, or KC_NO_ALIAS_<MODULE> to
// disable those of a single module.
//
////////////////////////////////////////////////////////////////////////////////

#if !defined(__GNUC__) || __STDC_VERSION__ <= 201710L
#error "kc requires C23 with GNU extensions (-std=gnu23)."
#endif

#include <stddef.h>
#include <stdint.h>

#include "pp.h"
#include "attr.h"
#include "type.h"
#include "util.h"
#include "contract.h"
#include "iter.h"
