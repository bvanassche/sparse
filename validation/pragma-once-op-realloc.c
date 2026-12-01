#include "pragma-once-op-realloc.h"
#include "pragma-once-op-realloc.h"

static struct pragma_once_op_realloc g;

/*
 * check-name: _Pragma("once") after #include directives grew the stream table
 * check-description: The #include directives between the parentheses
 *	reallocate input_streams; the stream must not be cached across them.
 */
