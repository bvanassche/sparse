#include "pragma-once-alt-path.h"
#include "../validation/pragma-once-alt-path.h"

static enum pragma_once_alt_enum multi_tu_val = PRAGMA_ONCE_ALT_A;

/*
 * check-name: #pragma once multi-TU reset with alternate paths
 * check-command: sparse -Wno-decl $file $file
 */
