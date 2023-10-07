#pragma once

////////////////////////////////////////////////////////////////////////////////
//
// common.h - Common utilities expected everywhere.
//
////////////////////////////////////////////////////////////////////////////////

#ifndef __GNUC__
#error "GCC extension support required."
#endif

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "contract.h"
#include "basic.h"
#include "error.h"
#include "type.h"
#include "util.h"
