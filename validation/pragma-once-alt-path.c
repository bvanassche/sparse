#include "pragma-once-alt-path.h"
#include "./pragma-once-alt-path.h"
#include "../validation/pragma-once-alt-path.h"

#include "pragma-once-alt-guard.h"
#include "../validation/pragma-once-alt-guard.h"
#if PRAGMA_ONCE_ALT_GUARD_COUNT != 1
#error "include guard failed to deduplicate across alternate relative path"
#endif

#undef PRAGMA_ONCE_ALT_GUARD_H
#include "./pragma-once-alt-guard.h"
#if PRAGMA_ONCE_ALT_GUARD_COUNT != 2
#error "undef'd include guard was wrongly skipped via alternate relative path"
#endif

static enum pragma_once_alt_enum val = PRAGMA_ONCE_ALT_A;

/*
 * check-name: #pragma once via alternate relative paths
 */
