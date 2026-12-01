#ifndef DIAG_H
#define DIAG_H

#include <stdbool.h>
#include <stddef.h>
#include "lib.h"

struct stream;
struct token;

enum diag_action {
	DIAG_DEFAULT = 0,
	DIAG_IGNORED = 1,
	DIAG_WARNING = 2,
	DIAG_ERROR   = 3,
};

enum diag_id {
	DIAG_TS_ATTRIBUTES = 0,
	DIAG_TS_ANALYSIS,
	DIAG_TS_PRECISE,
	DIAG_TS_POINTER,
	DIAG_TS_NEGATIVE,
	DIAG_TS_BETA,
	DIAG_TS_VERBOSE,
	/* General sparse warnings */
	DIAG_CONTEXT,
	DIAG_DECL,
	DIAG_SHADOW,
	DIAG_UNKNOWN_ATTRIBUTE,
	DIAG_GENERAL,
	DIAG_COUNT
};

void diag_save_base_state(void);
void diag_reset_tu(void);
unsigned int diag_current_state(void);
void diag_pragma_push(void);
void diag_pragma_pop(void);
void diag_pragma_set(struct position pos, enum diag_action action, const char *opt);
bool diag_handle_pragma_tokens(struct token *token);
bool diag_handle_pragma_string(struct stream *stream, struct position pos,
			       const char *raw, size_t len);

enum diag_action diag_state_action(unsigned int state, enum diag_id id);
enum diag_action diag_resolve(struct position pos, enum diag_id id, int cmdline_enabled);
bool diag_is_enabled(struct position pos, enum diag_id id, int cmdline_enabled);
bool diag_has_pragmas(void);
bool diag_ts_any_pragma_enabled(void);

extern void diag_emit(struct position pos, enum diag_action action,
		      const char *fmt, ...) FORMAT_ATTR(3);

#endif /* DIAG_H */
