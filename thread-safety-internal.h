#ifndef THREAD_SAFETY_INTERNAL_H
#define THREAD_SAFETY_INTERNAL_H

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>

#include "expression.h"
#include "parse.h"
#include "symbol.h"
#include "thread-safety.h"

static inline void *ts_xmalloc(size_t sz)
{
	void *p = malloc(sz);
	if (!p && sz)
		die("out of memory");
	return p;
}

static inline void *ts_xcalloc(size_t nmemb, size_t sz)
{
	void *p = calloc(nmemb, sz);
	if (!p && nmemb && sz)
		die("out of memory");
	return p;
}

static inline void *ts_xrealloc(void *ptr, size_t sz)
{
	void *p = realloc(ptr, sz);
	if (!p && sz)
		die("out of memory");
	return p;
}

static inline char *ts_xstrdup(const char *s)
{
	size_t len = strlen(s) + 1;
	char *p = ts_xmalloc(len);
	memcpy(p, s, len);
	return p;
}

extern struct symbol_list *ts_inline_fn_list;

struct symbol *ts_canonical_sym(struct symbol *sym);
bool ts_is_try_return_type(struct symbol *type);

/* Shared type & growth helpers */
static inline struct symbol *unwrap_node(struct symbol *t)
{
	while (t && t->type == SYM_NODE)
		t = t->ctype.base_type;
	return t;
}

static inline bool is_bool_sym(struct symbol *t)
{
	return ts_is_bool_type(t);
}

static inline bool is_ptr_sym(struct symbol *t)
{
	t = unwrap_node(t);
	return t && t->type == SYM_PTR;
}

static inline bool is_const_pointee_sym(struct symbol *t)
{
	t = unwrap_node(t);
	if (!t || t->type != SYM_PTR)
		return false;
	if (t->ctype.modifiers & MOD_CONST)
		return true;
	for (struct symbol *b = t->ctype.base_type; b; b = b->ctype.base_type) {
		if (b->type != SYM_NODE && b->type != SYM_ARRAY)
			break;
		if (b->ctype.modifiers & MOD_CONST)
			return true;
	}
	return false;
}

static inline bool is_int_or_enum_sym(struct symbol *t)
{
	t = unwrap_node(t);
	if (!t)
		return false;
	return t->type == SYM_ENUM || t->type == SYM_BITFIELD ||
	       t->type == SYM_RESTRICT || t->type == SYM_FOULED ||
	       is_int_type(t);
}

static inline unsigned int ts_pow2_cap(unsigned int n)
{
	unsigned int cap = 4;
	if (n == 0)
		return 0;
	while (cap < n)
		cap *= 2;
	return cap;
}

/*
 * Grow a power-of-two capacity buffer in place without storing an explicit cap.
 * INVARIANT: every buffer managed by ts_pow2_grow_buf() MUST be allocated with
 * ts_pow2_cap(nr) elements (or NULL when nr == 0) and must never shrink below
 * its allocated power-of-two capacity without reallocating to ts_pow2_cap(nr).
 */
static inline void *ts_pow2_grow_buf(void *ptr, unsigned int nr, size_t elem_size)
{
	if (nr == 0)
		return ptr ? ptr : ts_xmalloc(4 * elem_size);
	if (nr >= 4 && (nr & (nr - 1)) == 0)
		return ts_xrealloc(ptr, (size_t)nr * 2 * elem_size);
	return ptr;
}

void ts_switch_promoted_domain(struct symbol *sw_type, const struct ts_domain *sw_dom,
			       unsigned int *promo_bits, bool *promo_unsigned);

#endif /* THREAD_SAFETY_INTERNAL_H */
