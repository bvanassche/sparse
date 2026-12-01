// SPDX-License-Identifier: MIT
/*
 * AST-level Control Flow Graph builder, parent map, and unevaluated/VLA
 * expression utilities for C thread-safety analysis.
 */

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "evaluate.h"
#include "expression.h"
#include "lib.h"
#include "parse.h"
#include "symbol.h"
#include "thread-safety-internal.h"

/* ========================================================================
 * Callee expression unwrapping & built-in / constant-boolean helpers
 * ======================================================================== */

struct expression *ts_unwrap_callee_expr(struct expression *fn)
{
	while (fn) {
		if (fn->type == EXPR_PREOP && fn->op == '(') {
			fn = fn->unop;
			continue;
		}
		if ((fn->ts_is_fn_decay || fn->ts_is_addrof) && expr_ts_orig_base(fn)) {
			fn = expr_ts_orig_base(fn);
			continue;
		}
		if (fn->type == EXPR_CAST || fn->type == EXPR_FORCE_CAST ||
		    fn->type == EXPR_IMPLIED_CAST) {
			fn = fn->cast_expression;
			continue;
		}
		if (fn->type == EXPR_PREOP && !fn->ts_is_lval_deref &&
		    !fn->ts_is_member_deref && !fn->ts_is_subscript &&
		    (fn->op == '*' || fn->op == '&' || fn->op == '+')) {
			fn = fn->unop;
			continue;
		}
		break;
	}
	return fn;
}

struct symbol *ts_get_call_decl(struct expression *call)
{
	struct expression *fn;
	struct symbol *sym = NULL;

	if (!call || call->type != EXPR_CALL || !call->fn)
		return NULL;
	fn = ts_unwrap_callee_expr(call->fn);
	if (!fn)
		return NULL;
	if (fn->ts_is_member_deref && expr_ts_member_sym(fn))
		return expr_ts_member_sym(fn);
	if (fn->type == EXPR_SYMBOL && fn->symbol)
		sym = fn->symbol;
	else if (fn->type == EXPR_PREOP && fn->op == '*' && fn->ts_is_lval_deref &&
		 fn->unop && fn->unop->type == EXPR_SYMBOL)
		sym = fn->unop->symbol;
	return sym;
}

bool ts_is_unevaluated_builtin_call(struct expression *expr)
{
	struct symbol *fn;
	const char *name;

	if (!expr || expr->type != EXPR_CALL || !expr->fn)
		return false;
	fn = expr->fn->ctype;
	if (!fn || fn->type != SYM_NODE || !fn->builtin || !fn->ident)
		return false;
	name = fn->ident->name;
	if (!name)
		return false;
	return !strcmp(name, "__builtin_constant_p") ||
	       !strcmp(name, "__builtin_safe_p") ||
	       !strcmp(name, "__builtin_classify_type") ||
	       !strcmp(name, "__builtin_object_size") ||
	       !strcmp(name, "__builtin_dynamic_object_size") ||
	       !strcmp(name, "__builtin_infer_alloc_token");
}

bool ts_is_builtin_expect_call(struct expression *expr)
{
	struct symbol *fn;
	const char *name;

	if (!expr || expr->type != EXPR_CALL || !expr->fn)
		return false;
	fn = expr->fn->ctype;
	if (!fn || fn->type != SYM_NODE || !fn->builtin || !fn->ident)
		return false;
	name = fn->ident->name;
	if (!name)
		return false;
	return !strcmp(name, "__builtin_expect") ||
	       !strcmp(name, "__builtin_expect_with_probability");
}

bool ts_is_overflow_p_builtin_call(struct expression *expr)
{
	struct symbol *fn;
	const char *name;

	if (!expr || expr->type != EXPR_CALL || !expr->fn)
		return false;
	fn = expr->fn->ctype;
	if (!fn || fn->type != SYM_NODE || !fn->builtin || !fn->ident)
		return false;
	name = fn->ident->name;
	if (!name)
		return false;
	return !strcmp(name, "__builtin_add_overflow_p") ||
	       !strcmp(name, "__builtin_sub_overflow_p") ||
	       !strcmp(name, "__builtin_mul_overflow_p");
}

#define TS_MAX_SE_STEPS 4096U

static inline struct symbol *anon_compound_literal_sym(const struct expression *e)
{
	if (e && e->type == EXPR_PREOP && e->op == '*' && e->ts_is_lval_deref &&
	    e->unop && e->unop->type == EXPR_SYMBOL && e->unop->symbol &&
	    !e->unop->symbol->ident && !e->unop->symbol->string)
		return e->unop->symbol;
	return NULL;
}

static bool expr_has_side_effects_rec(struct expression *e, int depth, unsigned int *steps);
static bool ts_static_bool_value_rec(struct expression *expr, bool *val_out,
				     int depth, bool known_pure, unsigned int *steps);

static bool type_vlas_have_side_effects(struct symbol *type, int depth, unsigned int *steps)
{
	struct expression_list *vlas = NULL;
	struct expression *sz;
	bool se = false;

	if (!type)
		return false;
	ts_collect_type_vla_exprs(type, true, &vlas);
	FOR_EACH_PTR(vlas, sz) {
		if (expr_has_side_effects_rec(sz, depth + 1, steps)) {
			se = true;
			break;
		}
	} END_FOR_EACH_PTR(sz);
	free_ptr_list(&vlas);
	return se;
}

static bool expr_has_side_effects_rec(struct expression *e, int depth, unsigned int *steps)
{
	if (!e || depth > 64)
		return true;
	if (steps && ++(*steps) > TS_MAX_SE_STEPS)
		return true;
	if ((e->ts_is_addrof || e->ts_is_array_decay || e->ts_is_fn_decay) &&
	    expr_ts_orig_base(e))
		return expr_has_side_effects_rec(expr_ts_orig_base(e), depth + 1, steps);
	switch (e->type) {
	case EXPR_VALUE:
		if (e->ts_has_prov) {
			const struct ts_expr_prov *p = expr_ts_prov_lookup(e);
			if (p && ((p->orig_base &&
				   expr_has_side_effects_rec(p->orig_base, depth + 1, steps)) ||
				  (p->orig_index &&
				   expr_has_side_effects_rec(p->orig_index, depth + 1, steps))))
				return true;
		}
		return false;
	case EXPR_FVALUE:
	case EXPR_STRING:
	case EXPR_SYMBOL:
	case EXPR_LABEL:
	case EXPR_TYPE:
		return false;
	case EXPR_PREOP: {
		struct symbol *cl_sym;
		if (e->op == SPECIAL_INCREMENT || e->op == SPECIAL_DECREMENT)
			return true;
		if (e->op == '*' && e->ctype && (e->ctype->ctype.modifiers & MOD_VOLATILE))
			return true;
		cl_sym = anon_compound_literal_sym(e);
		if (cl_sym) {
			if (type_vlas_have_side_effects(cl_sym, depth, steps))
				return true;
			if (cl_sym->initializer &&
			    expr_has_side_effects_rec(cl_sym->initializer, depth + 1, steps))
				return true;
			return false;
		}
		if (e->ts_is_member_deref && expr_ts_orig_base(e))
			return expr_has_side_effects_rec(expr_ts_orig_base(e), depth + 1, steps);
		return expr_has_side_effects_rec(e->unop, depth + 1, steps);
	}
	case EXPR_POSTOP:
		return true;
	case EXPR_CALL:
		if (ts_is_unevaluated_builtin_call(e))
			return false;
		if (ts_is_builtin_expect_call(e) && e->args) {
			struct expression *arg;
			FOR_EACH_PTR(e->args, arg) {
				if (expr_has_side_effects_rec(arg, depth + 1, steps))
					return true;
			} END_FOR_EACH_PTR(arg);
			return false;
		}
		return true;
	case EXPR_ASSIGNMENT:
	case EXPR_STATEMENT:
		return true;
	case EXPR_LOGICAL: {
		bool lv = false;
		if (expr_has_side_effects_rec(e->left, depth + 1, steps))
			return true;
		if (ts_static_bool_value_rec(e->left, &lv, depth + 1, true, steps)) {
			if ((e->op == SPECIAL_LOGICAL_AND && !lv) ||
			    (e->op == SPECIAL_LOGICAL_OR && lv))
				return false;
		}
		return expr_has_side_effects_rec(e->right, depth + 1, steps);
	}
	case EXPR_BINOP:
	case EXPR_COMPARE:
	case EXPR_COMMA:
		return expr_has_side_effects_rec(e->left, depth + 1, steps) ||
		       expr_has_side_effects_rec(e->right, depth + 1, steps);
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		if (e->type != EXPR_IMPLIED_CAST && e->cast_type &&
		    type_vlas_have_side_effects(e->cast_type, depth, steps))
			return true;
		return expr_has_side_effects_rec(e->cast_expression, depth + 1, steps);
	case EXPR_CONDITIONAL:
	case EXPR_SELECT: {
		bool cv = false;
		if (expr_has_side_effects_rec(e->conditional, depth + 1, steps))
			return true;
		if (ts_static_bool_value_rec(e->conditional, &cv, depth + 1, true, steps)) {
			if (cv)
				return e->cond_true
					? expr_has_side_effects_rec(e->cond_true, depth + 1, steps)
					: false;
			return expr_has_side_effects_rec(e->cond_false, depth + 1, steps);
		}
		return (e->cond_true && expr_has_side_effects_rec(e->cond_true, depth + 1, steps)) ||
		       expr_has_side_effects_rec(e->cond_false, depth + 1, steps);
	}
	case EXPR_SLICE:
		return expr_has_side_effects_rec(e->base, depth + 1, steps);
	case EXPR_INITIALIZER: {
		struct expression *entry;
		FOR_EACH_PTR(e->expr_list, entry) {
			if (expr_has_side_effects_rec(entry, depth + 1, steps))
				return true;
		} END_FOR_EACH_PTR(entry);
		return false;
	}
	case EXPR_POS:
		return expr_has_side_effects_rec(e->init_expr, depth + 1, steps);
	case EXPR_IDENTIFIER:
		return expr_has_side_effects_rec(e->ident_expression, depth + 1, steps);
	case EXPR_INDEX:
		return expr_has_side_effects_rec(e->idx_expression, depth + 1, steps);
	default:
		return true;
	}
}

static bool expr_has_side_effects(struct expression *e)
{
	unsigned int steps = 0;
	return expr_has_side_effects_rec(e, 0, &steps);
}

static bool is_known_nonnull_addr(struct expression *e)
{
	while (e && e->type == EXPR_PREOP && e->op == '(')
		e = e->unop;
	if (!e)
		return false;
	if (e->type == EXPR_STRING)
		return true;
	if (e->type == EXPR_SYMBOL && e->symbol &&
	    !(e->symbol->ctype.modifiers & MOD_WEAK))
		return true;
	if ((e->type == EXPR_PREOP && e->op == '&' && e->unop &&
	     e->unop->type == EXPR_SYMBOL && e->unop->symbol &&
	     !(e->unop->symbol->ctype.modifiers & MOD_WEAK)))
		return true;
	return false;
}

static bool ts_static_bool_value_rec(struct expression *expr, bool *val_out,
				     int depth, bool known_pure, unsigned int *steps)
{
	struct ts_int v;
	if (!expr || depth > 64)
		return false;
	if (steps && ++(*steps) > TS_MAX_SE_STEPS)
		return false;
	while (expr) {
		if (expr->type == EXPR_PREOP && expr->op == '(') {
			expr = expr->unop;
			continue;
		}
		if (expr->type == EXPR_COMPARE && expr->ts_is_bool_cast && expr->left) {
			expr = expr->left;
			continue;
		}
		if ((expr->type == EXPR_CAST || expr->type == EXPR_FORCE_CAST ||
		     expr->type == EXPR_IMPLIED_CAST) &&
		    expr->cast_expression && expr->ctype &&
		    !(expr->type != EXPR_IMPLIED_CAST && expr->cast_type &&
		      !known_pure &&
		      type_vlas_have_side_effects(expr->cast_type, depth, steps)) &&
		    (ts_is_bool_type(expr->ctype) ||
		     (expr->cast_expression->ctype &&
		      is_float_type(expr->cast_expression->ctype) &&
		      is_float_type(expr->ctype) &&
		      expr->ctype->bit_size >= expr->cast_expression->ctype->bit_size))) {
			expr = expr->cast_expression;
			continue;
		}
		if (ts_is_builtin_expect_call(expr) && expr->args) {
			struct expression *arg0 = first_expression(expr->args);
			if (!known_pure) {
				struct expression *a;
				bool sib_se = false;
				FOR_EACH_PTR(expr->args, a) {
					if (a != arg0 && expr_has_side_effects_rec(a, depth + 1, steps)) {
						sib_se = true;
						break;
					}
				} END_FOR_EACH_PTR(a);
				if (sib_se)
					return false;
			}
			expr = arg0;
			continue;
		}
		break;
	}
	if (!expr)
		return false;
	if (expr->type == EXPR_LOGICAL) {
		bool lv = false, rv = false;
		if (!ts_static_bool_value_rec(expr->left, &lv, depth + 1, known_pure, steps))
			return false;
		if (expr->op == SPECIAL_LOGICAL_AND) {
			if (!lv) {
				if (val_out)
					*val_out = false;
				return true;
			}
			if (!ts_static_bool_value_rec(expr->right, &rv, depth + 1, known_pure, steps))
				return false;
			if (val_out)
				*val_out = rv;
			return true;
		}
		if (expr->op == SPECIAL_LOGICAL_OR) {
			if (lv) {
				if (val_out)
					*val_out = true;
				return true;
			}
			if (!ts_static_bool_value_rec(expr->right, &rv, depth + 1, known_pure, steps))
				return false;
			if (val_out)
				*val_out = rv;
			return true;
		}
		return false;
	}
	if (expr->type == EXPR_CONDITIONAL || expr->type == EXPR_SELECT) {
		bool cv = false;
		if (!ts_static_bool_value_rec(expr->conditional, &cv, depth + 1, known_pure, steps))
			return false;
		if (cv) {
			if (!expr->cond_true) {
				if (val_out)
					*val_out = true;
				return true;
			}
			return ts_static_bool_value_rec(expr->cond_true, val_out, depth + 1, known_pure, steps);
		}
		return ts_static_bool_value_rec(expr->cond_false, val_out, depth + 1, known_pure, steps);
	}
	if (expr->type == EXPR_PREOP && expr->op == '!') {
		bool sub = false;
		if (ts_static_bool_value_rec(expr->unop, &sub, depth + 1, known_pure, steps)) {
			if (val_out)
				*val_out = !sub;
			return true;
		}
		return false;
	}
	if (!known_pure && expr_has_side_effects_rec(expr, depth + 1, steps))
		return false;
	{
		struct expression *fe = expr;
		while (fe && fe->type == EXPR_PREOP &&
		       (fe->op == '(' || fe->op == '+' || fe->op == '-'))
			fe = fe->unop;
		if (fe && fe->type == EXPR_FVALUE) {
			if (val_out)
				*val_out = (fe->fvalue != 0.0L);
			return true;
		}
	}
	if (is_known_nonnull_addr(expr)) {
		if (val_out)
			*val_out = true;
		return true;
	}
	if (expr->type == EXPR_COMPARE &&
	    (expr->op == SPECIAL_EQUAL || expr->op == SPECIAL_NOTEQUAL)) {
		bool l_nn = is_known_nonnull_addr(expr->left);
		bool r_nn = is_known_nonnull_addr(expr->right);
		struct ts_int z;
		if (l_nn && ts_eval_runtime_const(expr->right, &z) && ts_int_is_zero(z)) {
			if (val_out)
				*val_out = (expr->op == SPECIAL_NOTEQUAL);
			return true;
		}
		if (r_nn && ts_eval_runtime_const(expr->left, &z) && ts_int_is_zero(z)) {
			if (val_out)
				*val_out = (expr->op == SPECIAL_NOTEQUAL);
			return true;
		}
	}
	if (expr->type == EXPR_BINOP && (expr->op == '&' || expr->op == '*')) {
		struct ts_int z;
		if ((ts_eval_runtime_const(expr->left, &z) && ts_int_is_zero(z)) ||
		    (ts_eval_runtime_const(expr->right, &z) && ts_int_is_zero(z))) {
			if (val_out)
				*val_out = false;
			return true;
		}
	}
	if (!ts_eval_runtime_const(expr, &v))
		return false;
	if (val_out)
		*val_out = !ts_int_is_zero(v);
	return true;
}

bool ts_static_bool_value(struct expression *expr, bool *val_out)
{
	unsigned int steps = 0;
	return ts_static_bool_value_rec(expr, val_out, 0, false, &steps);
}

void ts_collect_type_vla_exprs(struct symbol *type, bool include_top_vla,
			       struct expression_list **out)
{
	int depth = 0;
	while (type && depth++ < 32) {
		if (type->type == SYM_NODE) {
			type = type->ctype.base_type;
			continue;
		}
		if (type->type == SYM_ARRAY) {
			if (include_top_vla && type->array_size) {
				if (!type->array_size->ctype) {
					int saved = has_error;
					evaluate_expression(type->array_size);
					has_error = saved;
				}
				if (type->array_size->type != EXPR_VALUE) {
					add_expression(out, type->array_size);
				} else if (type->array_size->ts_has_prov) {
					struct expression *orig_base = expr_ts_orig_base(type->array_size);
					struct expression *orig_idx = expr_ts_orig_index(type->array_size);
					if (orig_base)
						add_expression(out, orig_base);
					if (orig_idx)
						add_expression(out, orig_idx);
				}
			}
			type = type->ctype.base_type;
			continue;
		}
		include_top_vla = true;
		if (type->type == SYM_PTR) {
			type = type->ctype.base_type;
			continue;
		}
		break;
	}
}

/* ========================================================================
 * Hash table helpers for ParentMap & Unevaluated set
 * ======================================================================== */

static size_t ptr_hash(const void *p)
{
	uint64_t x = (uintptr_t)p;
	x ^= x >> 17;
	x *= 0xbf58476d1ce4e5b9ULL;
	x ^= x >> 31;
	return (size_t)x;
}

static void pmap_grow(struct ts_cfg *cfg)
{
	unsigned int new_cap = cfg->pmap_cap ? cfg->pmap_cap * 2 : 128;
	struct ts_parent_slot *nt = ts_xcalloc(new_cap, sizeof(*nt));

	for (unsigned int i = 0; i < cfg->pmap_cap; i++) {
		if (!cfg->pmap[i].key)
			continue;
		size_t h = ptr_hash(cfg->pmap[i].key) & (new_cap - 1);
		while (nt[h].key)
			h = (h + 1) & (new_cap - 1);
		nt[h] = cfg->pmap[i];
	}
	free(cfg->pmap);
	cfg->pmap = nt;
	cfg->pmap_cap = new_cap;
}

static void pmap_set(struct ts_cfg *cfg, const void *child, void *parent, bool parent_is_stmt)
{
	if (!child)
		return;
	if (cfg->pmap_nr * 2 >= cfg->pmap_cap)
		pmap_grow(cfg);
	size_t mask = cfg->pmap_cap - 1;
	size_t h = ptr_hash(child) & mask;
	while (cfg->pmap[h].key) {
		if (cfg->pmap[h].key == child) {
			cfg->pmap[h].parent = parent;
			cfg->pmap[h].parent_is_stmt = parent_is_stmt;
			return;
		}
		h = (h + 1) & mask;
	}
	cfg->pmap[h].key = child;
	cfg->pmap[h].parent = parent;
	cfg->pmap[h].parent_is_stmt = parent_is_stmt;
	cfg->pmap_nr++;
}

void *ts_cfg_get_parent(const struct ts_cfg *cfg, const void *node, bool *is_stmt_out)
{
	if (!cfg || !node || !cfg->pmap_cap)
		return NULL;
	size_t mask = cfg->pmap_cap - 1;
	size_t h = ptr_hash(node) & mask;
	while (cfg->pmap[h].key) {
		if (cfg->pmap[h].key == node) {
			if (is_stmt_out)
				*is_stmt_out = cfg->pmap[h].parent_is_stmt;
			return cfg->pmap[h].parent;
		}
		h = (h + 1) & mask;
	}
	return NULL;
}

static void vscope_grow(struct ts_cfg *cfg)
{
	unsigned int new_cap = cfg->vscopes_cap ? cfg->vscopes_cap * 2 : 32;
	struct ts_scope_slot *nt = ts_xcalloc(new_cap, sizeof(*nt));

	for (unsigned int i = 0; i < cfg->vscopes_cap; i++) {
		if (!cfg->vscopes[i].var)
			continue;
		size_t h = ptr_hash(cfg->vscopes[i].var) & (new_cap - 1);
		while (nt[h].var)
			h = (h + 1) & (new_cap - 1);
		nt[h] = cfg->vscopes[i];
	}
	free(cfg->vscopes);
	cfg->vscopes = nt;
	cfg->vscopes_cap = new_cap;
}

static void vscope_set(struct ts_cfg *cfg, struct symbol *var, void *scope_node, bool is_expr)
{
	if (!var)
		return;
	if (cfg->vscopes_nr * 2 >= cfg->vscopes_cap)
		vscope_grow(cfg);
	size_t mask = cfg->vscopes_cap - 1;
	size_t h = ptr_hash(var) & mask;
	while (cfg->vscopes[h].var) {
		if (cfg->vscopes[h].var == var) {
			cfg->vscopes[h].scope_node = scope_node;
			cfg->vscopes[h].scope_is_expr = is_expr;
			return;
		}
		h = (h + 1) & mask;
	}
	cfg->vscopes[h].var = var;
	cfg->vscopes[h].scope_node = scope_node;
	cfg->vscopes[h].scope_is_expr = is_expr;
	cfg->vscopes_nr++;
}

void *ts_cfg_get_var_scope(const struct ts_cfg *cfg, struct symbol *var, bool *is_expr_out)
{
	if (!cfg || !var || !cfg->vscopes_cap)
		return NULL;
	size_t mask = cfg->vscopes_cap - 1;
	size_t h = ptr_hash(var) & mask;
	while (cfg->vscopes[h].var) {
		if (cfg->vscopes[h].var == var) {
			if (is_expr_out)
				*is_expr_out = cfg->vscopes[h].scope_is_expr;
			return cfg->vscopes[h].scope_node;
		}
		h = (h + 1) & mask;
	}
	return NULL;
}

static void uneval_add(struct ts_cfg *cfg, const void *node)
{
	if (!node)
		return;
	if (cfg->uneval_nr * 2 >= cfg->uneval_cap) {
		unsigned int ncap = cfg->uneval_cap ? cfg->uneval_cap * 2 : 32;
		const void **nt = ts_xcalloc(ncap, sizeof(*nt));
		for (unsigned int i = 0; i < cfg->uneval_cap; i++) {
			if (!cfg->uneval[i])
				continue;
			size_t h = ptr_hash(cfg->uneval[i]) & (ncap - 1);
			while (nt[h])
				h = (h + 1) & (ncap - 1);
			nt[h] = cfg->uneval[i];
		}
		free(cfg->uneval);
		cfg->uneval = nt;
		cfg->uneval_cap = ncap;
	}
	size_t mask = cfg->uneval_cap - 1;
	size_t h = ptr_hash(node) & mask;
	while (cfg->uneval[h]) {
		if (cfg->uneval[h] == node)
			return;
		h = (h + 1) & mask;
	}
	cfg->uneval[h] = node;
	cfg->uneval_nr++;
}

bool ts_cfg_is_unevaluated(const struct ts_cfg *cfg, const void *node)
{
	if (!cfg || !node || !cfg->uneval_cap)
		return false;
	size_t mask = cfg->uneval_cap - 1;
	size_t h = ptr_hash(node) & mask;
	while (cfg->uneval[h]) {
		if (cfg->uneval[h] == node)
			return true;
		h = (h + 1) & mask;
	}
	return false;
}

/* ========================================================================
 * ParentMap population pass
 * ======================================================================== */

static void build_pmap_stmt(struct ts_cfg *cfg, struct statement *stmt,
			    void *parent, bool parent_is_stmt, bool mark_uneval,
			    unsigned int depth);
static void build_pmap_expr(struct ts_cfg *cfg, struct expression *e,
			    void *parent, bool parent_is_stmt, bool mark_uneval,
			    unsigned int depth);

static void build_pmap_vla_exprs(struct ts_cfg *cfg, struct symbol *type,
				 void *parent, bool parent_is_stmt,
				 bool mark_uneval, unsigned int depth)
{
	struct expression_list *vlas = NULL;
	struct expression *sz;

	ts_collect_type_vla_exprs(type, true, &vlas);
	FOR_EACH_PTR(vlas, sz) {
		if (!ts_cfg_get_parent(cfg, sz, NULL))
			build_pmap_expr(cfg, sz, parent, parent_is_stmt,
					mark_uneval, depth);
	} END_FOR_EACH_PTR(sz);
	free_ptr_list(&vlas);
}

static void build_pmap_expr(struct ts_cfg *cfg, struct expression *e,
			    void *parent, bool parent_is_stmt, bool mark_uneval,
			    unsigned int depth)
{
	if (!e)
		return;
	if (depth >= 1024) {
		cfg->depth_exceeded = true;
		return;
	}
	pmap_set(cfg, e, parent, parent_is_stmt);
	if (mark_uneval)
		uneval_add(cfg, e);

	if ((e->ts_is_addrof || e->ts_is_array_decay || e->ts_is_fn_decay) &&
	    expr_ts_orig_base(e)) {
		build_pmap_expr(cfg, expr_ts_orig_base(e), e, false, mark_uneval, depth + 1);
		return;
	}
	if (e->ts_sizeof_vla) {
		if (e->type == EXPR_BINOP) {
			if (e->left && e->left->type == EXPR_CAST && e->left->cast_expression) {
				if (!ts_cfg_get_parent(cfg, e->left->cast_expression, NULL)) {
					build_pmap_expr(cfg, e->left, e, false, mark_uneval, depth + 1);
				} else {
					pmap_set(cfg, e->left, e, false);
					if (mark_uneval)
						uneval_add(cfg, e->left);
				}
			} else {
				build_pmap_expr(cfg, e->left, e, false, mark_uneval, depth + 1);
			}
			build_pmap_expr(cfg, e->right, e, false, mark_uneval, depth + 1);
			return;
		}
		if (e->type == EXPR_CAST && e->cast_expression) {
			if (!ts_cfg_get_parent(cfg, e->cast_expression, NULL))
				build_pmap_expr(cfg, e->cast_expression, e, false, mark_uneval, depth + 1);
			return;
		}
	}

	switch (e->type) {
	case EXPR_VALUE:
		if (e->ts_has_prov) {
			if (expr_ts_orig_base(e))
				build_pmap_expr(cfg, expr_ts_orig_base(e), e, false,
						mark_uneval, depth + 1);
			if (expr_ts_orig_index(e))
				build_pmap_expr(cfg, expr_ts_orig_index(e), e, false,
						mark_uneval, depth + 1);
		}
		break;

	case EXPR_PREOP:
	case EXPR_POSTOP: {
		struct symbol *cl_sym = anon_compound_literal_sym(e);
		if (cl_sym) {
			build_pmap_vla_exprs(cfg, cl_sym, e, false, mark_uneval, depth + 1);
			if (cl_sym->initializer)
				build_pmap_expr(cfg, cl_sym->initializer, e, false,
						mark_uneval, depth + 1);
		}
		if (e->ts_is_member_deref && expr_ts_orig_base(e))
			build_pmap_expr(cfg, expr_ts_orig_base(e), e, false, mark_uneval, depth + 1);
		else
			build_pmap_expr(cfg, e->unop, e, false, mark_uneval, depth + 1);
		break;
	}

	case EXPR_BINOP:
	case EXPR_ASSIGNMENT:
	case EXPR_LOGICAL:
	case EXPR_COMMA:
	case EXPR_COMPARE: {
		struct expression *cur = e;
		while (cur && cur->left &&
		       (cur->left->type == EXPR_BINOP || cur->left->type == EXPR_COMPARE ||
			cur->left->type == EXPR_COMMA) &&
		       !(cur->left->ts_is_addrof || cur->left->ts_is_array_decay ||
			 cur->left->ts_is_fn_decay || cur->left->ts_sizeof_vla)) {
			build_pmap_expr(cfg, cur->right, cur, false, mark_uneval, depth + 1);
			pmap_set(cfg, cur->left, cur, false);
			if (mark_uneval)
				uneval_add(cfg, cur->left);
			cur = cur->left;
		}
		build_pmap_expr(cfg, cur->left, cur, false, mark_uneval, depth + 1);
		build_pmap_expr(cfg, cur->right, cur, false, mark_uneval, depth + 1);
		break;
	}

	case EXPR_SYMBOL:
		break;

	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		if (e->type != EXPR_IMPLIED_CAST && e->cast_type) {
			struct expression_list *vlas = NULL;
			struct expression *sz;
			ts_collect_type_vla_exprs(e->cast_type, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (!ts_cfg_get_parent(cfg, sz, NULL))
					build_pmap_expr(cfg, sz, e, false, mark_uneval, depth + 1);
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
		}
		build_pmap_expr(cfg, e->cast_expression, e, false, mark_uneval, depth + 1);
		break;

	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		build_pmap_expr(cfg, e->conditional, e, false, mark_uneval, depth + 1);
		if (e->cond_true)
			build_pmap_expr(cfg, e->cond_true, e, false, mark_uneval, depth + 1);
		build_pmap_expr(cfg, e->cond_false, e, false, mark_uneval, depth + 1);
		break;

	case EXPR_CALL: {
		bool child_uneval = mark_uneval || ts_is_unevaluated_builtin_call(e);
		bool is_ovf_p = ts_is_overflow_p_builtin_call(e);
		unsigned int arg_idx = 0;
		struct expression *arg;
		if (!mark_uneval && !child_uneval) {
			struct symbol *callee = ts_get_call_decl(e);
			if (callee && ts_has_trylock_attr(callee))
				cfg->has_trylock_call = true;
		}
		build_pmap_expr(cfg, e->fn, e, false, mark_uneval, depth + 1);
		FOR_EACH_PTR(e->args, arg) {
			bool arg_uneval = child_uneval || (is_ovf_p && arg_idx >= 2);
			build_pmap_expr(cfg, arg, e, false, arg_uneval, depth + 1);
			arg_idx++;
		} END_FOR_EACH_PTR(arg);
		break;
	}

	case EXPR_STATEMENT:
		build_pmap_stmt(cfg, e->statement, e, false, mark_uneval, depth + 1);
		break;

	case EXPR_SLICE:
		if (e->ts_is_member_deref && expr_ts_orig_base(e))
			build_pmap_expr(cfg, expr_ts_orig_base(e), e, false, mark_uneval, depth + 1);
		else
			build_pmap_expr(cfg, e->base, e, false, mark_uneval, depth + 1);
		break;

	case EXPR_INITIALIZER: {
		struct expression *sub;
		FOR_EACH_PTR(e->expr_list, sub) {
			build_pmap_expr(cfg, sub, e, false, mark_uneval, depth + 1);
		} END_FOR_EACH_PTR(sub);
		break;
	}

	case EXPR_POS:
		build_pmap_expr(cfg, e->init_expr, e, false, mark_uneval, depth + 1);
		break;

	case EXPR_IDENTIFIER:
		build_pmap_expr(cfg, e->ident_expression, e, false, mark_uneval, depth + 1);
		break;

	case EXPR_INDEX:
		build_pmap_expr(cfg, e->idx_expression, e, false, mark_uneval, depth + 1);
		break;

	default:
		break;
	}
}

static void build_pmap_stmt(struct ts_cfg *cfg, struct statement *stmt,
			    void *parent, bool parent_is_stmt, bool mark_uneval,
			    unsigned int depth)
{
	while (stmt && (stmt->type == STMT_CASE || stmt->type == STMT_LABEL)) {
		pmap_set(cfg, stmt, parent, parent_is_stmt);
		if (mark_uneval)
			uneval_add(cfg, stmt);
		parent = stmt;
		parent_is_stmt = true;
		stmt = (stmt->type == STMT_CASE) ? stmt->case_statement : stmt->label_statement;
	}
	if (!stmt)
		return;
	if (depth >= 1024) {
		cfg->depth_exceeded = true;
		return;
	}
	pmap_set(cfg, stmt, parent, parent_is_stmt);
	if (mark_uneval)
		uneval_add(cfg, stmt);

	switch (stmt->type) {
	case STMT_COMPOUND: {
		struct statement *s;
		if (stmt->args)
			build_pmap_stmt(cfg, stmt->args, stmt, true, mark_uneval, depth + 1);
		FOR_EACH_PTR(stmt->stmts, s) {
			build_pmap_stmt(cfg, s, stmt, true, mark_uneval, depth + 1);
		} END_FOR_EACH_PTR(s);
		break;
	}
	case STMT_DECLARATION: {
		struct symbol *d;
		void *scope_node = parent;
		bool scope_is_expr = !parent_is_stmt;
		if (parent_is_stmt && parent && ((struct statement *)parent)->type == STMT_COMPOUND) {
			bool gp_is_stmt = false;
			void *gp = ts_cfg_get_parent(cfg, parent, &gp_is_stmt);
			if (!gp_is_stmt && gp && ((struct expression *)gp)->type == EXPR_STATEMENT) {
				scope_node = gp;
				scope_is_expr = true;
			}
		}
		FOR_EACH_PTR(stmt->typedefs, d) {
			struct expression_list *vlas = NULL;
			struct expression *sz;
			if (!d)
				continue;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (!ts_cfg_get_parent(cfg, sz, NULL))
					build_pmap_expr(cfg, sz, stmt, true, mark_uneval, depth + 1);
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
		} END_FOR_EACH_PTR(d);
		FOR_EACH_PTR(stmt->declaration, d) {
			if (!d)
				continue;
			vscope_set(cfg, d, scope_node, scope_is_expr);
			struct expression_list *vlas = NULL;
			struct expression *sz;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (!ts_cfg_get_parent(cfg, sz, NULL))
					build_pmap_expr(cfg, sz, stmt, true, mark_uneval, depth + 1);
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (d->initializer)
				build_pmap_expr(cfg, d->initializer, stmt, true, mark_uneval, depth + 1);
		} END_FOR_EACH_PTR(d);
		break;
	}
	case STMT_EXPRESSION:
	case STMT_CONTEXT:
		build_pmap_expr(cfg, stmt->expression, stmt, true, mark_uneval, depth + 1);
		break;
	case STMT_RETURN:
		build_pmap_expr(cfg, stmt->ret_value, stmt, true, mark_uneval, depth + 1);
		break;
	case STMT_IF: {
		struct statement *cur = stmt;
		while (cur) {
			build_pmap_expr(cfg, cur->if_conditional, cur, true, mark_uneval, depth + 1);
			build_pmap_stmt(cfg, cur->if_true, cur, true, mark_uneval, depth + 1);
			if (cur->if_false && cur->if_false->type == STMT_IF) {
				pmap_set(cfg, cur->if_false, cur, true);
				if (mark_uneval)
					uneval_add(cfg, cur->if_false);
				cur = cur->if_false;
			} else {
				build_pmap_stmt(cfg, cur->if_false, cur, true, mark_uneval, depth + 1);
				break;
			}
		}
		break;
	}
	case STMT_ITERATOR: {
		struct symbol *d;
		FOR_EACH_PTR(stmt->iterator_syms, d) {
			if (!d)
				continue;
			vscope_set(cfg, d, stmt, false);
			struct expression_list *vlas = NULL;
			struct expression *sz;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (!ts_cfg_get_parent(cfg, sz, NULL))
					build_pmap_expr(cfg, sz, stmt, true, mark_uneval, depth + 1);
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (d->initializer)
				build_pmap_expr(cfg, d->initializer, stmt, true, mark_uneval, depth + 1);
		} END_FOR_EACH_PTR(d);
		build_pmap_stmt(cfg, stmt->iterator_pre_statement, stmt, true, mark_uneval, depth + 1);
		build_pmap_expr(cfg, stmt->iterator_pre_condition, stmt, true, mark_uneval, depth + 1);
		build_pmap_stmt(cfg, stmt->iterator_statement, stmt, true, mark_uneval, depth + 1);
		build_pmap_stmt(cfg, stmt->iterator_post_statement, stmt, true, mark_uneval, depth + 1);
		build_pmap_expr(cfg, stmt->iterator_post_condition, stmt, true, mark_uneval, depth + 1);
		break;
	}
	case STMT_SWITCH:
		build_pmap_expr(cfg, stmt->switch_expression, stmt, true, mark_uneval, depth + 1);
		build_pmap_stmt(cfg, stmt->switch_statement, stmt, true, mark_uneval, depth + 1);
		break;
	case STMT_GOTO:
		if (!stmt->goto_label)
			build_pmap_expr(cfg, stmt->goto_expression, stmt, true, mark_uneval, depth + 1);
		break;
	case STMT_ASM: {
		struct asm_operand *op;
		FOR_EACH_PTR(stmt->asm_outputs, op) {
			build_pmap_expr(cfg, op->expr, stmt, true, mark_uneval, depth + 1);
		} END_FOR_EACH_PTR(op);
		FOR_EACH_PTR(stmt->asm_inputs, op) {
			build_pmap_expr(cfg, op->expr, stmt, true, mark_uneval, depth + 1);
		} END_FOR_EACH_PTR(op);
		break;
	}
	default:
		break;
	}
}

/* ========================================================================
 * CFG Construction
 * ======================================================================== */

struct ts_cleanup_frame {
	struct symbol **vars;
	unsigned int nr_vars;
	unsigned int cap_vars;
	struct ts_cleanup_frame *parent;
	unsigned int depth;
};

struct ts_label_info {
	struct symbol *sym;
	struct ts_cfg_block *bb;
	unsigned int scope_depth;
	struct statement **scope_chain;
	unsigned int *scope_cleanup_counts;
};

struct ts_case_info {
	struct statement *case_stmt;
	struct ts_cfg_block *bb;
};

struct ts_target_frame {
	struct symbol *sym;        /* break or continue symbol */
	struct ts_cfg_block *bb;
	unsigned int scope_depth;
	bool is_continue;
	struct ts_target_frame *parent;
};

struct ts_cfg_builder {
	struct ts_cfg *cfg;
	struct ts_cfg_block *cur;

	struct ts_cleanup_frame *cleanups;
	struct statement **scope_stack;
	unsigned int *scope_cleanup_counts;
	unsigned int cur_depth;
	unsigned int cap_scope_stack;
	unsigned int rec_depth;

	struct ts_target_frame *targets;

	struct ts_label_info *labels;
	unsigned int nr_labels;
	unsigned int cap_labels;
	unsigned int *label_ht;
	unsigned int label_ht_cap;

	struct ts_case_info *cases;
	unsigned int nr_cases;
	unsigned int cap_cases;
	unsigned int *case_ht;
	unsigned int case_ht_cap;

	struct expression **lowered_vlas;
	unsigned int nr_lowered_vlas;
	unsigned int cap_lowered_vlas;
	/* VLA size expressions already walked by prescan_vla_exprs() (hash set) */
	const void **prescanned_vlas;
	unsigned int nr_prescanned_vlas;
	unsigned int cap_prescanned_vlas;

	struct ts_cfg_block *inline_ret_bb;
	unsigned int inline_cleanup_depth;
};

static struct ts_cfg_block *new_block(struct ts_cfg *cfg, struct position pos)
{
	struct ts_cfg_block *b = ts_xcalloc(1, sizeof(*b));
	b->id = cfg->nr_blocks;
	b->entry_pos = pos;
	b->exit_pos = pos;
	if (cfg->nr_blocks == cfg->cap_blocks) {
		cfg->cap_blocks = cfg->cap_blocks ? cfg->cap_blocks * 2 : 16;
		cfg->blocks = ts_xrealloc(cfg->blocks, cfg->cap_blocks * sizeof(*cfg->blocks));
	}
	cfg->blocks[cfg->nr_blocks++] = b;
	return b;
}

static void add_elem(struct ts_cfg_block *b, struct ts_cfg_elem elem)
{
	if (!b)
		return;
	if (b->nr_elems == b->cap_elems) {
		b->cap_elems = b->cap_elems ? b->cap_elems * 2 : 8;
		b->elems = ts_xrealloc(b->elems, b->cap_elems * sizeof(*b->elems));
	}
	b->elems[b->nr_elems++] = elem;
}

static void add_edge_ex(struct ts_cfg_block *from, struct ts_cfg_block *to,
			struct statement *case_stmt)
{
	if (!from)
		return;
	if (from->nr_succs == from->cap_succs) {
		unsigned int ncap = from->cap_succs ? from->cap_succs * 2 : 2;
		from->succs = ts_xrealloc(from->succs, ncap * sizeof(*from->succs));
		from->switch_cases = ts_xrealloc(from->switch_cases, ncap * sizeof(*from->switch_cases));
		from->cap_succs = ncap;
	}
	from->succs[from->nr_succs] = to;
	from->switch_cases[from->nr_succs] = case_stmt;
	from->nr_succs++;

	if (to) {
		if (to->nr_preds == to->cap_preds) {
			to->cap_preds = to->cap_preds ? to->cap_preds * 2 : 2;
			to->preds = ts_xrealloc(to->preds, to->cap_preds * sizeof(*to->preds));
		}
		to->preds[to->nr_preds++] = from;
	}
}

static void add_edge(struct ts_cfg_block *from, struct ts_cfg_block *to)
{
	add_edge_ex(from, to, NULL);
}

static bool block_has_succ(const struct ts_cfg_block *b,
			   const struct ts_cfg_block *target)
{
	for (unsigned int i = 0; i < b->nr_succs; i++) {
		if (b->succs[i] == target)
			return true;
	}
	return false;
}

static void push_scope_node(struct ts_cfg_builder *b, struct statement *stmt)
{
	if (b->cur_depth == b->cap_scope_stack) {
		b->cap_scope_stack = b->cap_scope_stack ? b->cap_scope_stack * 2 : 16;
		b->scope_stack = ts_xrealloc(b->scope_stack,
					 b->cap_scope_stack * sizeof(*b->scope_stack));
		b->scope_cleanup_counts = ts_xrealloc(b->scope_cleanup_counts,
						  b->cap_scope_stack *
						  sizeof(*b->scope_cleanup_counts));
	}
	b->scope_stack[b->cur_depth] = stmt;
	b->scope_cleanup_counts[b->cur_depth] = 0;
	b->cur_depth++;
}

static void pop_scope_node(struct ts_cfg_builder *b)
{
	if (b->cur_depth > 0)
		b->cur_depth--;
}

static void push_cleanup_scope(struct ts_cfg_builder *b, struct statement *scope_stmt)
{
	struct ts_cleanup_frame *f = ts_xcalloc(1, sizeof(*f));
	push_scope_node(b, scope_stmt);
	f->parent = b->cleanups;
	f->depth = b->cur_depth;
	b->cleanups = f;
}

static void register_cleanup_var(struct ts_cfg_builder *b, struct symbol *var)
{
	if (!var || !var->cleanup || !b->cleanups)
		return;
	struct ts_cleanup_frame *f = b->cleanups;
	if (f->nr_vars == f->cap_vars) {
		f->cap_vars = f->cap_vars ? f->cap_vars * 2 : 4;
		f->vars = ts_xrealloc(f->vars, f->cap_vars * sizeof(*f->vars));
	}
	f->vars[f->nr_vars++] = var;
	if (b->cur_depth > 0 && b->scope_cleanup_counts)
		b->scope_cleanup_counts[b->cur_depth - 1] = f->nr_vars;
}

static unsigned int label_lca_depth(const struct ts_cfg_builder *b,
				    const struct ts_label_info *li)
{
	unsigned int min_d = b->cur_depth < li->scope_depth ? b->cur_depth : li->scope_depth;
	unsigned int lca_depth = 0;

	while (lca_depth < min_d && b->scope_stack && li->scope_chain &&
	       b->scope_stack[lca_depth] == li->scope_chain[lca_depth])
		lca_depth++;
	return lca_depth;
}

static unsigned int label_lca_keep_cleanups(const struct ts_label_info *li,
					    unsigned int lca_depth)
{
	if (lca_depth == 0 || !li->scope_cleanup_counts)
		return 0;
	return li->scope_cleanup_counts[lca_depth - 1];
}

static bool has_cleanups_for_target(const struct ts_cfg_builder *b,
				    unsigned int lca_depth, unsigned int lca_keep)
{
	for (struct ts_cleanup_frame *f = b->cleanups; f && f->depth >= lca_depth; f = f->parent) {
		if (f->depth > lca_depth) {
			if (f->nr_vars > 0)
				return true;
		} else if (lca_depth > 0 && f->nr_vars > lca_keep) {
			return true;
		}
	}
	return false;
}

static void emit_cleanups_down_to_ex(struct ts_cfg_builder *b, unsigned int target_depth,
				     unsigned int target_keep)
{
	if (!b->cur)
		return;
	for (struct ts_cleanup_frame *f = b->cleanups; f && f->depth >= target_depth; f = f->parent) {
		unsigned int stop = 0;
		if (f->depth == target_depth) {
			if (target_depth == 0 || target_keep >= f->nr_vars)
				break;
			stop = target_keep;
		}
		for (unsigned int i = f->nr_vars; i > stop; i--) {
			struct symbol *var = f->vars[i - 1];
			struct ts_cfg_elem e = {
				.kind = TS_ELEM_CLEANUP,
				.decl = var,
				.expr = var->cleanup,
			};
			add_elem(b->cur, e);
		}
	}
}

static void emit_cleanups_down_to(struct ts_cfg_builder *b, unsigned int target_depth)
{
	emit_cleanups_down_to_ex(b, target_depth, UINT_MAX);
}

static void pop_cleanup_scope(struct ts_cfg_builder *b, bool emit)
{
	if (!b->cleanups)
		return;
	if (emit)
		emit_cleanups_down_to(b, b->cur_depth - 1);
	struct ts_cleanup_frame *f = b->cleanups;
	b->cleanups = f->parent;
	pop_scope_node(b);
	free(f->vars);
	free(f);
}

static void push_target(struct ts_cfg_builder *b, struct symbol *sym,
			struct ts_cfg_block *bb, bool is_continue)
{
	struct ts_target_frame *tf = ts_xcalloc(1, sizeof(*tf));
	tf->sym = sym;
	tf->bb = bb;
	tf->scope_depth = b->cur_depth;
	tf->is_continue = is_continue;
	tf->parent = b->targets;
	b->targets = tf;
}

static void pop_target(struct ts_cfg_builder *b)
{
	if (!b->targets)
		return;
	struct ts_target_frame *tf = b->targets;
	b->targets = tf->parent;
	free(tf);
}

static struct ts_target_frame *find_target(struct ts_cfg_builder *b, struct symbol *sym)
{
	for (struct ts_target_frame *tf = b->targets; tf; tf = tf->parent) {
		if (tf->sym == sym)
			return tf;
	}
	return NULL;
}

static void label_ht_rebuild(struct ts_cfg_builder *b, unsigned int new_cap)
{
	unsigned int *nt = ts_xcalloc(new_cap, sizeof(*nt));
	size_t mask = new_cap - 1;

	for (unsigned int i = 0; i < b->nr_labels; i++) {
		size_t h = ptr_hash(b->labels[i].sym) & mask;
		while (nt[h])
			h = (h + 1) & mask;
		nt[h] = i + 1;
	}
	free(b->label_ht);
	b->label_ht = nt;
	b->label_ht_cap = new_cap;
}

static struct ts_label_info *get_or_create_label(struct ts_cfg_builder *b, struct symbol *sym)
{
	if (b->label_ht_cap) {
		size_t mask = b->label_ht_cap - 1;
		size_t h = ptr_hash(sym) & mask;
		while (b->label_ht[h]) {
			unsigned int idx = b->label_ht[h] - 1;
			if (b->labels[idx].sym == sym)
				return &b->labels[idx];
			h = (h + 1) & mask;
		}
	} else {
		for (unsigned int i = 0; i < b->nr_labels; i++) {
			if (b->labels[i].sym == sym)
				return &b->labels[i];
		}
	}
	if (b->nr_labels == b->cap_labels) {
		b->cap_labels = b->cap_labels ? b->cap_labels * 2 : 8;
		b->labels = ts_xrealloc(b->labels, b->cap_labels * sizeof(*b->labels));
	}
	unsigned int idx = b->nr_labels++;
	struct ts_label_info *li = &b->labels[idx];
	li->sym = sym;
	/*
	 * Do not inherit sym->pos here: for forward goto/&&label references,
	 * Sparse sets sym->pos to the reference token rather than the label
	 * definition. Leave entry_pos empty so populate_block_locations()
	 * derives it from the first element at the label (or STMT_LABEL's
	 * position as fallback if empty).
	 */
	li->bb = new_block(b->cfg, (struct position){ 0 });
	li->scope_depth = 0;
	li->scope_chain = NULL;
	li->scope_cleanup_counts = NULL;
	if (b->label_ht_cap) {
		if (b->nr_labels * 2 >= b->label_ht_cap) {
			label_ht_rebuild(b, b->label_ht_cap * 2);
		} else {
			size_t mask = b->label_ht_cap - 1;
			size_t h = ptr_hash(sym) & mask;
			while (b->label_ht[h])
				h = (h + 1) & mask;
			b->label_ht[h] = idx + 1;
		}
	} else if (b->nr_labels >= 8) {
		label_ht_rebuild(b, 32);
	}
	return &b->labels[idx];
}

static void set_label_scope(struct ts_label_info *li, struct statement *const *stack,
			    const unsigned int *cleanup_counts, unsigned int depth)
{
	free(li->scope_chain);
	free(li->scope_cleanup_counts);
	li->scope_chain = NULL;
	li->scope_cleanup_counts = NULL;
	li->scope_depth = depth;
	if (depth > 0) {
		li->scope_chain = ts_xmalloc(depth * sizeof(*li->scope_chain));
		memcpy(li->scope_chain, stack, depth * sizeof(*li->scope_chain));
		li->scope_cleanup_counts = ts_xmalloc(depth * sizeof(*li->scope_cleanup_counts));
		memcpy(li->scope_cleanup_counts, cleanup_counts,
		       depth * sizeof(*li->scope_cleanup_counts));
	}
}

static void case_ht_rebuild(struct ts_cfg_builder *b, unsigned int new_cap)
{
	unsigned int *nt = ts_xcalloc(new_cap, sizeof(*nt));
	size_t mask = new_cap - 1;

	for (unsigned int i = 0; i < b->nr_cases; i++) {
		size_t h = ptr_hash(b->cases[i].case_stmt) & mask;
		while (nt[h])
			h = (h + 1) & mask;
		nt[h] = i + 1;
	}
	free(b->case_ht);
	b->case_ht = nt;
	b->case_ht_cap = new_cap;
}

static struct ts_cfg_block *get_or_create_case_bb(struct ts_cfg_builder *b,
						  struct statement *case_stmt)
{
	if (b->case_ht_cap) {
		size_t mask = b->case_ht_cap - 1;
		size_t h = ptr_hash(case_stmt) & mask;
		while (b->case_ht[h]) {
			unsigned int idx = b->case_ht[h] - 1;
			if (b->cases[idx].case_stmt == case_stmt)
				return b->cases[idx].bb;
			h = (h + 1) & mask;
		}
	} else {
		for (unsigned int i = 0; i < b->nr_cases; i++) {
			if (b->cases[i].case_stmt == case_stmt)
				return b->cases[i].bb;
		}
	}
	if (b->nr_cases == b->cap_cases) {
		b->cap_cases = b->cap_cases ? b->cap_cases * 2 : 8;
		b->cases = ts_xrealloc(b->cases, b->cap_cases * sizeof(*b->cases));
	}
	unsigned int idx = b->nr_cases++;
	struct ts_case_info *ci = &b->cases[idx];
	ci->case_stmt = case_stmt;
	ci->bb = new_block(b->cfg, case_stmt->pos);
	if (b->case_ht_cap) {
		if (b->nr_cases * 2 >= b->case_ht_cap) {
			case_ht_rebuild(b, b->case_ht_cap * 2);
		} else {
			size_t mask = b->case_ht_cap - 1;
			size_t h = ptr_hash(case_stmt) & mask;
			while (b->case_ht[h])
				h = (h + 1) & mask;
			b->case_ht[h] = idx + 1;
		}
	} else if (b->nr_cases >= 8) {
		case_ht_rebuild(b, 32);
	}
	return ci->bb;
}

/* Pre-scan labels to record each label's enclosing lexical cleanup-scope chain */
static void prescan_labels_inner(struct ts_cfg_builder *b, struct statement *stmt);
static void prescan_labels_expr_inner(struct ts_cfg_builder *b, struct expression *e);

static void prescan_labels_expr(struct ts_cfg_builder *b, struct expression *e)
{
	if (!e)
		return;
	if (b->rec_depth >= 1024) {
		b->cfg->depth_exceeded = true;
		return;
	}
	b->rec_depth++;
	prescan_labels_expr_inner(b, e);
	b->rec_depth--;
}

static void prescan_labels(struct ts_cfg_builder *b, struct statement *stmt)
{
	if (!stmt)
		return;
	if (b->rec_depth >= 1024) {
		b->cfg->depth_exceeded = true;
		return;
	}
	b->rec_depth++;
	prescan_labels_inner(b, stmt);
	b->rec_depth--;
}

/* Returns false if @sz was prescanned before. */
static bool prescanned_vla_insert(struct ts_cfg_builder *b, const void *sz)
{
	size_t mask, h;

	if (b->nr_prescanned_vlas * 2 >= b->cap_prescanned_vlas) {
		unsigned int ncap = b->cap_prescanned_vlas ? b->cap_prescanned_vlas * 2 : 32;
		const void **nt = ts_xcalloc(ncap, sizeof(*nt));

		for (unsigned int i = 0; i < b->cap_prescanned_vlas; i++) {
			if (!b->prescanned_vlas[i])
				continue;
			h = ptr_hash(b->prescanned_vlas[i]) & (ncap - 1);
			while (nt[h])
				h = (h + 1) & (ncap - 1);
			nt[h] = b->prescanned_vlas[i];
		}
		free(b->prescanned_vlas);
		b->prescanned_vlas = nt;
		b->cap_prescanned_vlas = ncap;
	}
	mask = b->cap_prescanned_vlas - 1;
	for (h = ptr_hash(sz) & mask; b->prescanned_vlas[h]; h = (h + 1) & mask) {
		if (b->prescanned_vlas[h] == sz)
			return false;
	}
	b->prescanned_vlas[h] = sz;
	b->nr_prescanned_vlas++;
	return true;
}

static void prescan_vla_exprs(struct ts_cfg_builder *b, struct symbol *type,
			      const void *expected_parent)
{
	struct expression_list *vlas = NULL;
	struct expression *sz;

	ts_collect_type_vla_exprs(type, true, &vlas);
	FOR_EACH_PTR(vlas, sz) {
		/*
		 * Declarators of one statement can share a VLA type; walking
		 * its size once per declarator is exponential when nested.
		 */
		if ((!expected_parent || ts_cfg_get_parent(b->cfg, sz, NULL) == expected_parent) &&
		    prescanned_vla_insert(b, sz))
			prescan_labels_expr(b, sz);
	} END_FOR_EACH_PTR(sz);
	free_ptr_list(&vlas);
}

static void prescan_labels_expr_inner(struct ts_cfg_builder *b, struct expression *e)
{
	if (!e)
		return;
	if ((e->ts_is_addrof || e->ts_is_array_decay || e->ts_is_fn_decay) &&
	    expr_ts_orig_base(e)) {
		prescan_labels_expr(b, expr_ts_orig_base(e));
		return;
	}
	if (e->ts_sizeof_vla) {
		if (e->type == EXPR_BINOP) {
			if (e->left && e->left->type == EXPR_CAST && e->left->cast_expression) {
				if (ts_cfg_get_parent(b->cfg, e->left->cast_expression, NULL) == e->left)
					prescan_labels_expr(b, e->left);
			} else {
				prescan_labels_expr(b, e->left);
			}
			prescan_labels_expr(b, e->right);
			return;
		}
		if (e->type == EXPR_CAST && e->cast_expression) {
			if (ts_cfg_get_parent(b->cfg, e->cast_expression, NULL) == e)
				prescan_labels_expr(b, e->cast_expression);
			return;
		}
	}
	switch (e->type) {
	case EXPR_VALUE:
		if (e->ts_has_prov) {
			if (expr_ts_orig_base(e))
				prescan_labels_expr(b, expr_ts_orig_base(e));
			if (expr_ts_orig_index(e))
				prescan_labels_expr(b, expr_ts_orig_index(e));
		}
		break;
	case EXPR_PREOP:
	case EXPR_POSTOP: {
		struct symbol *cl_sym = anon_compound_literal_sym(e);
		if (cl_sym) {
			prescan_vla_exprs(b, cl_sym, e);
			if (cl_sym->initializer)
				prescan_labels_expr(b, cl_sym->initializer);
		}
		if (e->ts_is_member_deref && expr_ts_orig_base(e))
			prescan_labels_expr(b, expr_ts_orig_base(e));
		else
			prescan_labels_expr(b, e->unop);
		break;
	}
	case EXPR_BINOP:
	case EXPR_ASSIGNMENT:
	case EXPR_LOGICAL:
	case EXPR_COMMA:
	case EXPR_COMPARE: {
		struct expression *cur = e;
		while (cur && cur->left &&
		       (cur->left->type == EXPR_BINOP || cur->left->type == EXPR_COMPARE ||
			cur->left->type == EXPR_COMMA) &&
		       !(cur->left->ts_is_addrof || cur->left->ts_is_array_decay ||
			 cur->left->ts_is_fn_decay || cur->left->ts_sizeof_vla)) {
			prescan_labels_expr(b, cur->right);
			cur = cur->left;
		}
		prescan_labels_expr(b, cur->left);
		prescan_labels_expr(b, cur->right);
		break;
	}
	case EXPR_SYMBOL:
		break;
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		if (e->type != EXPR_IMPLIED_CAST && e->cast_type)
			prescan_vla_exprs(b, e->cast_type, e);
		prescan_labels_expr(b, e->cast_expression);
		break;
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		prescan_labels_expr(b, e->conditional);
		if (e->cond_true)
			prescan_labels_expr(b, e->cond_true);
		prescan_labels_expr(b, e->cond_false);
		break;
	case EXPR_CALL: {
		if (ts_is_unevaluated_builtin_call(e))
			break;
		bool is_ovf_p = ts_is_overflow_p_builtin_call(e);
		unsigned int arg_idx = 0;
		struct expression *arg;
		prescan_labels_expr(b, e->fn);
		FOR_EACH_PTR(e->args, arg) {
			if (!(is_ovf_p && arg_idx >= 2))
				prescan_labels_expr(b, arg);
			arg_idx++;
		} END_FOR_EACH_PTR(arg);
		break;
	}
	case EXPR_STATEMENT:
		prescan_labels(b, e->statement);
		break;
	case EXPR_SLICE:
		if (e->ts_is_member_deref && expr_ts_orig_base(e))
			prescan_labels_expr(b, expr_ts_orig_base(e));
		else
			prescan_labels_expr(b, e->base);
		break;
	case EXPR_INITIALIZER: {
		struct expression *sub;
		FOR_EACH_PTR(e->expr_list, sub) {
			prescan_labels_expr(b, sub);
		} END_FOR_EACH_PTR(sub);
		break;
	}
	case EXPR_POS:
		prescan_labels_expr(b, e->init_expr);
		break;
	case EXPR_IDENTIFIER:
		prescan_labels_expr(b, e->ident_expression);
		break;
	case EXPR_INDEX:
		prescan_labels_expr(b, e->idx_expression);
		break;
	default:
		break;
	}
}

static void prescan_labels_inner(struct ts_cfg_builder *b, struct statement *stmt)
{
	while (stmt && (stmt->type == STMT_CASE || stmt->type == STMT_LABEL)) {
		if (stmt->type == STMT_LABEL) {
			struct ts_label_info *li = get_or_create_label(b, stmt->label_identifier);
			set_label_scope(li, b->scope_stack, b->scope_cleanup_counts, b->cur_depth);
			stmt = stmt->label_statement;
		} else {
			stmt = stmt->case_statement;
		}
	}
	if (!stmt)
		return;
	switch (stmt->type) {
	case STMT_COMPOUND: {
		struct statement *s;
		push_scope_node(b, stmt);
		if (stmt->args)
			prescan_labels(b, stmt->args);
		FOR_EACH_PTR(stmt->stmts, s) {
			prescan_labels(b, s);
		} END_FOR_EACH_PTR(s);
		pop_scope_node(b);
		break;
	}
	case STMT_DECLARATION: {
		struct symbol *d;
		FOR_EACH_PTR(stmt->typedefs, d) {
			if (d)
				prescan_vla_exprs(b, d, stmt);
		} END_FOR_EACH_PTR(d);
		FOR_EACH_PTR(stmt->declaration, d) {
			if (!d)
				continue;
			if (!(d->ctype.modifiers & MOD_EXTERN))
				prescan_vla_exprs(b, d, stmt);
			if (d->initializer && !(d->ctype.modifiers & MOD_STATIC))
				prescan_labels_expr(b, d->initializer);
			if (d->cleanup && !(d->ctype.modifiers & MOD_EXTERN) &&
			    (!d->ctype.base_type || d->ctype.base_type->type != SYM_FN) &&
			    b->cur_depth > 0 && b->scope_cleanup_counts)
				b->scope_cleanup_counts[b->cur_depth - 1]++;
		} END_FOR_EACH_PTR(d);
		break;
	}
	case STMT_EXPRESSION:
		prescan_labels_expr(b, stmt->expression);
		break;
	case STMT_RETURN:
		prescan_labels_expr(b, stmt->ret_value);
		break;
	case STMT_IF: {
		struct statement *cur = stmt;
		while (cur) {
			prescan_labels_expr(b, cur->if_conditional);
			prescan_labels(b, cur->if_true);
			if (cur->if_false && cur->if_false->type == STMT_IF) {
				cur = cur->if_false;
			} else {
				prescan_labels(b, cur->if_false);
				break;
			}
		}
		break;
	}
	case STMT_ITERATOR: {
		struct symbol *d;
		push_scope_node(b, stmt);
		FOR_EACH_PTR(stmt->iterator_syms, d) {
			if (!d)
				continue;
			if (!(d->ctype.modifiers & MOD_EXTERN))
				prescan_vla_exprs(b, d, stmt);
			if (d->initializer && !(d->ctype.modifiers & MOD_STATIC))
				prescan_labels_expr(b, d->initializer);
			if (d->cleanup && !(d->ctype.modifiers & MOD_EXTERN) &&
			    (!d->ctype.base_type || d->ctype.base_type->type != SYM_FN) &&
			    b->cur_depth > 0 && b->scope_cleanup_counts)
				b->scope_cleanup_counts[b->cur_depth - 1]++;
		} END_FOR_EACH_PTR(d);
		prescan_labels(b, stmt->iterator_pre_statement);
		prescan_labels_expr(b, stmt->iterator_pre_condition);
		prescan_labels(b, stmt->iterator_statement);
		prescan_labels(b, stmt->iterator_post_statement);
		prescan_labels_expr(b, stmt->iterator_post_condition);
		pop_scope_node(b);
		break;
	}
	case STMT_SWITCH:
		prescan_labels_expr(b, stmt->switch_expression);
		prescan_labels(b, stmt->switch_statement);
		break;
	case STMT_GOTO:
		if (!stmt->goto_label)
			prescan_labels_expr(b, stmt->goto_expression);
		break;
	case STMT_ASM: {
		struct asm_operand *op;
		FOR_EACH_PTR(stmt->asm_outputs, op) {
			prescan_labels_expr(b, op->expr);
		} END_FOR_EACH_PTR(op);
		FOR_EACH_PTR(stmt->asm_inputs, op) {
			prescan_labels_expr(b, op->expr);
		} END_FOR_EACH_PTR(op);
		break;
	}
	default:
		break;
	}
}

static struct symbol *cfg_decl_in_current_tu(struct symbol *sym)
{
	if (!sym || sym->type != SYM_NODE || sym->namespace != NS_SYMBOL ||
	    (sym->ts_parent && (sym->ts_parent->type == SYM_STRUCT ||
				sym->ts_parent->type == SYM_UNION)) ||
	    stream_in_current_tu(sym->pos.stream))
		return sym;
	for (sym = sym->same_symbol; sym; sym = sym->same_symbol) {
		if (sym->namespace != NS_SYMBOL ||
		    (sym->ts_parent && (sym->ts_parent->type == SYM_STRUCT ||
					sym->ts_parent->type == SYM_UNION)))
			return NULL;
		if (stream_in_current_tu(sym->pos.stream))
			return sym;
	}
	return NULL;
}

static bool type_is_noreturn(struct symbol *ct)
{
	int depth;

	/*
	 * Look through typedefs and pointers until the function type is
	 * reached, e.g. for 'typedef void fn_t(void) __attribute__((noreturn));
	 * fn_t *fp; fp();'.
	 */
	for (depth = 0; ct && depth < 16; depth++) {
		if (ct->type == SYM_NODE) {
			ct = cfg_decl_in_current_tu(ct);
			if (!ct)
				return false;
		}
		if (ct->type == SYM_PTR && ct->ctype.base_type &&
		    ct->ctype.base_type->type == SYM_NODE &&
		    !stream_in_current_tu(ct->ctype.base_type->pos.stream)) {
			ct = cfg_decl_in_current_tu(ct->ctype.base_type);
			if (!ct)
				return false;
			continue;
		}
		if (ct->ctype.modifiers & MOD_NORETURN)
			return true;
		if (ct->type != SYM_NODE && ct->type != SYM_PTR)
			break;
		ct = ct->ctype.base_type;
	}
	return false;
}

static bool callee_expr_is_noreturn(struct expression *fn, int depth)
{
	struct expression *base;

	if (!fn || depth > 32)
		return false;
	base = fn;
	while (base->type == EXPR_PREOP && (base->op == '*' || base->op == '(') &&
	       base->unop)
		base = base->unop;
	if (base->type == EXPR_COMMA)
		return callee_expr_is_noreturn(base->right, depth + 1);
	if (base->type == EXPR_CONDITIONAL || base->type == EXPR_SELECT) {
		bool cv = false;
		struct expression *t_arm = base->cond_true ? base->cond_true : base->conditional;
		if (ts_static_bool_value(base->conditional, &cv))
			return callee_expr_is_noreturn(cv ? t_arm : base->cond_false, depth + 1);
		return callee_expr_is_noreturn(t_arm, depth + 1) &&
		       callee_expr_is_noreturn(base->cond_false, depth + 1);
	}
	if (base->type == EXPR_SYMBOL && base->symbol &&
	    base->symbol->type == SYM_NODE &&
	    base->symbol->namespace == NS_SYMBOL &&
	    !stream_in_current_tu(base->symbol->pos.stream)) {
		struct symbol *cur = cfg_decl_in_current_tu(base->symbol);
		return cur && type_is_noreturn(cur);
	}
	if (fn->ctype && type_is_noreturn(fn->ctype))
		return true;
	/*
	 * A call through a function pointer is evaluated as '(*fp)()'. The
	 * noreturn modifier of a typedef'd function type is recorded on the
	 * pointer and not on the function type it points at.
	 */
	while (fn->type == EXPR_PREOP && (fn->op == '*' || fn->op == '(') && fn->unop) {
		fn = fn->unop;
		if (fn->ctype && type_is_noreturn(fn->ctype))
			return true;
	}
	return false;
}

static bool call_is_noreturn(struct expression *call)
{
	if (!call || call->type != EXPR_CALL || !call->fn || !call->fn->ctype)
		return false;
	return callee_expr_is_noreturn(call->fn, 0);
}

static void lower_stmt_inner(struct ts_cfg_builder *b, struct statement *stmt);
static void lower_expr_inner(struct ts_cfg_builder *b, struct expression *e);

static void lower_stmt(struct ts_cfg_builder *b, struct statement *stmt)
{
	if (!stmt)
		return;
	if (b->rec_depth >= 1024) {
		b->cfg->depth_exceeded = true;
		return;
	}
	b->rec_depth++;
	lower_stmt_inner(b, stmt);
	b->rec_depth--;
}

static void lower_expr(struct ts_cfg_builder *b, struct expression *e)
{
	if (!e || !b->cur)
		return;
	if (b->rec_depth >= 1024) {
		b->cfg->depth_exceeded = true;
		return;
	}
	b->rec_depth++;
	lower_expr_inner(b, e);
	b->rec_depth--;
}

static bool vla_expr_is_lowered(const struct ts_cfg_builder *b, struct expression *sz)
{
	for (unsigned int i = 0; i < b->nr_lowered_vlas; i++) {
		if (b->lowered_vlas[i] == sz)
			return true;
	}
	return false;
}

static void record_lowered_vla(struct ts_cfg_builder *b, struct expression *sz)
{
	if (b->nr_lowered_vlas == b->cap_lowered_vlas) {
		b->cap_lowered_vlas = b->cap_lowered_vlas ? b->cap_lowered_vlas * 2 : 8;
		b->lowered_vlas = ts_xrealloc(b->lowered_vlas,
					  b->cap_lowered_vlas * sizeof(*b->lowered_vlas));
	}
	b->lowered_vlas[b->nr_lowered_vlas++] = sz;
}

static void lower_vla_exprs(struct ts_cfg_builder *b, struct symbol *type)
{
	struct expression_list *vlas = NULL;
	struct expression *sz;

	ts_collect_type_vla_exprs(type, true, &vlas);
	FOR_EACH_PTR(vlas, sz) {
		if (vla_expr_is_lowered(b, sz))
			continue;
		record_lowered_vla(b, sz);
		lower_expr(b, sz);
	} END_FOR_EACH_PTR(sz);
	free_ptr_list(&vlas);
}

static struct expression *unwrap_static_bool_cond(struct expression *cond)
{
	while (cond) {
		if (cond->type == EXPR_PREOP && cond->op == '(')
			cond = cond->unop;
		else if (cond->type == EXPR_COMMA)
			cond = cond->right;
		else
			break;
	}
	return cond;
}

static void lower_cond_branch_ex(struct ts_cfg_builder *b, struct expression *cond,
				 struct statement *term_stmt, struct expression *term_expr,
				 struct expression *term_logical,
				 struct ts_cfg_block *true_bb, struct ts_cfg_block *false_bb)
{
	if (!b->cur)
		return;

	while (cond && cond->type == EXPR_PREOP && cond->op == '(')
		cond = cond->unop;
	if (!cond) {
		add_edge(b->cur, true_bb);
		b->cur = NULL;
		return;
	}

	if (cond->type == EXPR_LOGICAL && b->rec_depth < 1024) {
		if (cond->op == SPECIAL_LOGICAL_AND) {
			struct ts_cfg_block *rhs_bb = new_block(b->cfg, cond->right ? cond->right->pos : cond->pos);
			b->rec_depth++;
			lower_cond_branch_ex(b, cond->left, NULL, cond, NULL, rhs_bb, false_bb);
			if (rhs_bb->nr_preds > 0) {
				b->cur = rhs_bb;
				lower_cond_branch_ex(b, cond->right, term_stmt, term_expr,
						     term_logical ? term_logical : cond,
						     true_bb, false_bb);
			} else {
				b->cur = NULL;
			}
			b->rec_depth--;
			return;
		}
		if (cond->op == SPECIAL_LOGICAL_OR) {
			struct ts_cfg_block *rhs_bb = new_block(b->cfg, cond->right ? cond->right->pos : cond->pos);
			b->rec_depth++;
			lower_cond_branch_ex(b, cond->left, NULL, cond, NULL, true_bb, rhs_bb);
			if (rhs_bb->nr_preds > 0) {
				b->cur = rhs_bb;
				lower_cond_branch_ex(b, cond->right, term_stmt, term_expr,
						     term_logical ? term_logical : cond,
						     true_bb, false_bb);
			} else {
				b->cur = NULL;
			}
			b->rec_depth--;
			return;
		}
	}

	lower_expr(b, cond);
	if (!b->cur)
		return;

	struct ts_cfg_block *bb = b->cur;
	if (term_expr && term_expr->type == EXPR_LOGICAL && !term_stmt) {
		bb->term_kind = (term_expr->op == SPECIAL_LOGICAL_AND)
					? TS_TERM_LOGICAL_AND : TS_TERM_LOGICAL_OR;
	} else if (term_expr && (term_expr->type == EXPR_CONDITIONAL ||
				 term_expr->type == EXPR_SELECT) && !term_stmt) {
		bb->term_kind = TS_TERM_COND;
	} else {
		bb->term_kind = TS_TERM_BRANCH;
	}
	bb->term_cond = cond;
	bb->term_expr = term_expr;
	bb->term_logical = term_logical;
	bb->term_stmt = term_stmt;
	bb->exit_pos = cond->pos;

	bool static_val = false;
	if (ts_static_bool_value(unwrap_static_bool_cond(cond), &static_val)) {
		add_edge(bb, static_val ? true_bb : NULL);
		add_edge(bb, static_val ? NULL : false_bb);
	} else {
		add_edge(bb, true_bb);
		add_edge(bb, false_bb);
	}
	b->cur = NULL;
}

static void lower_cond_branch(struct ts_cfg_builder *b, struct expression *cond,
			      struct statement *term_stmt, struct expression *term_expr,
			      struct ts_cfg_block *true_bb, struct ts_cfg_block *false_bb)
{
	lower_cond_branch_ex(b, cond, term_stmt, term_expr, NULL, true_bb, false_bb);
}

static void lower_expr_inner(struct ts_cfg_builder *b, struct expression *e)
{
	if (!e || !b->cur)
		return;

	if ((e->ts_is_addrof || e->ts_is_array_decay || e->ts_is_fn_decay) &&
	    expr_ts_orig_base(e)) {
		lower_expr(b, expr_ts_orig_base(e));
		if (b->cur &&
		    e->type != EXPR_CALL && e->type != EXPR_ASSIGNMENT &&
		    e->type != EXPR_POSTOP && e->type != EXPR_LOGICAL &&
		    !(e->type == EXPR_PREOP &&
		      (e->op == SPECIAL_INCREMENT || e->op == SPECIAL_DECREMENT)))
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
		return;
	}
	if (e->ts_sizeof_vla) {
		if (e->type == EXPR_BINOP) {
			if (e->left && e->left->type == EXPR_CAST && e->left->cast_expression) {
				struct expression *sz = e->left->cast_expression;
				if (!vla_expr_is_lowered(b, sz)) {
					record_lowered_vla(b, sz);
					lower_expr(b, sz);
					if (b->cur)
						add_elem(b->cur, (struct ts_cfg_elem){
							.kind = TS_ELEM_EXPR,
							.expr = e->left,
						});
				}
			} else {
				lower_expr(b, e->left);
			}
			lower_expr(b, e->right);
			if (b->cur)
				add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
			return;
		}
		if (e->type == EXPR_CAST && e->cast_expression) {
			struct expression *sz = e->cast_expression;
			if (!vla_expr_is_lowered(b, sz)) {
				record_lowered_vla(b, sz);
				lower_expr(b, sz);
			}
			if (b->cur)
				add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
			return;
		}
	}

	switch (e->type) {
	case EXPR_VALUE:
		if (e->ts_has_prov) {
			if (expr_ts_orig_base(e))
				lower_expr(b, expr_ts_orig_base(e));
			if (b->cur && expr_ts_orig_index(e))
				lower_expr(b, expr_ts_orig_index(e));
		}
		if (b->cur)
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
		return;
	case EXPR_FVALUE:
	case EXPR_STRING:
	case EXPR_LABEL:
	case EXPR_TYPE:
	case EXPR_SYMBOL:
		add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
		return;

	case EXPR_PREOP:
		if (e->op == '(') {
			lower_expr(b, e->unop);
			return;
		}
		{
			struct symbol *cl_sym = anon_compound_literal_sym(e);
			if (cl_sym) {
				lower_vla_exprs(b, cl_sym);
				if (cl_sym->initializer)
					lower_expr(b, cl_sym->initializer);
			} else if (e->ts_is_member_deref && expr_ts_orig_base(e)) {
				lower_expr(b, expr_ts_orig_base(e));
			} else if (!(e->op == '*' && e->ts_is_lval_deref)) {
				lower_expr(b, e->unop);
			}
		}
		if (b->cur)
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
		return;

	case EXPR_POSTOP:
		lower_expr(b, e->unop);
		if (b->cur)
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
		return;

	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		if (e->type != EXPR_IMPLIED_CAST && e->cast_type)
			lower_vla_exprs(b, e->cast_type);
		lower_expr(b, e->cast_expression);
		if (b->cur)
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
		return;

	case EXPR_LOGICAL: {
		/* Logical && / || in VALUE position */
		struct ts_cfg_block *rhs_bb = new_block(b->cfg, e->right ? e->right->pos : e->pos);
		struct ts_cfg_block *merge_bb = new_block(b->cfg, e->pos);
		bool is_and = (e->op == SPECIAL_LOGICAL_AND);

		lower_cond_branch(b, e->left, NULL, e,
				  is_and ? rhs_bb : merge_bb,
				  is_and ? merge_bb : rhs_bb);

		if (rhs_bb->nr_preds > 0) {
			b->cur = rhs_bb;
			lower_expr(b, e->right);
			if (b->cur) {
				add_edge(b->cur, merge_bb);
				b->cur = NULL;
			}
		}
		b->cur = merge_bb->nr_preds > 0 ? merge_bb : NULL;
		if (b->cur)
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
		return;
	}

	case EXPR_CONDITIONAL:
	case EXPR_SELECT: {
		struct ts_cfg_block *true_bb = new_block(b->cfg, e->cond_true ? e->cond_true->pos : e->pos);
		struct ts_cfg_block *false_bb = new_block(b->cfg, e->cond_false ? e->cond_false->pos : e->pos);
		struct ts_cfg_block *merge_bb = new_block(b->cfg, e->pos);

		if (e->cond_true) {
			lower_cond_branch(b, e->conditional, NULL, e, true_bb, false_bb);
		} else {
			lower_expr(b, e->conditional);
			if (!b->cur)
				return;
			b->cur->term_kind = TS_TERM_COND;
			b->cur->term_cond = e->conditional;
			b->cur->term_expr = e;
			b->cur->exit_pos = e->conditional ? e->conditional->pos : e->pos;
			bool static_val = false;
			if (ts_static_bool_value(unwrap_static_bool_cond(e->conditional), &static_val)) {
				add_edge(b->cur, static_val ? true_bb : NULL);
				add_edge(b->cur, static_val ? NULL : false_bb);
			} else {
				add_edge(b->cur, true_bb);
				add_edge(b->cur, false_bb);
			}
			b->cur = NULL;
		}

		if (true_bb->nr_preds > 0) {
			b->cur = true_bb;
			if (e->cond_true)
				lower_expr(b, e->cond_true);
			if (b->cur) {
				add_edge(b->cur, merge_bb);
				b->cur = NULL;
			}
		}

		if (false_bb->nr_preds > 0) {
			b->cur = false_bb;
			lower_expr(b, e->cond_false);
			if (b->cur) {
				add_edge(b->cur, merge_bb);
				b->cur = NULL;
			}
		}

		b->cur = merge_bb->nr_preds > 0 ? merge_bb : NULL;
		if (b->cur)
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
		return;
	}

	case EXPR_BINOP:
	case EXPR_COMPARE:
	case EXPR_COMMA: {
		struct expression **spine = NULL;
		unsigned int nspine = 0, cap_spine = 0;
		struct expression *cur = e;

		while (cur && cur->left &&
		       (cur->left->type == EXPR_BINOP || cur->left->type == EXPR_COMPARE ||
			cur->left->type == EXPR_COMMA) &&
		       !(cur->left->ts_is_addrof || cur->left->ts_is_array_decay ||
			 cur->left->ts_is_fn_decay || cur->left->ts_sizeof_vla)) {
			if (nspine == cap_spine) {
				cap_spine = cap_spine ? cap_spine * 2 : 16;
				spine = ts_xrealloc(spine, cap_spine * sizeof(*spine));
			}
			spine[nspine++] = cur;
			cur = cur->left;
		}
		lower_expr(b, cur->left);
		lower_expr(b, cur->right);
		if (b->cur)
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = cur });
		for (unsigned int i = nspine; i > 0; i--) {
			struct expression *node = spine[i - 1];
			lower_expr(b, node->right);
			if (b->cur)
				add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = node });
		}
		free(spine);
		return;
	}

	case EXPR_ASSIGNMENT:
		lower_expr(b, e->right);
		lower_expr(b, e->left);
		if (b->cur)
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
		return;

	case EXPR_CALL: {
		if (ts_is_unevaluated_builtin_call(e)) {
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
			return;
		}
		bool is_ovf_p = ts_is_overflow_p_builtin_call(e);
		unsigned int arg_idx = 0;
		lower_expr(b, e->fn);
		struct expression *arg;
		FOR_EACH_PTR(e->args, arg) {
			if (!(is_ovf_p && arg_idx >= 2))
				lower_expr(b, arg);
			arg_idx++;
		} END_FOR_EACH_PTR(arg);
		if (b->cur) {
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
			if (call_is_noreturn(e)) {
				b->cur->never_returns = true;
				b->cur->exit_pos = e->pos;
				add_edge(b->cur, b->cfg->exit);
				b->cur = NULL;
			}
		}
		return;
	}

	case EXPR_STATEMENT:
		if (e->statement && e->statement->type == STMT_COMPOUND && e->statement->ret) {
			struct ts_cfg_block *after_inline = new_block(b->cfg, (struct position){ 0 });
			struct ts_cfg_block *saved_ret = b->inline_ret_bb;
			unsigned int saved_depth = b->inline_cleanup_depth;
			b->inline_ret_bb = after_inline;
			b->inline_cleanup_depth = b->cur_depth;
			lower_stmt(b, e->statement);
			if (b->cur) {
				add_edge(b->cur, after_inline);
				b->cur = NULL;
			}
			b->inline_ret_bb = saved_ret;
			b->inline_cleanup_depth = saved_depth;
			b->cur = after_inline->nr_preds > 0 ? after_inline : NULL;
		} else {
			lower_stmt(b, e->statement);
		}
		if (b->cur)
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
		return;

	case EXPR_SLICE:
		if (e->ts_is_member_deref && expr_ts_orig_base(e))
			lower_expr(b, expr_ts_orig_base(e));
		else
			lower_expr(b, e->base);
		if (b->cur)
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
		return;

	case EXPR_INITIALIZER: {
		struct expression *sub;
		FOR_EACH_PTR(e->expr_list, sub) {
			lower_expr(b, sub);
		} END_FOR_EACH_PTR(sub);
		if (b->cur)
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_EXPR, .expr = e });
		return;
	}

	case EXPR_POS:
		lower_expr(b, e->init_expr);
		return;

	case EXPR_IDENTIFIER:
		lower_expr(b, e->ident_expression);
		return;

	case EXPR_INDEX:
		lower_expr(b, e->idx_expression);
		return;

	default:
		return;
	}
}

static void lower_decl_list(struct ts_cfg_builder *b, struct symbol_list *decls)
{
	struct symbol *d;
	FOR_EACH_PTR(decls, d) {
		if (!d || !b->cur)
			continue;
		if (d->namespace == NS_TYPEDEF) {
			lower_vla_exprs(b, d);
			continue;
		}
		if (d->ctype.modifiers & MOD_EXTERN)
			continue;
		if (d->ctype.base_type && d->ctype.base_type->type == SYM_FN)
			continue;
		/* Emit VLA size expressions (including pointer-to-VLA!) */
		lower_vla_exprs(b, d);

		if (d->initializer && !(d->ctype.modifiers & MOD_STATIC))
			lower_expr(b, d->initializer);
		if (b->cur) {
			add_elem(b->cur, (struct ts_cfg_elem){ .kind = TS_ELEM_DECL, .decl = d });
			if (d->cleanup)
				register_cleanup_var(b, d);
		}
	} END_FOR_EACH_PTR(d);
}

static bool stmt_contains_label_or_case(struct statement *s, int depth)
{
	if (!s)
		return false;
	if (depth > 256)
		return true;
	switch (s->type) {
	case STMT_LABEL:
	case STMT_CASE:
		return true;
	case STMT_COMPOUND: {
		struct statement *sub;
		if (stmt_contains_label_or_case(s->args, depth + 1))
			return true;
		FOR_EACH_PTR(s->stmts, sub) {
			if (stmt_contains_label_or_case(sub, depth + 1))
				return true;
		} END_FOR_EACH_PTR(sub);
		return false;
	}
	case STMT_IF: {
		struct statement *cur = s;
		while (cur) {
			if (stmt_contains_label_or_case(cur->if_true, depth + 1))
				return true;
			if (cur->if_false && cur->if_false->type == STMT_IF)
				cur = cur->if_false;
			else
				return stmt_contains_label_or_case(cur->if_false, depth + 1);
		}
		return false;
	}
	case STMT_ITERATOR:
		return stmt_contains_label_or_case(s->iterator_pre_statement, depth + 1) ||
		       stmt_contains_label_or_case(s->iterator_statement, depth + 1) ||
		       stmt_contains_label_or_case(s->iterator_post_statement, depth + 1);
	case STMT_SWITCH:
		return stmt_contains_label_or_case(s->switch_statement, depth + 1);
	default:
		return false;
	}
}

static bool eval_switch_const(struct expression *e, struct ts_int *out)
{
	struct expression *u;

	if (!e || expr_has_side_effects(e))
		return false;
	if (ts_eval_runtime_const(e, out))
		return true;
	u = e;
	while (u && u->type == EXPR_PREOP && u->op == '(')
		u = u->unop;
	if (u && (u->type == EXPR_LOGICAL ||
		  (u->type == EXPR_PREOP && u->op == '!') ||
		  (u->ctype && ts_is_bool_type(u->ctype)))) {
		bool bv = false;
		if (ts_static_bool_value(u, &bv)) {
			*out = ts_int_from_u64(bv ? 1 : 0);
			return true;
		}
	}
	return false;
}

static void lower_stmt_inner(struct ts_cfg_builder *b, struct statement *stmt)
{
	if (!stmt)
		return;

	switch (stmt->type) {
	case STMT_NONE:
	case STMT_CONTEXT:
	case STMT_RANGE:
		return;

	case STMT_COMPOUND: {
		struct statement *s;
		push_cleanup_scope(b, stmt);
		if (stmt->args)
			lower_stmt(b, stmt->args);
		FOR_EACH_PTR(stmt->stmts, s) {
			lower_stmt(b, s);
		} END_FOR_EACH_PTR(s);
		pop_cleanup_scope(b, true);
		return;
	}

	case STMT_DECLARATION:
		lower_decl_list(b, stmt->typedefs);
		lower_decl_list(b, stmt->declaration);
		return;

	case STMT_EXPRESSION:
		lower_expr(b, stmt->expression);
		return;

	case STMT_RETURN:
		if (!b->cur)
			return;
		if (stmt->ret_value)
			lower_expr(b, stmt->ret_value);
		if (!b->cur)
			return;
		if (b->inline_ret_bb) {
			emit_cleanups_down_to(b, b->inline_cleanup_depth);
			if (b->cur) {
				add_edge(b->cur, b->inline_ret_bb);
				b->cur = NULL;
			}
			return;
		}
		add_elem(b->cur, (struct ts_cfg_elem){
			.kind = TS_ELEM_STMT,
			.stmt = stmt,
			.expr = stmt->ret_value,
		});
		/* Post-return cleanups execute AFTER return expression evaluation */
		emit_cleanups_down_to(b, 0);
		if (b->cur) {
			b->cur->exit_pos = stmt->pos;
			add_edge(b->cur, b->cfg->exit);
			b->cur = NULL;
		}
		return;

	case STMT_IF: {
		if (!b->cur) {
			if (!stmt_contains_label_or_case(stmt, 0))
				return;
			struct ts_cfg_block *merge_bb = new_block(b->cfg, (struct position){ 0 });
			struct statement *cur = stmt;

			while (cur) {
				if (cur->if_true) {
					b->cur = NULL;
					lower_stmt(b, cur->if_true);
					if (b->cur) {
						add_edge(b->cur, merge_bb);
						b->cur = NULL;
					}
				}
				if (cur->if_false && cur->if_false->type == STMT_IF) {
					cur = cur->if_false;
				} else {
					if (cur->if_false) {
						b->cur = NULL;
						lower_stmt(b, cur->if_false);
						if (b->cur) {
							add_edge(b->cur, merge_bb);
							b->cur = NULL;
						}
					}
					cur = NULL;
				}
			}
			b->cur = merge_bb->nr_preds > 0 ? merge_bb : NULL;
			return;
		}
		struct ts_cfg_block *merge_bb = new_block(b->cfg, (struct position){ 0 });
		struct statement *cur = stmt;

		while (cur && b->cur) {
			struct ts_cfg_block *then_bb = new_block(b->cfg, cur->if_true ? cur->if_true->pos : cur->pos);
			struct ts_cfg_block *else_bb = cur->if_false
							       ? new_block(b->cfg, cur->if_false->pos)
							       : merge_bb;

			lower_cond_branch(b, cur->if_conditional, cur, NULL, then_bb, else_bb);

			if (then_bb->nr_preds > 0) {
				b->cur = then_bb;
				lower_stmt(b, cur->if_true);
				if (b->cur) {
					add_edge(b->cur, merge_bb);
					b->cur = NULL;
				}
			} else if (cur->if_true && stmt_contains_label_or_case(cur->if_true, 0)) {
				b->cur = NULL;
				lower_stmt(b, cur->if_true);
				if (b->cur) {
					add_edge(b->cur, merge_bb);
					b->cur = NULL;
				}
			}

			if (!cur->if_false)
				break;
			if (else_bb->nr_preds == 0) {
				if (stmt_contains_label_or_case(cur->if_false, 0)) {
					b->cur = NULL;
					lower_stmt(b, cur->if_false);
					if (b->cur) {
						add_edge(b->cur, merge_bb);
						b->cur = NULL;
					}
				}
				break;
			}
			if (cur->if_false->type == STMT_IF) {
				b->cur = else_bb;
				cur = cur->if_false;
				continue;
			}
			b->cur = else_bb;
			lower_stmt(b, cur->if_false);
			if (b->cur) {
				add_edge(b->cur, merge_bb);
				b->cur = NULL;
			}
			break;
		}

		b->cur = merge_bb->nr_preds > 0 ? merge_bb : NULL;
		return;
	}

	case STMT_ITERATOR: {
		if (!b->cur && !stmt_contains_label_or_case(stmt, 0))
			return;
		push_cleanup_scope(b, stmt);

		bool is_do_while = (stmt->iterator_post_condition != NULL);
		struct ts_cfg_block *after_bb = new_block(b->cfg, (struct position){ 0 });

		if (is_do_while) {
			/*
			 * Like Clang, report a lockset mismatch at the start
			 * of a do-while loop at the first statement of the
			 * loop body instead of at the opening brace.
			 */
			struct ts_cfg_block *body_bb = new_block(b->cfg, (struct position){ 0 });
			struct ts_cfg_block *cond_bb = new_block(b->cfg, stmt->iterator_post_condition->pos);

			body_bb->fallback_pos = stmt->iterator_statement ?
				stmt->iterator_statement->pos : stmt->pos;

			push_target(b, stmt->iterator_break, after_bb, false);
			push_target(b, stmt->iterator_continue, cond_bb, true);

			lower_decl_list(b, stmt->iterator_syms);
			lower_stmt(b, stmt->iterator_pre_statement);

			if (b->cur) {
				add_edge(b->cur, body_bb);
				b->cur = NULL;
			}

			b->cur = body_bb;
			lower_stmt(b, stmt->iterator_statement);
			if (b->cur) {
				add_edge(b->cur, cond_bb);
				b->cur = NULL;
			}

			if (cond_bb->nr_preds > 0) {
				b->cur = cond_bb;
				lower_cond_branch(b, stmt->iterator_post_condition, stmt, NULL,
						  body_bb, after_bb);
			}

			pop_target(b);
			pop_target(b);
		} else {
			struct ts_cfg_block *cond_bb = new_block(b->cfg,
				stmt->iterator_pre_condition ? stmt->iterator_pre_condition->pos : stmt->pos);
			struct ts_cfg_block *body_bb = new_block(b->cfg,
				stmt->iterator_statement ? stmt->iterator_statement->pos : stmt->pos);
			/*
			 * Like Clang, let all paths that reach the end of the
			 * body of a loop without increment statement join in
			 * a transition block. A lockset mismatch between
			 * these paths is then reported as "not held on every
			 * path through here" instead of as a loop back edge
			 * mismatch. A continue statement still jumps to the
			 * loop condition.
			 */
			struct ts_cfg_block *inc_bb = stmt->iterator_post_statement
							      ? new_block(b->cfg, stmt->iterator_post_statement->pos)
							      : cond_bb;
			struct ts_cfg_block *latch_bb = inc_bb;

			if (!stmt->iterator_post_statement) {
				latch_bb = new_block(b->cfg, cond_bb->entry_pos);
				latch_bb->loop_latch = true;
			}

			push_target(b, stmt->iterator_break, after_bb, false);
			push_target(b, stmt->iterator_continue, inc_bb, true);

			lower_decl_list(b, stmt->iterator_syms);
			lower_stmt(b, stmt->iterator_pre_statement);

			if (b->cur) {
				add_edge(b->cur, cond_bb);
				b->cur = NULL;
			}

			b->cur = cond_bb;
			if (stmt->iterator_pre_condition) {
				lower_cond_branch(b, stmt->iterator_pre_condition, stmt, NULL,
						  body_bb, after_bb);
			} else {
				add_edge(b->cur, body_bb);
				b->cur = NULL;
			}

			b->cur = body_bb;
			lower_stmt(b, stmt->iterator_statement);
			if (b->cur) {
				add_edge(b->cur, latch_bb);
				b->cur = NULL;
			}

			if (stmt->iterator_post_statement && inc_bb->nr_preds > 0) {
				b->cur = inc_bb;
				lower_stmt(b, stmt->iterator_post_statement);
				if (b->cur) {
					add_edge(b->cur, cond_bb);
					b->cur = NULL;
				}
			} else if (latch_bb != inc_bb && latch_bb->nr_preds > 0) {
				add_edge(latch_bb, cond_bb);
			}

			pop_target(b);
			pop_target(b);
		}

		b->cur = after_bb->nr_preds > 0 ? after_bb : NULL;
		pop_cleanup_scope(b, true);
		return;
	}

	case STMT_SWITCH: {
		if (!b->cur && !stmt_contains_label_or_case(stmt, 0))
			return;
		struct ts_cfg_block *after_bb = new_block(b->cfg, (struct position){ 0 });
		push_target(b, stmt->switch_break, after_bb, false);
		if (b->cur)
			lower_expr(b, stmt->switch_expression);
		if (!b->cur && after_bb->nr_preds == 0 &&
		    !stmt_contains_label_or_case(stmt->switch_statement, 0)) {
			pop_target(b);
			return;
		}

		if (b->cur) {
			struct ts_cfg_block *sw_bb = b->cur;
			sw_bb->term_kind = TS_TERM_SWITCH;
			sw_bb->term_cond = stmt->switch_expression;
			sw_bb->term_stmt = stmt;
			sw_bb->exit_pos = stmt->switch_expression ? stmt->switch_expression->pos : stmt->pos;

			struct ts_int sw_const_val;
			struct ts_domain sw_dom;
			unsigned int sw_promo_bits = 0;
			bool sw_promo_unsigned = false;
			bool has_sw_const = stmt->switch_expression &&
					    eval_switch_const(stmt->switch_expression, &sw_const_val) &&
					    stmt->switch_expression->ctype &&
					    ts_domain_for_type(stmt->switch_expression->ctype, &sw_dom);
			if (has_sw_const) {
				ts_switch_promoted_domain(stmt->switch_expression->ctype,
							  &sw_dom, &sw_promo_bits,
							  &sw_promo_unsigned);
				sw_const_val = ts_int_trunc(sw_const_val, sw_dom.bits,
							    sw_dom.is_unsigned);
				sw_const_val = ts_int_trunc(sw_const_val, sw_promo_bits,
							    sw_promo_unsigned);
			}

			bool has_default = false;
			struct statement *default_cstmt = NULL;
			struct ts_cfg_block *default_bb = NULL;
			bool matched_const_case = false;
			bool all_cases_const = has_sw_const;

			if (stmt->switch_case) {
				struct symbol *csym;
				FOR_EACH_PTR(stmt->switch_case->symbol_list, csym) {
					struct statement *cstmt = csym->stmt;
					if (!cstmt)
						continue;
					struct ts_cfg_block *cbb = get_or_create_case_bb(b, cstmt);
					if (!cstmt->case_expression) {
						has_default = true;
						default_cstmt = cstmt;
						default_bb = cbb;
						if (!has_sw_const)
							add_edge_ex(sw_bb, cbb, cstmt);
						continue;
					}
					if (has_sw_const) {
						struct ts_int lo, hi;
						if (!ts_eval_runtime_const(cstmt->case_expression, &lo)) {
							all_cases_const = false;
							continue;
						}
						lo = ts_int_trunc(lo, sw_promo_bits, sw_promo_unsigned);
						if (cstmt->case_to) {
							if (!ts_eval_runtime_const(cstmt->case_to, &hi)) {
								all_cases_const = false;
								continue;
							}
							hi = ts_int_trunc(hi, sw_promo_bits, sw_promo_unsigned);
							if (ts_int_cmp(sw_const_val, lo) >= 0 &&
							    ts_int_cmp(sw_const_val, hi) <= 0) {
								add_edge_ex(sw_bb, cbb, cstmt);
								matched_const_case = true;
							}
						} else if (ts_int_eq(sw_const_val, lo)) {
							add_edge_ex(sw_bb, cbb, cstmt);
							matched_const_case = true;
						}
					} else {
						add_edge_ex(sw_bb, cbb, cstmt);
					}
				} END_FOR_EACH_PTR(csym);
			}
			if (has_sw_const && !all_cases_const) {
				/* Fallback: some case expression wasn't constant; add all edges */
				struct symbol *csym;
				FOR_EACH_PTR(stmt->switch_case->symbol_list, csym) {
					struct statement *cstmt = csym->stmt;
					if (!cstmt)
						continue;
					struct ts_cfg_block *cbb = get_or_create_case_bb(b, cstmt);
					if (!block_has_succ(sw_bb, cbb))
						add_edge_ex(sw_bb, cbb, cstmt);
				} END_FOR_EACH_PTR(csym);
				if (!has_default)
					add_edge_ex(sw_bb, after_bb, NULL);
			} else if (has_sw_const) {
				if (!matched_const_case) {
					if (default_bb)
						add_edge_ex(sw_bb, default_bb, default_cstmt);
					else
						add_edge_ex(sw_bb, after_bb, NULL);
				}
			} else if (!has_default) {
				add_edge_ex(sw_bb, after_bb, NULL);
			}
		}

		b->cur = NULL;
		lower_stmt(b, stmt->switch_statement);
		if (b->cur) {
			add_edge(b->cur, after_bb);
			b->cur = NULL;
		}
		pop_target(b);

		b->cur = after_bb->nr_preds > 0 ? after_bb : NULL;
		return;
	}

	case STMT_CASE:
	case STMT_LABEL: {
		while (stmt && (stmt->type == STMT_CASE || stmt->type == STMT_LABEL)) {
			if (stmt->type == STMT_CASE) {
				struct ts_cfg_block *cbb = get_or_create_case_bb(b, stmt);
				if (b->cur) {
					add_edge(b->cur, cbb);
					b->cur = NULL;
				}
				b->cur = cbb;
				stmt = stmt->case_statement;
			} else {
				struct ts_label_info *li = get_or_create_label(b, stmt->label_identifier);
				set_label_scope(li, b->scope_stack, b->scope_cleanup_counts, b->cur_depth);
				if (b->cur) {
					add_edge(b->cur, li->bb);
					b->cur = NULL;
				}
				b->cur = li->bb;
				/*
				 * Like Clang, report a lockset mismatch at a
				 * label at the first statement that follows
				 * the label instead of at the label itself.
				 */
				if (li->bb->nr_elems == 0 && !li->bb->term_cond &&
				    !li->bb->term_stmt && !li->bb->entry_pos.line &&
				    !li->bb->fallback_pos.line)
					li->bb->fallback_pos = stmt->pos;
				stmt = stmt->label_statement;
			}
		}
		if (stmt)
			lower_stmt(b, stmt);
		return;
	}

	case STMT_GOTO: {
		if (!b->cur)
			return;
		if (!stmt->goto_label) {
			/* Computed goto */
			lower_expr(b, stmt->goto_expression);
			if (!b->cur)
				return;
			struct expression *ge = stmt->goto_expression;
			while (ge && ((ge->type == EXPR_PREOP && ge->op == '(') ||
				      ge->type == EXPR_IMPLIED_CAST ||
				      ge->type == EXPR_CAST || ge->type == EXPR_FORCE_CAST)) {
				ge = (ge->type == EXPR_PREOP) ? ge->unop : ge->cast_expression;
			}
			if (ge && ge->type == EXPR_LABEL && ge->label_symbol) {
				struct ts_label_info *li = get_or_create_label(b, ge->label_symbol);
				b->cur->term_kind = TS_TERM_GOTO;
				b->cur->term_stmt = stmt;
				b->cur->exit_pos = stmt->pos;
				add_edge(b->cur, li->bb);
				b->cur = NULL;
				return;
			}
			b->cur->term_kind = TS_TERM_INDIRECT_GOTO;
			b->cur->term_stmt = stmt;
			b->cur->exit_pos = stmt->pos;
			{
				struct symbol *lbl;
				unsigned int ntargets = symbol_list_size(stmt->target_list);
				unsigned int seen_cap = 0;
				struct ts_cfg_block **seen = NULL;
				if (ntargets > 8) {
					seen_cap = 16;
					while (seen_cap < ntargets * 2)
						seen_cap *= 2;
					seen = ts_xcalloc(seen_cap, sizeof(*seen));
				}
				FOR_EACH_PTR(stmt->target_list, lbl) {
					struct ts_label_info *li = get_or_create_label(b, lbl);
					if (seen) {
						size_t mask = seen_cap - 1;
						size_t h = ptr_hash(li->bb) & mask;
						bool dup = false;
						while (seen[h]) {
							if (seen[h] == li->bb) {
								dup = true;
								break;
							}
							h = (h + 1) & mask;
						}
						if (dup)
							continue;
						seen[h] = li->bb;
						add_edge(b->cur, li->bb);
					} else if (!block_has_succ(b->cur, li->bb)) {
						add_edge(b->cur, li->bb);
					}
				} END_FOR_EACH_PTR(lbl);
				free(seen);
			}
			b->cur = NULL;
			return;
		}
		struct ts_target_frame *tf = find_target(b, stmt->goto_label);
		if (tf) {
			emit_cleanups_down_to(b, tf->scope_depth);
			if (b->cur) {
				b->cur->term_kind = tf->is_continue ? TS_TERM_CONTINUE : TS_TERM_GOTO;
				b->cur->term_stmt = stmt;
				b->cur->exit_pos = stmt->pos;
				add_edge(b->cur, tf->bb);
				b->cur = NULL;
			}
			return;
		}
		struct ts_label_info *li = get_or_create_label(b, stmt->goto_label);
		unsigned int lca_depth = label_lca_depth(b, li);
		unsigned int lca_keep = label_lca_keep_cleanups(li, lca_depth);
		if (has_cleanups_for_target(b, lca_depth, lca_keep))
			emit_cleanups_down_to_ex(b, lca_depth, lca_keep);
		if (b->cur) {
			b->cur->term_kind = TS_TERM_GOTO;
			b->cur->term_stmt = stmt;
			b->cur->exit_pos = stmt->pos;
			add_edge(b->cur, li->bb);
			b->cur = NULL;
		}
		return;
	}

	case STMT_ASM: {
		if (!b->cur)
			return;
		struct asm_operand *op;
		FOR_EACH_PTR(stmt->asm_inputs, op) {
			lower_expr(b, op->expr);
		} END_FOR_EACH_PTR(op);
		FOR_EACH_PTR(stmt->asm_outputs, op) {
			lower_expr(b, op->expr);
		} END_FOR_EACH_PTR(op);
		if (b->cur) {
			struct ts_cfg_block *asm_bb = b->cur;
			add_elem(asm_bb, (struct ts_cfg_elem){ .kind = TS_ELEM_STMT, .stmt = stmt });
			if (stmt->asm_labels) {
				struct ts_cfg_block *fall = new_block(b->cfg, stmt->pos);
				add_edge(asm_bb, fall);
				struct symbol *lbl;
				FOR_EACH_PTR(stmt->asm_labels, lbl) {
					struct ts_label_info *li = get_or_create_label(b, lbl);
					if (!block_has_succ(asm_bb, li->bb))
						add_edge(asm_bb, li->bb);
				} END_FOR_EACH_PTR(lbl);
				b->cur = fall;
			}
		}
		return;
	}
	}
}

/* ========================================================================
 * Reverse Post-Order (RPO) computation
 * ======================================================================== */

static void compute_rpo(struct ts_cfg *cfg)
{
	unsigned int n = cfg->nr_blocks;
	bool *visited = ts_xcalloc(n, sizeof(bool));
	struct ts_cfg_block **post = ts_xmalloc(n * sizeof(*post));
	unsigned int nr_post = 0;

	/* Iterative DFS so deep CFGs never overflow the C stack.
	 * Visit successors in reverse order so succs[0] (loop body / true
	 * branch) appears before succs[1] (loop exit / false branch) in RPO.
	 */
	struct {
		struct ts_cfg_block *bb;
		int next_succ;
	} *stack = ts_xmalloc((n + 1) * sizeof(*stack));
	unsigned int sp = 0;

	visited[cfg->entry->id] = true;
	stack[sp].bb = cfg->entry;
	stack[sp].next_succ = (int)cfg->entry->nr_succs - 1;
	sp++;

	while (sp > 0) {
		struct ts_cfg_block *bb = stack[sp - 1].bb;
		int idx = stack[sp - 1].next_succ;
		bool pushed = false;

		while (idx >= 0) {
			struct ts_cfg_block *succ = bb->succs[idx--];
			if (succ && !visited[succ->id]) {
				stack[sp - 1].next_succ = idx;
				visited[succ->id] = true;
				stack[sp].bb = succ;
				stack[sp].next_succ = (int)succ->nr_succs - 1;
				sp++;
				pushed = true;
				break;
			}
		}
		if (!pushed) {
			sp--;
			post[nr_post++] = bb;
		}
	}

	cfg->rpo = ts_xmalloc(nr_post * sizeof(*cfg->rpo));
	cfg->nr_rpo = nr_post;
	cfg->rpo_idx = ts_xmalloc(n * sizeof(*cfg->rpo_idx));
	for (unsigned int i = 0; i < n; i++)
		cfg->rpo_idx[i] = UINT_MAX;

	for (unsigned int i = 0; i < nr_post; i++) {
		struct ts_cfg_block *bb = post[nr_post - 1 - i];
		cfg->rpo[i] = bb;
		cfg->rpo_idx[bb->id] = i;
	}

	free(stack);
	free(post);
	free(visited);
}

static void populate_block_locations(struct ts_cfg *cfg, struct symbol *fn_sym)
{
	for (unsigned int i = 0; i < cfg->nr_rpo; i++) {
		struct ts_cfg_block *bb = cfg->rpo[i];
		for (unsigned int j = 0; j < bb->nr_elems; j++) {
			struct position p = { 0 };
			if (bb->elems[j].expr)
				p = bb->elems[j].expr->pos;
			else if (bb->elems[j].stmt)
				p = bb->elems[j].stmt->pos;
			else if (bb->elems[j].decl)
				p = bb->elems[j].decl->pos;
			if (p.line) {
				if (!bb->entry_pos.line)
					bb->entry_pos = p;
				bb->exit_pos = p;
			}
		}
		if (!bb->entry_pos.line && bb->term_cond)
			bb->entry_pos = bb->term_cond->pos;
		if (!bb->entry_pos.line && bb->term_stmt)
			bb->entry_pos = bb->term_stmt->pos;
		if (!bb->entry_pos.line)
			bb->entry_pos = bb->fallback_pos;
		if (!bb->exit_pos.line)
			bb->exit_pos = bb->entry_pos;
	}
	/* Propagate entry/exit locations to empty blocks from successors/predecessors */
	for (int i = (int)cfg->nr_rpo - 1; i >= 0; i--) {
		struct ts_cfg_block *bb = cfg->rpo[i];
		if (!bb->entry_pos.line) {
			for (unsigned int s = 0; s < bb->nr_succs; s++) {
				if (bb->succs[s] && bb->succs[s]->entry_pos.line) {
					bb->entry_pos = bb->succs[s]->entry_pos;
					break;
				}
			}
		}
	}
	for (unsigned int i = 0; i < cfg->nr_rpo; i++) {
		struct ts_cfg_block *bb = cfg->rpo[i];
		if (!bb->entry_pos.line) {
			for (unsigned int p = 0; p < bb->nr_preds; p++) {
				if (bb->preds[p] && bb->preds[p]->exit_pos.line) {
					bb->entry_pos = bb->preds[p]->exit_pos;
					break;
				}
			}
		}
		if (!bb->exit_pos.line)
			bb->exit_pos = bb->entry_pos;
	}
	if (!cfg->exit->exit_pos.line)
		cfg->exit->exit_pos = fn_sym->endpos.line ? fn_sym->endpos : fn_sym->pos;
	if (!cfg->exit->entry_pos.line)
		cfg->exit->entry_pos = cfg->exit->exit_pos;
}

static bool is_empty_forwarding_block(const struct ts_cfg *cfg,
				      const struct ts_cfg_block *bb)
{
	if (!bb || bb == cfg->entry || bb == cfg->exit)
		return false;
	if (bb->nr_elems != 0 || bb->term_kind != TS_TERM_NONE || bb->never_returns)
		return false;
	if (bb->loop_latch)
		return false;
	if (bb->nr_succs != 1 || !bb->succs[0] || bb->succs[0] == bb ||
	    bb->succs[0] == cfg->exit)
		return false;
	return true;
}

static void collapse_empty_blocks(struct ts_cfg *cfg)
{
	unsigned int n = cfg->nr_blocks;
	if (n == 0)
		return;

	uint8_t *state = ts_xcalloc(n, sizeof(*state));
	struct ts_cfg_block **targets = ts_xcalloc(n, sizeof(*targets));
	unsigned int *chain = ts_xmalloc(n * sizeof(*chain));

	for (unsigned int i = 0; i < n; i++) {
		if (state[i] != 0)
			continue;
		struct ts_cfg_block *cur = cfg->blocks[i];
		if (!is_empty_forwarding_block(cfg, cur)) {
			state[i] = 2;
			continue;
		}

		unsigned int len = 0;
		struct ts_cfg_block *res = NULL;
		while (is_empty_forwarding_block(cfg, cur)) {
			unsigned int id = cur->id;
			if (state[id] == 2) {
				res = targets[id];
				break;
			}
			if (state[id] == 1) {
				res = NULL; /* pure empty cycle */
				break;
			}
			state[id] = 1;
			chain[len++] = id;
			cur = cur->succs[0];
		}
		if (!res && !is_empty_forwarding_block(cfg, cur))
			res = cur;

		for (unsigned int k = 0; k < len; k++) {
			targets[chain[k]] = res;
			state[chain[k]] = 2;
		}
	}

	unsigned int *seen = NULL;
	unsigned int gen = 0;

	for (unsigned int i = 0; i < n; i++) {
		struct ts_cfg_block *pred = cfg->blocks[i];
		if (pred->nr_succs > 8) {
			if (!seen)
				seen = ts_xcalloc(n, sizeof(*seen));
			if (++gen == 0) {
				memset(seen, 0, n * sizeof(*seen));
				gen = 1;
			}
			for (unsigned int si = 0; si < pred->nr_succs; si++) {
				if (pred->succs[si])
					seen[pred->succs[si]->id] = gen;
			}
			for (unsigned int si = 0; si < pred->nr_succs; si++) {
				struct ts_cfg_block *s = pred->succs[si];
				if (!s)
					continue;
				struct ts_cfg_block *t = targets[s->id];
				if (!t || t == pred || seen[t->id] == gen)
					continue;
				pred->succs[si] = t;
				seen[t->id] = gen;
			}
		} else {
			for (unsigned int si = 0; si < pred->nr_succs; si++) {
				struct ts_cfg_block *s = pred->succs[si];
				if (!s)
					continue;
				struct ts_cfg_block *t = targets[s->id];
				if (!t || t == pred || block_has_succ(pred, t))
					continue;
				pred->succs[si] = t;
			}
		}
	}

	free(seen);
	free(chain);
	free(targets);
	free(state);
}

static void rebuild_preds_from_rpo(struct ts_cfg *cfg)
{
	for (unsigned int i = 0; i < cfg->nr_blocks; i++)
		cfg->blocks[i]->nr_preds = 0;

	for (unsigned int i = 0; i < cfg->nr_rpo; i++) {
		struct ts_cfg_block *pred = cfg->rpo[i];
		for (unsigned int si = 0; si < pred->nr_succs; si++) {
			struct ts_cfg_block *succ = pred->succs[si];
			if (!succ)
				continue;
			if (succ->nr_preds == succ->cap_preds) {
				succ->cap_preds = succ->cap_preds ? succ->cap_preds * 2 : 2;
				succ->preds = ts_xrealloc(succ->preds,
						      succ->cap_preds * sizeof(*succ->preds));
			}
			succ->preds[succ->nr_preds++] = pred;
		}
	}
}

struct ts_cfg *ts_cfg_build(struct symbol *fn_sym, struct statement *body)
{
	struct ts_cfg *cfg = ts_xcalloc(1, sizeof(*cfg));
	struct ts_cfg_builder b = { .cfg = cfg };
	struct symbol *fn_t = (fn_sym && fn_sym->ctype.base_type && fn_sym->ctype.base_type->type == SYM_FN) ? fn_sym->ctype.base_type : NULL;

	cfg->fn_sym = fn_sym;
	cfg->entry = new_block(cfg, fn_sym->pos);
	cfg->exit = new_block(cfg, fn_sym->endpos.line ? fn_sym->endpos : fn_sym->pos);

	if (fn_t && fn_t->arguments) {
		struct symbol *param;
		FOR_EACH_PTR(fn_t->arguments, param) {
			if (param)
				build_pmap_vla_exprs(cfg, param, body, true, false, 0);
		} END_FOR_EACH_PTR(param);
	}
	build_pmap_stmt(cfg, body, NULL, false, false, 0);
	if (fn_t && fn_t->arguments) {
		struct symbol *param;
		FOR_EACH_PTR(fn_t->arguments, param) {
			if (param)
				prescan_vla_exprs(&b, param, body);
		} END_FOR_EACH_PTR(param);
	}
	prescan_labels(&b, body);

	b.cur = new_block(cfg, body->pos);
	add_edge(cfg->entry, b.cur);

	if (fn_t && fn_t->arguments) {
		struct symbol *param;
		FOR_EACH_PTR(fn_t->arguments, param) {
			if (param && b.cur)
				lower_vla_exprs(&b, param);
		} END_FOR_EACH_PTR(param);
	}
	lower_stmt(&b, body);
	if (b.cur) {
		b.cur->exit_pos = fn_sym->endpos.line ? fn_sym->endpos : fn_sym->pos;
		add_edge(b.cur, cfg->exit);
		b.cur = NULL;
	}

	while (b.cleanups)
		pop_cleanup_scope(&b, false);
	while (b.targets)
		pop_target(&b);
	for (unsigned int i = 0; i < b.nr_labels; i++) {
		free(b.labels[i].scope_chain);
		free(b.labels[i].scope_cleanup_counts);
	}
	free(b.labels);
	free(b.label_ht);
	free(b.cases);
	free(b.case_ht);
	free(b.scope_stack);
	free(b.scope_cleanup_counts);
	free(b.lowered_vlas);
	free(b.prescanned_vlas);

	collapse_empty_blocks(cfg);
	compute_rpo(cfg);
	rebuild_preds_from_rpo(cfg);
	populate_block_locations(cfg, fn_sym);
	return cfg;
}

void ts_cfg_free(struct ts_cfg *cfg)
{
	if (!cfg)
		return;
	for (unsigned int i = 0; i < cfg->nr_blocks; i++) {
		free(cfg->blocks[i]->elems);
		free(cfg->blocks[i]->succs);
		free(cfg->blocks[i]->switch_cases);
		free(cfg->blocks[i]->preds);
		free(cfg->blocks[i]);
	}
	free(cfg->blocks);
	free(cfg->rpo);
	free(cfg->rpo_idx);
	free(cfg->pmap);
	free(cfg->vscopes);
	free(cfg->uneval);
	free(cfg->logical_terms);
	free(cfg);
}
