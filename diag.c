/*
 * Diagnostic pragma state tracking (_Pragma / #pragma GCC|clang diagnostic).
 */
#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "diag.h"
#include "token.h"

#define DIAG_STATE_MAX 1023U

struct diag_state_entry {
	unsigned char act[DIAG_COUNT];
};

static struct diag_state_entry *diag_states;
static unsigned int diag_states_nr;
static unsigned int diag_states_cap;
static unsigned int *diag_ht;
static unsigned int diag_ht_cap;

static unsigned int *diag_stack;
static unsigned int diag_stack_nr;
static unsigned int diag_stack_cap;

static unsigned int diag_cur_state;
static bool diag_ts_pragma_enabled;
static bool diag_tu_has_pragmas;
static bool diag_overflow_warned;

static unsigned int diag_base_state;
static unsigned int diag_base_states_nr;
static unsigned int *diag_base_stack;
static unsigned int diag_base_stack_nr;
static unsigned int diag_base_stack_cap;
static bool diag_base_ts_pragma_enabled;
static bool diag_base_tu_has_pragmas;
static bool diag_base_overflow_warned;

static unsigned int diag_entry_hash(const struct diag_state_entry *e)
{
	unsigned int h = 2166136261U;
	unsigned int i;

	for (i = 0; i < DIAG_COUNT; i++) {
		h ^= e->act[i];
		h *= 16777619U;
	}
	return h;
}

static void diag_ht_rebuild(unsigned int new_cap)
{
	unsigned int *nt = calloc(new_cap, sizeof(*nt));
	unsigned int mask = new_cap - 1;
	unsigned int i;

	if (!nt)
		die("out of memory");
	for (i = 0; i < diag_states_nr; i++) {
		unsigned int idx = diag_entry_hash(&diag_states[i]) & mask;
		while (nt[idx])
			idx = (idx + 1) & mask;
		nt[idx] = i + 1;
	}
	free(diag_ht);
	diag_ht = nt;
	diag_ht_cap = new_cap;
}

static void diag_ensure_init(void)
{
	if (diag_states_nr > 0)
		return;
	if (!diag_states_cap) {
		diag_states_cap = 16;
		diag_states = calloc(diag_states_cap, sizeof(*diag_states));
		if (!diag_states)
			die("out of memory");
	}
	memset(&diag_states[0], 0, sizeof(diag_states[0]));
	diag_states_nr = 1;
	diag_cur_state = 0;
	diag_ht_rebuild(32);
}

void diag_save_base_state(void)
{
	diag_ensure_init();
	diag_base_state = diag_cur_state;
	diag_base_states_nr = diag_states_nr;
	diag_base_ts_pragma_enabled = diag_ts_pragma_enabled;
	diag_base_tu_has_pragmas = diag_tu_has_pragmas;
	diag_base_overflow_warned = diag_overflow_warned;
	if (diag_stack_nr > diag_base_stack_cap) {
		diag_base_stack = realloc(diag_base_stack,
					  diag_stack_nr * sizeof(*diag_base_stack));
		if (!diag_base_stack)
			die("out of memory");
		diag_base_stack_cap = diag_stack_nr;
	}
	if (diag_stack_nr)
		memcpy(diag_base_stack, diag_stack,
		       diag_stack_nr * sizeof(*diag_stack));
	diag_base_stack_nr = diag_stack_nr;
}

void diag_reset_tu(void)
{
	unsigned int base_nr;

	diag_ensure_init();
	diag_cur_state = diag_base_state;
	base_nr = diag_base_states_nr ? diag_base_states_nr : 1;
	if (diag_states_nr > base_nr) {
		diag_states_nr = base_nr;
		diag_ht_rebuild(diag_ht_cap ? diag_ht_cap : 32);
	}
	diag_ts_pragma_enabled = diag_base_ts_pragma_enabled;
	diag_tu_has_pragmas = diag_base_tu_has_pragmas;
	diag_overflow_warned = diag_base_overflow_warned;
	if (diag_base_stack_nr > diag_stack_cap) {
		diag_stack = realloc(diag_stack,
				     diag_base_stack_nr * sizeof(*diag_stack));
		if (!diag_stack)
			die("out of memory");
		diag_stack_cap = diag_base_stack_nr;
	}
	if (diag_base_stack_nr)
		memcpy(diag_stack, diag_base_stack,
		       diag_base_stack_nr * sizeof(*diag_stack));
	diag_stack_nr = diag_base_stack_nr;
}

unsigned int diag_current_state(void)
{
	return diag_cur_state;
}

static unsigned int diag_intern(const struct diag_state_entry *entry,
				struct position pos, bool *ok)
{
	unsigned int mask, idx, id;

	if (ok)
		*ok = true;
	diag_ensure_init();
	mask = diag_ht_cap - 1;
	idx = diag_entry_hash(entry) & mask;
	while (diag_ht[idx]) {
		unsigned int cand = diag_ht[idx] - 1;
		if (!memcmp(&diag_states[cand], entry, sizeof(*entry)))
			return cand;
		idx = (idx + 1) & mask;
	}
	if (diag_states_nr > DIAG_STATE_MAX) {
		if (!diag_overflow_warned) {
			diag_overflow_warned = true;
			pos.diag_state = 0;
			warning(pos,
				"diagnostic pragma state limit (%u) exceeded; ignoring further diagnostic state changes",
				DIAG_STATE_MAX);
		}
		if (ok)
			*ok = false;
		return diag_cur_state;
	}
	if (diag_states_nr == diag_states_cap) {
		diag_states_cap *= 2;
		diag_states = realloc(diag_states, diag_states_cap * sizeof(*diag_states));
		if (!diag_states)
			die("out of memory");
	}
	id = diag_states_nr++;
	diag_states[id] = *entry;
	if (diag_states_nr * 2 >= diag_ht_cap) {
		diag_ht_rebuild(diag_ht_cap * 2);
	} else {
		diag_ht[idx] = id + 1;
	}
	return id;
}

void diag_pragma_push(void)
{
	diag_ensure_init();
	if (diag_stack_nr == diag_stack_cap) {
		diag_stack_cap = diag_stack_cap ? diag_stack_cap * 2 : 16;
		diag_stack = realloc(diag_stack, diag_stack_cap * sizeof(*diag_stack));
		if (!diag_stack)
			die("out of memory");
	}
	diag_stack[diag_stack_nr++] = diag_cur_state;
}

void diag_pragma_pop(void)
{
	if (diag_stack_nr > 0)
		diag_cur_state = diag_stack[--diag_stack_nr];
	else
		diag_cur_state = 0;
}

static const struct {
	const char *name;
	enum diag_id id;
} diag_name_map[] = {
	{ "thread-safety-attributes",		DIAG_TS_ATTRIBUTES },
	{ "thread-safety-analysis",		DIAG_TS_ANALYSIS },
	{ "thread-safety-precise",		DIAG_TS_PRECISE },
	{ "thread-safety-pointer",		DIAG_TS_POINTER },
	{ "thread-safety-negative",		DIAG_TS_NEGATIVE },
	{ "thread-safety-beta",			DIAG_TS_BETA },
	{ "thread-safety-verbose",		DIAG_TS_VERBOSE },
	{ "context",				DIAG_CONTEXT },
	{ "decl",				DIAG_DECL },
	{ "shadow",				DIAG_SHADOW },
	{ "unknown-attribute",			DIAG_UNKNOWN_ATTRIBUTE },
	{ "unknown-attributes",			DIAG_UNKNOWN_ATTRIBUTE },
	{ "attributes",				DIAG_UNKNOWN_ATTRIBUTE },
};

void diag_pragma_set(struct position pos, enum diag_action action, const char *opt)
{
	struct diag_state_entry next;
	const char *name;
	bool changed = false;
	bool enables_ts = false;
	unsigned int i;

	if (!opt || opt[0] != '-' || opt[1] != 'W')
		return;
	name = opt + 2;

	diag_ensure_init();
	next = diag_states[diag_cur_state];

	if (!strcmp(name, "thread-safety")) {
		next.act[DIAG_TS_ATTRIBUTES] = action;
		next.act[DIAG_TS_ANALYSIS] = action;
		next.act[DIAG_TS_PRECISE] = action;
		changed = true;
		if (action == DIAG_WARNING || action == DIAG_ERROR)
			enables_ts = true;
	} else if (!strcmp(name, "everything")) {
		for (i = 0; i < DIAG_COUNT; i++)
			next.act[i] = action;
		changed = true;
		if (action == DIAG_WARNING || action == DIAG_ERROR)
			enables_ts = true;
	} else if (!strcmp(name, "all")) {
		for (i = DIAG_CONTEXT; i < DIAG_COUNT; i++) {
			if (i != DIAG_SHADOW && i != DIAG_GENERAL)
				next.act[i] = action;
		}
		changed = true;
	} else if (!strcmp(name, "sparse-all")) {
		for (i = DIAG_CONTEXT; i < DIAG_COUNT; i++)
			next.act[i] = action;
		changed = true;
	} else {
		for (i = 0; i < ARRAY_SIZE(diag_name_map); i++) {
			if (!strcmp(name, diag_name_map[i].name)) {
				enum diag_id id = diag_name_map[i].id;
				next.act[id] = action;
				changed = true;
				if (id == DIAG_TS_ANALYSIS &&
				    (action == DIAG_WARNING || action == DIAG_ERROR))
					enables_ts = true;
				break;
			}
		}
	}

	if (changed) {
		bool interned = true;
		diag_cur_state = diag_intern(&next, pos, &interned);
		if (interned && enables_ts)
			diag_ts_pragma_enabled = true;
		if (diag_cur_state != 0)
			diag_tu_has_pragmas = true;
	}
}

static bool parse_diag_action(const char *s, size_t len, enum diag_action *out)
{
	if (len == 7 && !memcmp(s, "ignored", 7)) {
		*out = DIAG_IGNORED;
		return true;
	}
	if (len == 7 && !memcmp(s, "warning", 7)) {
		*out = DIAG_WARNING;
		return true;
	}
	if (len == 5 && !memcmp(s, "error", 5)) {
		*out = DIAG_ERROR;
		return true;
	}
	if (len == 5 && !memcmp(s, "fatal", 5)) {
		*out = DIAG_ERROR;
		return true;
	}
	return false;
}

static size_t diag_encode_utf8(unsigned int cp, char out[4])
{
	if (cp <= 0x7f) {
		out[0] = (char)cp;
		return 1;
	}
	if (cp <= 0x7ff) {
		out[0] = (char)(0xc0 | (cp >> 6));
		out[1] = (char)(0x80 | (cp & 0x3f));
		return 2;
	}
	if (cp <= 0xffff) {
		out[0] = (char)(0xe0 | (cp >> 12));
		out[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
		out[2] = (char)(0x80 | (cp & 0x3f));
		return 3;
	}
	out[0] = (char)(0xf0 | (cp >> 18));
	out[1] = (char)(0x80 | ((cp >> 12) & 0x3f));
	out[2] = (char)(0x80 | ((cp >> 6) & 0x3f));
	out[3] = (char)(0x80 | (cp & 0x3f));
	return 4;
}

static void diag_opt_append(char **buf, size_t *cap, size_t *len,
			    char *stack_buf, const char *src, size_t n)
{
	if (n >= SIZE_MAX - *len)
		die("out of memory");
	if (*len + n + 1 > *cap) {
		size_t need = *len + n + 1;
		size_t new_cap = *cap;
		char *nb;
		while (new_cap < need) {
			if (new_cap > SIZE_MAX / 2) {
				new_cap = need;
				break;
			}
			new_cap *= 2;
		}
		nb = (*buf == stack_buf) ? malloc(new_cap) : realloc(*buf, new_cap);
		if (!nb)
			die("out of memory");
		if (*buf == stack_buf)
			memcpy(nb, stack_buf, *len);
		*buf = nb;
		*cap = new_cap;
	}
	memcpy(*buf + *len, src, n);
	*len += n;
}

static bool diag_append_decoded_opt(char **buf, size_t *cap, size_t *len,
				    char *stack_buf, const char *raw, size_t slen)
{
	const char *p = raw;
	const char *end = raw + slen;

	while (p < end) {
		char decoded[4];
		size_t n = 1;
		unsigned char c;

		if (*p == '\0')
			return false;
		if (*p != '\\') {
			decoded[0] = *p++;
			diag_opt_append(buf, cap, len, stack_buf, decoded, 1);
			continue;
		}
		p++;
		if (p >= end)
			return false;
		c = (unsigned char)*p++;
		switch (c) {
		case 'a': decoded[0] = '\a'; break;
		case 'b': decoded[0] = '\b'; break;
		case 'f': decoded[0] = '\f'; break;
		case 'n': decoded[0] = '\n'; break;
		case 'r': decoded[0] = '\r'; break;
		case 't': decoded[0] = '\t'; break;
		case 'v': decoded[0] = '\v'; break;
		case '\\':
		case '\'':
		case '"':
		case '?':
			decoded[0] = (char)c;
			break;
		case '0': case '1': case '2': case '3':
		case '4': case '5': case '6': case '7': {
			unsigned int val = c - '0';
			int digits = 1;

			while (digits < 3 && p < end && *p >= '0' && *p <= '7') {
				val = (val << 3) | (unsigned int)(*p - '0');
				p++;
				digits++;
			}
			if (val == 0 || val > 0xff)
				return false;
			decoded[0] = (char)val;
			break;
		}
		case 'x': {
			unsigned int val = 0;
			unsigned int d;
			bool overflow = false;

			if (p >= end || (d = hexval((unsigned char)*p)) > 15)
				return false;
			do {
				if (val > 0x0f)
					overflow = true;
				else
					val = (val << 4) | d;
				p++;
			} while (p < end && (d = hexval((unsigned char)*p)) <= 15);
			if (overflow || val == 0)
				return false;
			decoded[0] = (char)val;
			break;
		}
		case 'u':
		case 'U': {
			int digits = (c == 'u') ? 4 : 8;
			unsigned int cp = 0;
			int i;

			if ((size_t)(end - p) < (size_t)digits)
				return false;
			for (i = 0; i < digits; i++) {
				unsigned int d = hexval((unsigned char)p[i]);
				if (d > 15)
					return false;
				cp = (cp << 4) | d;
			}
			p += digits;
			if ((cp < 0x00a0 && cp != 0x24 && cp != 0x40 && cp != 0x60) ||
			    (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff)
				return false;
			n = diag_encode_utf8(cp, decoded);
			break;
		}
		default:
			return false;
		}
		diag_opt_append(buf, cap, len, stack_buf, decoded, n);
	}
	return true;
}

bool diag_handle_pragma_tokens(struct token *token)
{
	const char *vendor, *kind, *verb;
	enum diag_action action;
	struct token *opt;

	if (token_type(token) != TOKEN_IDENT)
		return false;
	vendor = show_ident(token->ident);
	if (strcmp(vendor, "GCC") && strcmp(vendor, "clang"))
		return false;

	token = token->next;
	if (token_type(token) != TOKEN_IDENT)
		return false;
	kind = show_ident(token->ident);
	if (strcmp(kind, "diagnostic"))
		return false;

	token = token->next;
	if (token_type(token) != TOKEN_IDENT)
		return true;
	verb = show_ident(token->ident);
	if (!strcmp(verb, "push")) {
		if (eof_token(token->next))
			diag_pragma_push();
		return true;
	}
	if (!strcmp(verb, "pop")) {
		if (eof_token(token->next))
			diag_pragma_pop();
		return true;
	}
	if (!parse_diag_action(verb, strlen(verb), &action))
		return true;

	opt = token->next;
	if (token_type(opt) == TOKEN_STRING) {
		char opt_stack[256];
		char *buf = opt_stack;
		size_t cap = sizeof(opt_stack);
		size_t len = 0;
		bool ok = true;

		while (token_type(opt) == TOKEN_STRING) {
			if (opt->string && opt->string->length > 1) {
				size_t slen = opt->string->length - 1;
				if (!diag_append_decoded_opt(&buf, &cap, &len, opt_stack,
							     opt->string->data, slen)) {
					ok = false;
					break;
				}
			}
			opt = opt->next;
		}
		buf[len] = '\0';
		if (ok && eof_token(opt))
			diag_pragma_set(token->pos, action, buf);
		if (buf != opt_stack)
			free(buf);
	}
	return true;
}

static const char *skip_ws(const char *p, const char *end, bool *unterm_comment)
{
	while (p < end) {
		if (*p == ' ' || *p == '\t' || *p == '\v' || *p == '\f' || *p == '\r') {
			p++;
		} else if (p + 1 < end && p[0] == '/' && p[1] == '*') {
			const char *q = p + 2;
			while (q + 1 < end && !(q[0] == '*' && q[1] == '/'))
				q++;
			if (q + 1 >= end) {
				if (unterm_comment)
					*unterm_comment = true;
				break;
			}
			p = q + 2;
		} else if (p + 1 < end && p[0] == '/' && p[1] == '/') {
			p += 2;
			while (p < end && *p != '\n')
				p++;
		} else {
			break;
		}
	}
	return p;
}

static const char *read_word(const char *p, const char *end, const char **start_out,
			     size_t *len_out, bool *unterm_comment)
{
	p = skip_ws(p, end, unterm_comment);
	*start_out = p;
	while (p < end && (isalnum((unsigned char)*p) || *p == '_'))
		p++;
	*len_out = (size_t)(p - *start_out);
	return p;
}

bool diag_handle_pragma_string(struct stream *stream, struct position pos,
			       const char *raw, size_t len)
{
	char stack_buf[512];
	char *buf = stack_buf;
	size_t out_len = 0, i;
	const char *p, *end, *w;
	size_t wlen;
	enum diag_action action;
	bool unterm_comment = false;

	if (len + 1 > sizeof(stack_buf)) {
		buf = malloc(len + 1);
		if (!buf)
			die("out of memory");
	}

	/* C11 6.10.9p1 destringizing: replace \" with " and \\ with \ */
	for (i = 0; i < len; i++) {
		if (raw[i] == '\\' && i + 1 < len &&
		    (raw[i + 1] == '"' || raw[i + 1] == '\\')) {
			buf[out_len++] = raw[++i];
		} else {
			buf[out_len++] = raw[i];
		}
	}
	buf[out_len] = '\0';

	p = buf;
	end = buf + out_len;
	p = read_word(p, end, &w, &wlen, &unterm_comment);

	if (wlen == 4 && !memcmp(w, "once", 4)) {
		if (skip_ws(p, end, &unterm_comment) == end && stream)
			stream->once = 1;
		goto done_true;
	}

	if (!((wlen == 3 && !memcmp(w, "GCC", 3)) ||
	      (wlen == 5 && !memcmp(w, "clang", 5))))
		goto done_false;

	p = read_word(p, end, &w, &wlen, &unterm_comment);
	if (wlen != 10 || memcmp(w, "diagnostic", 10))
		goto done_false;

	p = read_word(p, end, &w, &wlen, &unterm_comment);
	if (wlen == 4 && !memcmp(w, "push", 4)) {
		if (skip_ws(p, end, &unterm_comment) == end)
			diag_pragma_push();
		goto done_true;
	}
	if (wlen == 3 && !memcmp(w, "pop", 3)) {
		if (skip_ws(p, end, &unterm_comment) == end)
			diag_pragma_pop();
		goto done_true;
	}
	if (!parse_diag_action(w, wlen, &action))
		goto done_true;

	p = skip_ws(p, end, &unterm_comment);
	if (p < end && *p == '"') {
		char opt_stack[256];
		char *opt = opt_stack;
		size_t opt_cap = sizeof(opt_stack);
		size_t opt_len = 0;
		bool ok = true;

		while (p < end && *p == '"') {
			const char *seg_start;
			bool unterm_str = false;

			p++;
			seg_start = p;
			while (p < end && *p != '"' && *p != '\n' && *p != '\r') {
				if (*p == '\0') {
					ok = false;
					break;
				}
				if (*p == '\\') {
					if (p + 1 >= end || p[1] == '\n' || p[1] == '\r') {
						unterm_str = true;
						ok = false;
						break;
					}
					if (p[1] == '\0') {
						ok = false;
						break;
					}
					p += 2;
					continue;
				}
				p++;
			}
			if (!ok || p >= end || *p != '"') {
				if (unterm_str || (ok && (p >= end || *p != '"')))
					sparse_error(pos, "unterminated string literal in _Pragma");
				ok = false;
				break;
			}
			if (!diag_append_decoded_opt(&opt, &opt_cap, &opt_len, opt_stack,
						     seg_start, (size_t)(p - seg_start))) {
				ok = false;
				break;
			}
			p++;
			p = skip_ws(p, end, &unterm_comment);
		}
		opt[opt_len] = '\0';
		if (ok && p == end)
			diag_pragma_set(pos, action, opt);
		if (opt != opt_stack)
			free(opt);
	}

done_true:
	if (unterm_comment)
		sparse_error(pos, "unterminated comment in _Pragma");
	if (buf != stack_buf)
		free(buf);
	return true;

done_false:
	if (unterm_comment)
		sparse_error(pos, "unterminated comment in _Pragma");
	if (buf != stack_buf)
		free(buf);
	return false;
}

enum diag_action diag_state_action(unsigned int state, enum diag_id id)
{
	if (state < diag_states_nr && id < DIAG_COUNT)
		return (enum diag_action)diag_states[state].act[id];
	return DIAG_DEFAULT;
}

enum diag_action diag_resolve(struct position pos, enum diag_id id, int cmdline_enabled)
{
	enum diag_action act = diag_state_action(pos.diag_state, id);

	if (act != DIAG_DEFAULT)
		return act;
	return cmdline_enabled ? DIAG_DEFAULT : DIAG_IGNORED;
}

bool diag_is_enabled(struct position pos, enum diag_id id, int cmdline_enabled)
{
	return diag_resolve(pos, id, cmdline_enabled) != DIAG_IGNORED;
}

bool diag_has_pragmas(void)
{
	return diag_tu_has_pragmas;
}

bool diag_ts_any_pragma_enabled(void)
{
	return diag_ts_pragma_enabled;
}
