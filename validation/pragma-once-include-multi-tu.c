#include "../validation/pragma-once-alt-path.h"

static enum pragma_once_alt_enum inc_multi_tu_val = PRAGMA_ONCE_ALT_A;

/*
 * check-name: #pragma once -include multi-TU deduplication with alternate paths
 * check-command: sparse -Wno-decl -include pragma-once-alt-path.h $file $file
 */
