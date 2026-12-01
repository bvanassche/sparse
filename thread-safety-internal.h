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

/* ========================================================================
 * AST-level Control Flow Graph & Parent Map (thread-safety-cfg.c)
 * ======================================================================== */

enum ts_elem_kind {
	TS_ELEM_EXPR,
	TS_ELEM_DECL,
	TS_ELEM_STMT,
	TS_ELEM_CLEANUP,
};

struct ts_cfg_elem {
	enum ts_elem_kind kind;
	struct expression *expr;
	struct symbol *decl;
	struct statement *stmt;
};

enum ts_term_kind {
	TS_TERM_NONE = 0,
	TS_TERM_BRANCH,
	TS_TERM_SWITCH,
	TS_TERM_LOGICAL_AND,
	TS_TERM_LOGICAL_OR,
	TS_TERM_COND,
	TS_TERM_GOTO,
	TS_TERM_CONTINUE,
	TS_TERM_INDIRECT_GOTO,
};

struct ts_cfg_block {
	unsigned int id;
	struct ts_cfg_elem *elems;
	unsigned int nr_elems;
	unsigned int cap_elems;

	enum ts_term_kind term_kind;
	struct expression *term_cond;
	struct expression *term_expr;   /* enclosing &&, ||, or ?: expr if any */
	struct expression *term_logical; /* enclosing &&/|| when this block is its RHS leaf */
	struct statement *term_stmt;
	bool never_returns;

	struct ts_cfg_block **succs;
	struct statement **switch_cases; /* parallel to succs for TS_TERM_SWITCH */
	unsigned int nr_succs;
	unsigned int cap_succs;

	struct ts_cfg_block **preds;
	unsigned int nr_preds;
	unsigned int cap_preds;

	struct position entry_pos;
	struct position exit_pos;
	/* Used as entry_pos if the block has no elements nor terminator. */
	struct position fallback_pos;
	/* Loop transition block: keep it if it joins multiple paths. */
	bool loop_latch;
};

struct ts_parent_slot {
	const void *key;
	void *parent;
	bool parent_is_stmt;
};

struct ts_scope_slot {
	struct symbol *var;
	void *scope_node;       /* STMT_COMPOUND, STMT_ITERATOR, or EXPR_STATEMENT */
	bool scope_is_expr;
};

struct ts_logical_term_slot {
	struct expression *term_expr;
	unsigned int block_id;  /* block id, or UINT_MAX - 1 if duplicate */
};

struct ts_cfg {
	struct symbol *fn_sym;
	struct ts_cfg_block **blocks;
	unsigned int nr_blocks;
	unsigned int cap_blocks;
	struct ts_cfg_block *entry;
	struct ts_cfg_block *exit;
	bool depth_exceeded;

	struct ts_cfg_block **rpo;
	unsigned int nr_rpo;
	unsigned int *rpo_idx;

	/* Parent map (open-addressing hash table) */
	struct ts_parent_slot *pmap;
	unsigned int pmap_cap;
	unsigned int pmap_nr;

	/* Local variable enclosing scope map */
	struct ts_scope_slot *vscopes;
	unsigned int vscopes_nr;
	unsigned int vscopes_cap;

	/* Bitset / marker for unevaluated expressions */
	const void **uneval;
	unsigned int uneval_cap;
	unsigned int uneval_nr;

	/* Lazy index of TS_TERM_LOGICAL_AND/OR term_expr -> unique block id */
	struct ts_logical_term_slot *logical_terms;
	unsigned int logical_terms_cap;
	bool logical_terms_built;

	bool has_trylock_call;
};

struct expression *ts_unwrap_callee_expr(struct expression *fn);
struct symbol *ts_get_call_decl(struct expression *call);
struct ts_cfg *ts_cfg_build(struct symbol *fn_sym, struct statement *body);
void ts_cfg_free(struct ts_cfg *cfg);
void *ts_cfg_get_parent(const struct ts_cfg *cfg, const void *node, bool *is_stmt_out);
void *ts_cfg_get_var_scope(const struct ts_cfg *cfg, struct symbol *var, bool *is_expr_out);
bool ts_cfg_is_unevaluated(const struct ts_cfg *cfg, const void *node);
bool ts_is_unevaluated_builtin_call(struct expression *expr);
bool ts_is_builtin_expect_call(struct expression *expr);
bool ts_is_overflow_p_builtin_call(struct expression *expr);
bool ts_static_bool_value(struct expression *expr, bool *val_out);
void ts_collect_type_vla_exprs(struct symbol *type, bool include_top_vla,
			       struct expression_list **out);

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
