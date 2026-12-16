#include "options.h"
#if __has_embed("options.h"
#endif

/*
 * check-name: c23-embed-eof-pos
 * check-command: sparse -std=c23 -Wno-decl -I.. $file
 *
 * check-error-start
preprocessor/c23-embed-eof-pos.c:2:5: error: expected ')'
 * check-error-end
 */
