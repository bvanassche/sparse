// SPDX-License-Identifier: MIT
/*
 * Value/range evaluation, condition constraint propagation, inline helper
 * expansion, escape/modification scanning, and caller-side trylock condition
 * and pending-range analysis for C thread-safety analysis.
 */

#include <stdlib.h>
#include <string.h>

#include "evaluate.h"
#include "expression.h"
#include "lib.h"
#include "options.h"
#include "parse.h"
#include "symbol.h"
#include "target.h"
#include "thread-safety-internal.h"

/* ========================================================================
 * Type & operator helpers
 * ======================================================================== */

static size_t ts_ptr_hash(const void *p)
{
	uint64_t x = (uint64_t)(uintptr_t)p;
	x ^= x >> 33;
	x *= 0xff51afd7ed558ccdULL;
	x ^= x >> 33;
	x *= 0xc4ceb9fe1a85ec53ULL;
	x ^= x >> 33;
	return (size_t)x;
}

static struct symbol *scalar_int_type_for(struct symbol *t)
{
	if (is_ptr_sym(t))
		return size_t_ctype;
	return t;
}

static bool is_nullptr_sym(struct symbol *t)
{
	return unwrap_node(t) == &nullptr_ctype;
}

static bool is_null_ptr_const(struct expression *e)
{
	if (ts_is_null_pointer_const_expr(e))
		return true;
	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if ((e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
		     e->type == EXPR_IMPLIED_CAST) &&
		    (is_ptr_sym(e->ctype) || is_nullptr_sym(e->ctype))) {
			e = e->cast_expression;
			continue;
		}
		break;
	}
	if (!e)
		return false;
	if (e->type == EXPR_VALUE && is_nullptr_sym(e->ctype))
		return true;
	return ts_is_null_pointer_const_expr(e);
}

static struct ts_range_set
convert_arg_range_to_param(const struct ts_range_set *src, struct symbol *param_type,
			   const struct ts_domain *pdom)
{
	if (is_bool_sym(param_type))
		return ts_rs_bool_set(pdom, ts_rs_may_be_zero(src),
				      ts_rs_may_be_nonzero(src));
	struct symbol *dst_int = scalar_int_type_for(param_type);
	struct ts_range_set mapped = ts_rs_cast(src, dst_int);
	struct ts_range_set res = ts_rs_reproject(&mapped, pdom);
	ts_rs_free(&mapped);
	return res;
}

static bool param_conversion_is_injective(struct symbol *arg_type,
					  const struct ts_domain *adom,
					  struct symbol *param_type,
					  const struct ts_domain *pdom)
{
	if (is_bool_sym(param_type))
		return is_bool_sym(arg_type) ||
		       (ts_int_cmp(adom->lo, ts_int_from_u64(0)) >= 0 &&
			ts_int_cmp(adom->hi, ts_int_from_u64(1)) <= 0);
	return ts_int_cmp(pdom->lo, adom->lo) <= 0 &&
	       ts_int_cmp(pdom->hi, adom->hi) >= 0;
}

static bool map_param_range_back(const struct ts_range_set *pr, struct symbol *pvd,
				 const struct ts_domain *pdom, struct symbol *arg_type,
				 const struct ts_domain *adom, struct ts_range_set *out)
{
	if (param_conversion_is_injective(arg_type, adom, pvd, pdom)) {
		*out = ts_rs_reproject(pr, adom);
		return true;
	}
	if (is_bool_sym(pvd)) {
		bool may0 = ts_rs_may_be_zero(pr);
		bool maynz = ts_rs_may_be_nonzero(pr);
		if (!may0 && !maynz)
			ts_rs_init(out);
		else if (may0 && !maynz)
			*out = ts_rs_truth(adom, false);
		else if (!may0 && maynz)
			*out = ts_rs_truth(adom, true);
		else
			*out = ts_rs_full(adom);
		return true;
	}
	return false;
}

static int reverse_cmp_op(int op)
{
	switch (op) {
	case '<': return '>';
	case '>': return '<';
	case SPECIAL_LTE: return SPECIAL_GTE;
	case SPECIAL_GTE: return SPECIAL_LTE;
	case SPECIAL_UNSIGNED_LT: return SPECIAL_UNSIGNED_GT;
	case SPECIAL_UNSIGNED_GT: return SPECIAL_UNSIGNED_LT;
	case SPECIAL_UNSIGNED_LTE: return SPECIAL_UNSIGNED_GTE;
	case SPECIAL_UNSIGNED_GTE: return SPECIAL_UNSIGNED_LTE;
	case SPECIAL_EQUAL: return SPECIAL_EQUAL;
	case SPECIAL_NOTEQUAL: return SPECIAL_NOTEQUAL;
	default: return op;
	}
}

static int negate_cmp_op(int op)
{
	switch (op) {
	case '<': return SPECIAL_GTE;
	case '>': return SPECIAL_LTE;
	case SPECIAL_LTE: return '>';
	case SPECIAL_GTE: return '<';
	case SPECIAL_UNSIGNED_LT: return SPECIAL_UNSIGNED_GTE;
	case SPECIAL_UNSIGNED_GT: return SPECIAL_UNSIGNED_LTE;
	case SPECIAL_UNSIGNED_LTE: return SPECIAL_UNSIGNED_GT;
	case SPECIAL_UNSIGNED_GTE: return SPECIAL_UNSIGNED_LT;
	case SPECIAL_EQUAL: return SPECIAL_NOTEQUAL;
	case SPECIAL_NOTEQUAL: return SPECIAL_EQUAL;
	default: return op;
	}
}

static bool is_cmp_op(struct expression *e)
{
	return e && e->type == EXPR_COMPARE;
}

static bool is_eq_op(struct expression *e)
{
	return e && e->type == EXPR_COMPARE &&
	       (e->op == SPECIAL_EQUAL || e->op == SPECIAL_NOTEQUAL);
}

static bool is_logical_op(struct expression *e)
{
	return e && e->type == EXPR_LOGICAL &&
	       (e->op == SPECIAL_LOGICAL_AND || e->op == SPECIAL_LOGICAL_OR);
}

/* ========================================================================
 * Cast Classification & Range Mapping
 * ======================================================================== */

bool ts_is_value_preserving_cast(struct expression *cast)
{
	if (!cast || (cast->type != EXPR_CAST && cast->type != EXPR_FORCE_CAST &&
		      cast->type != EXPR_IMPLIED_CAST) || !cast->cast_expression)
		return false;

	struct symbol *src_t = cast->cast_expression->ctype;
	struct symbol *dst_t = cast->ctype;
	if (!src_t || !dst_t)
		return false;

	if (unwrap_node(src_t) == unwrap_node(dst_t))
		return true;
	if (is_ptr_sym(src_t) && is_ptr_sym(dst_t))
		return true;

	struct ts_domain sdom, ddom;
	if (is_ptr_sym(src_t) && is_int_or_enum_sym(dst_t) && !is_bool_sym(dst_t)) {
		if (!ts_domain_for_type(dst_t, &ddom))
			return false;
		return ddom.is_unsigned && ddom.bits >= (unsigned int)bits_in_pointer;
	}
	if (is_ptr_sym(dst_t) && is_int_or_enum_sym(src_t) && !is_bool_sym(src_t)) {
		if (!ts_domain_for_type(src_t, &sdom))
			return false;
		return sdom.is_unsigned && sdom.bits <= (unsigned int)bits_in_pointer;
	}
	if (is_int_or_enum_sym(src_t) && is_int_or_enum_sym(dst_t) && !is_bool_sym(dst_t)) {
		if (!ts_domain_for_type(src_t, &sdom) || !ts_domain_for_type(dst_t, &ddom))
			return false;
		if (ddom.bits < sdom.bits)
			return false;
		return sdom.is_unsigned == ddom.is_unsigned ||
		       (sdom.is_unsigned && ddom.bits > sdom.bits);
	}
	return false;
}

bool ts_is_bijective_reinterpret_cast(struct expression *cast)
{
	if (!cast || (cast->type != EXPR_CAST && cast->type != EXPR_FORCE_CAST &&
		      cast->type != EXPR_IMPLIED_CAST) || !cast->cast_expression)
		return false;

	struct symbol *src_t = cast->cast_expression->ctype;
	struct symbol *dst_t = cast->ctype;
	if (!src_t || !dst_t || is_bool_sym(src_t) || is_bool_sym(dst_t))
		return false;

	struct ts_domain sdom, ddom;
	if (!ts_domain_for_scalar(src_t, &sdom) || !ts_domain_for_scalar(dst_t, &ddom))
		return false;
	if (sdom.bits != ddom.bits)
		return false;
	if (is_ptr_sym(src_t) && is_int_or_enum_sym(dst_t))
		return !ddom.is_unsigned;
	if (is_int_or_enum_sym(src_t) && is_ptr_sym(dst_t))
		return !sdom.is_unsigned;
	if (is_int_or_enum_sym(src_t) && is_int_or_enum_sym(dst_t))
		return sdom.is_unsigned != ddom.is_unsigned;
	return false;
}

bool ts_is_range_mappable_cast(struct expression *cast)
{
	if (!cast || (cast->type != EXPR_CAST && cast->type != EXPR_FORCE_CAST &&
		      cast->type != EXPR_IMPLIED_CAST) || !cast->cast_expression)
		return false;
	struct ts_domain sdom, ddom;
	return ts_domain_for_scalar(cast->cast_expression->ctype, &sdom) &&
	       ts_domain_for_scalar(cast->ctype, &ddom);
}

struct ts_range_set ts_apply_cast_range(struct expression *cast, const struct ts_range_set *src,
					const struct ts_domain *dst_dom)
{
	if (is_bool_sym(cast->ctype))
		return ts_rs_bool_set(dst_dom, ts_rs_may_be_zero(src), ts_rs_may_be_nonzero(src));
	struct symbol *dst_int = scalar_int_type_for(cast->ctype);
	struct ts_range_set mapped = ts_rs_cast(src, dst_int);
	struct ts_range_set res = ts_rs_reproject(&mapped, dst_dom);
	ts_rs_free(&mapped);
	return res;
}

struct ts_range_set ts_map_backward_bijective(const struct ts_range_set *set,
					      struct expression **casts, unsigned int nr_casts,
					      const struct ts_domain *var_dom)
{
	struct ts_range_set cur = ts_rs_clone(set);
	/* Apply inverse of each bijective cast from outermost (0) to innermost (nr_casts - 1) */
	for (unsigned int i = 0; i < nr_casts; i++) {
		struct expression *c = casts[i];
		struct ts_domain dst_dom;
		if (!ts_domain_for_scalar(c->ctype, &dst_dom)) {
			ts_rs_free(&cur);
			return cur;
		}
		struct ts_range_set proj = ts_rs_reproject(&cur, &dst_dom);
		ts_rs_free(&cur);
		struct symbol *src_int = scalar_int_type_for(c->cast_expression->ctype);
		cur = ts_rs_cast(&proj, src_int);
		ts_rs_free(&proj);
	}
	struct ts_range_set res = ts_rs_reproject(&cur, var_dom);
	ts_rs_free(&cur);
	return res;
}

/* ========================================================================
 * Escape & Modification Scanner (C subset of TrylockVarScanner)
 * ======================================================================== */

static void sym_vec_add_uniq(struct symbol ***vec, unsigned int *nr, struct symbol *s)
{
	s = ts_canonical_sym(s);
	if (!s)
		return;
	for (unsigned int i = 0; i < *nr; i++) {
		if ((*vec)[i] == s)
			return;
	}
	*vec = ts_pow2_grow_buf(*vec, *nr, sizeof(**vec));
	(*vec)[(*nr)++] = s;
}

static bool sym_vec_has(struct symbol **vec, unsigned int nr, struct symbol *s)
{
	if (!vec || !nr)
		return false;
	s = ts_canonical_sym(s);
	for (unsigned int i = 0; i < nr; i++) {
		if (vec[i] == s)
			return true;
	}
	return false;
}

static void collect_mod_lval_rec(struct expression *e, struct symbol ***out,
				 unsigned int *nr_out, int depth);

static bool collect_addrof_rec(struct expression *e, struct symbol ***out,
			       unsigned int *nr_out, int depth)
{
	if (!e || depth > 32)
		return false;
	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if ((e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
		     e->type == EXPR_IMPLIED_CAST) && e->cast_expression &&
		    is_ptr_sym(e->ctype) && is_ptr_sym(e->cast_expression->ctype)) {
			e = e->cast_expression;
			continue;
		}
		if (e->type == EXPR_COMMA) {
			e = e->right;
			continue;
		}
		break;
	}
	if (!e)
		return false;
	if (e->type == EXPR_CONDITIONAL || e->type == EXPR_SELECT) {
		bool t = collect_addrof_rec(e->cond_true ? e->cond_true : e->conditional,
					    out, nr_out, depth + 1);
		bool f = collect_addrof_rec(e->cond_false, out, nr_out, depth + 1);
		return t || f;
	}
	if (e->ts_is_addrof && expr_ts_orig_base(e)) {
		collect_mod_lval_rec(expr_ts_orig_base(e), out, nr_out, depth + 1);
		return true;
	}
	if (e->type == EXPR_PREOP && e->op == '&') {
		collect_mod_lval_rec(e->unop, out, nr_out, depth + 1);
		return true;
	}
	return false;
}

static void collect_mod_lval_rec(struct expression *e, struct symbol ***out,
				 unsigned int *nr_out, int depth)
{
	if (!e || depth > 32)
		return;
	e = ts_strip_noop_wrappers(e);
	if (!e)
		return;
	struct symbol *sym = NULL;
	if (ts_unwrap_direct_lval_sym(e, &sym)) {
		if (ts_is_local_var(sym))
			sym_vec_add_uniq(out, nr_out, sym);
		return;
	}
	if (e->type == EXPR_COMMA) {
		collect_mod_lval_rec(e->right, out, nr_out, depth + 1);
		return;
	}
	if (e->type == EXPR_ASSIGNMENT) {
		collect_mod_lval_rec(e->left, out, nr_out, depth + 1);
		return;
	}
	if (e->type == EXPR_PREOP &&
	    (e->op == SPECIAL_INCREMENT || e->op == SPECIAL_DECREMENT)) {
		collect_mod_lval_rec(e->unop, out, nr_out, depth + 1);
		return;
	}
	if (e->type == EXPR_PREOP && e->op == '*' && !e->ts_is_lval_deref &&
	    !e->ts_is_member_deref && !e->ts_is_subscript) {
		collect_addrof_rec(e->unop, out, nr_out, depth + 1);
		return;
	}
	if (e->type == EXPR_CONDITIONAL || e->type == EXPR_SELECT) {
		collect_mod_lval_rec(e->cond_true ? e->cond_true : e->conditional,
				     out, nr_out, depth + 1);
		collect_mod_lval_rec(e->cond_false, out, nr_out, depth + 1);
		return;
	}
}

void ts_collect_mod_lval_vars(struct expression *lv, struct symbol ***out, unsigned int *nr_out)
{
	collect_mod_lval_rec(lv, out, nr_out, 0);
}

void ts_collect_addrof_vars(struct expression *e, struct symbol ***out, unsigned int *nr_out,
			    bool *found_addrof)
{
	bool f = collect_addrof_rec(e, out, nr_out, 0);
	if (found_addrof)
		*found_addrof = f;
}

bool ts_call_result_cannot_alias_args(struct expression *call)
{
	if (!call || !call->ctype)
		return false;
	struct symbol *t = unwrap_node(call->ctype);
	if (!t)
		return false;
	if (t == &void_ctype)
		return true;
	if (is_float_type(t))
		return bits_in_pointer > 0 && t->bit_size > 0 &&
		       (unsigned int)t->bit_size < (unsigned int)bits_in_pointer;
	if (is_int_or_enum_sym(t)) {
		struct ts_domain dom;
		return ts_domain_for_scalar(call->ctype, &dom) &&
		       dom.bits < (unsigned int)bits_in_pointer;
	}
	return false;
}

struct ts_var_scan_ctx {
	struct symbol **escaped;
	unsigned int nr_escaped;
	struct symbol **mod;
	unsigned int nr_mod;
	struct expression **safe_addrofs;
	unsigned int nr_safe_addrofs;
	int depth;
	bool depth_exceeded;
	bool no_const_addrof;
};

struct ts_ptr_set {
	const void **slots;
	size_t nr;
	size_t cap;
};

static bool ptr_set_insert(struct ts_ptr_set *s, const void *p)
{
	if (!p)
		return false;
	if (s->nr * 2 >= s->cap) {
		size_t ncap = s->cap ? s->cap * 2 : 64;
		const void **nt = ts_xcalloc(ncap, sizeof(*nt));

		for (size_t i = 0; i < s->cap; i++) {
			if (!s->slots[i])
				continue;
			size_t h = ts_ptr_hash(s->slots[i]) & (ncap - 1);
			while (nt[h])
				h = (h + 1) & (ncap - 1);
			nt[h] = s->slots[i];
		}
		free(s->slots);
		s->slots = nt;
		s->cap = ncap;
	}
	size_t mask = s->cap - 1;
	size_t h = ts_ptr_hash(p) & mask;
	while (s->slots[h]) {
		if (s->slots[h] == p)
			return false;
		h = (h + 1) & mask;
	}
	s->slots[h] = p;
	s->nr++;
	return true;
}

/*
 * @seen: records already visited. A record is only revisited when it did not
 * yield a pointer before (or is still being walked), so it can be skipped.
 * Without this, a record type that is shared by several members is walked
 * once per path that leads to it.
 */
static bool param_can_receive_ptr(struct symbol *t, int depth, struct ts_ptr_set *seen)
{
	if (!t || depth > 16)
		return true;
	t = unwrap_node(t);
	if (!t)
		return true;
	if (t->type == SYM_PTR) {
		if (!is_const_pointee_sym(t))
			return true;
		struct symbol *base = unwrap_node(t->ctype.base_type);
		if (!base || base == &void_ctype)
			return true;
		if (base->type == SYM_PTR || base->type == SYM_STRUCT ||
		    base->type == SYM_UNION || base->type == SYM_ARRAY)
			return param_can_receive_ptr(base, depth + 1, seen);
		return false;
	}
	if (t->type == SYM_ARRAY)
		return param_can_receive_ptr(t->ctype.base_type, depth + 1, seen);
	if (t->type == SYM_STRUCT || t->type == SYM_UNION) {
		if (!t->symbol_list)
			return true;
		if (!ptr_set_insert(seen, t))
			return false;
		struct symbol *m;
		FOR_EACH_PTR(t->symbol_list, m) {
			if (param_can_receive_ptr(m, depth + 1, seen))
				return true;
		} END_FOR_EACH_PTR(m);
		return false;
	}
	return false;
}

bool ts_callee_has_escape_sibling_param(struct symbol_list *params, int self_idx)
{
	struct ts_ptr_set seen = { 0 };
	bool ret = false;
	int i = 0;
	struct symbol *sp;
	FOR_EACH_PTR(params, sp) {
		if (i != self_idx && param_can_receive_ptr(sp, 0, &seen)) {
			ret = true;
			break;
		}
		i++;
	} END_FOR_EACH_PTR(sp);
	free(seen.slots);
	return ret;
}

static bool is_safe_addrof(struct ts_var_scan_ctx *sc, struct expression *e)
{
	for (unsigned int i = 0; i < sc->nr_safe_addrofs; i++) {
		if (sc->safe_addrofs[i] == e)
			return true;
	}
	return false;
}

static void mark_safe_addrofs(struct ts_var_scan_ctx *sc, struct expression *e, int depth)
{
	if (!e || depth > 32)
		return;
	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if ((e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
		     e->type == EXPR_IMPLIED_CAST) && e->cast_expression &&
		    is_ptr_sym(e->ctype) && is_ptr_sym(e->cast_expression->ctype)) {
			e = e->cast_expression;
			continue;
		}
		if (e->type == EXPR_COMMA) {
			e = e->right;
			continue;
		}
		break;
	}
	if (!e)
		return;
	if (e->type == EXPR_CONDITIONAL || e->type == EXPR_SELECT) {
		mark_safe_addrofs(sc, e->cond_true ? e->cond_true : e->conditional, depth + 1);
		mark_safe_addrofs(sc, e->cond_false, depth + 1);
		return;
	}
	if (e->ts_is_addrof || (e->type == EXPR_PREOP && e->op == '&')) {
		sc->safe_addrofs = ts_pow2_grow_buf(sc->safe_addrofs, sc->nr_safe_addrofs,
						    sizeof(*sc->safe_addrofs));
		sc->safe_addrofs[sc->nr_safe_addrofs++] = e;
	}
}

static inline struct symbol *anon_compound_literal_sym(const struct expression *e)
{
	if (e && e->type == EXPR_PREOP && e->op == '*' && e->ts_is_lval_deref &&
	    e->unop && e->unop->type == EXPR_SYMBOL && e->unop->symbol &&
	    !e->unop->symbol->ident && !e->unop->symbol->string)
		return e->unop->symbol;
	return NULL;
}

static bool sym_is_weak_any_decl(struct symbol *sym)
{
	struct symbol *s;
	int guard;

	if (!sym)
		return false;
	if (sym->ctype.modifiers & MOD_WEAK)
		return true;
	if (sym->definition && same_tu_pos(sym->pos, sym->definition->pos) &&
	    stream_in_current_tu(sym->definition->pos.stream) &&
	    (sym->definition->ctype.modifiers & MOD_WEAK))
		return true;
	for (s = sym->same_symbol, guard = 0; s && guard < 128; s = s->same_symbol, guard++) {
		if (same_tu_pos(sym->pos, s->pos) &&
		    stream_in_current_tu(s->pos.stream) &&
		    (s->ctype.modifiers & MOD_WEAK))
			return true;
	}
	if (sym->ident && sym->namespace == NS_SYMBOL) {
		struct symbol *def = (sym->definition &&
				      same_tu_pos(sym->pos, sym->definition->pos) &&
				      stream_in_current_tu(sym->definition->pos.stream))
					     ? sym->definition : sym;
		for (s = sym->ident->symbols, guard = 0; s && guard < 256; s = s->next_id, guard++) {
			if (s->namespace != NS_SYMBOL)
				continue;
			if (!same_tu_pos(sym->pos, s->pos) ||
			    !stream_in_current_tu(s->pos.stream))
				continue;
			if (s == sym || s == def || s->definition == def) {
				if (s->ctype.modifiers & MOD_WEAK)
					return true;
			} else {
				struct symbol *p;
				int pg;
				for (p = s->same_symbol, pg = 0; p && pg < 128; p = p->same_symbol, pg++) {
					if (p == sym || p == def) {
						if (s->ctype.modifiers & MOD_WEAK)
							return true;
						break;
					}
				}
			}
		}
	}
	return false;
}

static void scan_stmt(struct ts_var_scan_ctx *sc, struct statement *s);

static void scan_expr(struct ts_var_scan_ctx *sc, struct expression *e)
{
	if (!e)
		return;
	if (sc->depth > 512) {
		sc->depth_exceeded = true;
		return;
	}
	sc->depth++;

	while (e) {
		if (e->type == EXPR_CALL && ts_is_unevaluated_builtin_call(e))
			break;

		if (e->ts_is_addrof && expr_ts_orig_base(e)) {
			if (!is_safe_addrof(sc, e)) {
				struct symbol **vars = NULL;
				unsigned int nv = 0;
				ts_collect_mod_lval_vars(expr_ts_orig_base(e), &vars, &nv);
				for (unsigned int i = 0; i < nv; i++) {
					sym_vec_add_uniq(&sc->escaped, &sc->nr_escaped, vars[i]);
					sym_vec_add_uniq(&sc->mod, &sc->nr_mod, vars[i]);
				}
				free(vars);
			}
			e = expr_ts_orig_base(e);
			continue;
		}

		if (e->ts_is_array_decay && expr_ts_orig_base(e)) {
			struct symbol **vars = NULL;
			unsigned int nv = 0;
			ts_collect_mod_lval_vars(expr_ts_orig_base(e), &vars, &nv);
			for (unsigned int i = 0; i < nv; i++) {
				sym_vec_add_uniq(&sc->escaped, &sc->nr_escaped, vars[i]);
				sym_vec_add_uniq(&sc->mod, &sc->nr_mod, vars[i]);
			}
			free(vars);
			e = expr_ts_orig_base(e);
			continue;
		}

		if ((e->ts_is_member_deref || e->ts_is_fn_decay) && expr_ts_orig_base(e)) {
			e = expr_ts_orig_base(e);
			continue;
		}

		if (e->ts_has_prov && e->type == EXPR_VALUE) {
			struct ts_expr_prov *prov = expr_ts_prov_lookup(e);
			if (prov) {
				if (prov->orig_base && prov->orig_index) {
					scan_expr(sc, prov->orig_base);
					e = prov->orig_index;
					continue;
				}
				e = prov->orig_base ? prov->orig_base : prov->orig_index;
				continue;
			}
			break;
		}

		switch (e->type) {
		case EXPR_PREOP:
			if (e->op == '&') {
				if (!is_safe_addrof(sc, e)) {
					struct symbol **vars = NULL;
					unsigned int nv = 0;
					ts_collect_mod_lval_vars(e->unop, &vars, &nv);
					for (unsigned int i = 0; i < nv; i++) {
						sym_vec_add_uniq(&sc->escaped, &sc->nr_escaped, vars[i]);
						sym_vec_add_uniq(&sc->mod, &sc->nr_mod, vars[i]);
					}
					free(vars);
				}
				e = e->unop;
				continue;
			}
			if (e->op == SPECIAL_INCREMENT || e->op == SPECIAL_DECREMENT) {
				struct symbol **vars = NULL;
				unsigned int nv = 0;
				ts_collect_mod_lval_vars(e->unop, &vars, &nv);
				for (unsigned int i = 0; i < nv; i++)
					sym_vec_add_uniq(&sc->mod, &sc->nr_mod, vars[i]);
				free(vars);
				e = e->unop;
				continue;
			}
			if (e->op == '*' && e->ts_is_lval_deref) {
				/* Direct read of a local variable: does NOT escape */
				struct symbol *cl_sym = anon_compound_literal_sym(e);
				if (cl_sym) {
					struct expression_list *vlas = NULL;
					struct expression *sz;
					ts_collect_type_vla_exprs(cl_sym, true, &vlas);
					FOR_EACH_PTR(vlas, sz) {
						scan_expr(sc, sz);
					} END_FOR_EACH_PTR(sz);
					free_ptr_list(&vlas);
					if (cl_sym->initializer) {
						e = cl_sym->initializer;
						continue;
					}
				}
				break;
			}
			e = e->unop;
			continue;

		case EXPR_POSTOP: {
			struct symbol **vars = NULL;
			unsigned int nv = 0;
			ts_collect_mod_lval_vars(e->unop, &vars, &nv);
			for (unsigned int i = 0; i < nv; i++)
				sym_vec_add_uniq(&sc->mod, &sc->nr_mod, vars[i]);
			free(vars);
			e = e->unop;
			continue;
		}

		case EXPR_ASSIGNMENT: {
			struct symbol **vars = NULL;
			unsigned int nv = 0;
			ts_collect_mod_lval_vars(e->left, &vars, &nv);
			for (unsigned int i = 0; i < nv; i++)
				sym_vec_add_uniq(&sc->mod, &sc->nr_mod, vars[i]);
			free(vars);
			scan_expr(sc, e->left);
			e = e->right;
			continue;
		}

		case EXPR_BINOP:
		case EXPR_COMPARE:
		case EXPR_LOGICAL:
		case EXPR_COMMA: {
			struct expression *cur = e;
			while (cur && cur->left) {
				struct expression *left = cur->left;
				while (left && left->type == EXPR_PREOP && left->op == '(' &&
				       !(left->ts_is_addrof || left->ts_is_array_decay ||
					 left->ts_is_fn_decay || left->ts_sizeof_vla ||
					 left->ts_is_member_deref))
					left = left->unop;
				if (!left ||
				    (left->type != EXPR_BINOP && left->type != EXPR_COMPARE &&
				     left->type != EXPR_LOGICAL && left->type != EXPR_COMMA) ||
				    left->ts_is_addrof || left->ts_is_array_decay ||
				    left->ts_is_fn_decay || left->ts_sizeof_vla ||
				    left->ts_is_member_deref)
					break;
				scan_expr(sc, cur->right);
				cur = left;
			}
			scan_expr(sc, cur->left);
			e = cur->right;
			continue;
		}

		case EXPR_CAST:
		case EXPR_FORCE_CAST:
		case EXPR_IMPLIED_CAST:
			if (e->type != EXPR_IMPLIED_CAST && e->cast_type) {
				struct expression_list *vlas = NULL;
				struct expression *sz;
				ts_collect_type_vla_exprs(e->cast_type, true, &vlas);
				FOR_EACH_PTR(vlas, sz) {
					scan_expr(sc, sz);
				} END_FOR_EACH_PTR(sz);
				free_ptr_list(&vlas);
			}
			e = e->cast_expression;
			continue;

		case EXPR_CONDITIONAL:
		case EXPR_SELECT:
			scan_expr(sc, e->conditional);
			if (e->cond_true)
				scan_expr(sc, e->cond_true);
			e = e->cond_false;
			continue;

		case EXPR_CALL: {
			scan_expr(sc, e->fn);
			bool no_alias = !sc->no_const_addrof &&
					ts_call_result_cannot_alias_args(e);
			struct symbol *callee = ts_get_direct_callee(e);
			struct symbol *fn_t = callee ? ts_get_callable_fn(callee)
						     : (e->fn && e->fn->ctype ? ts_get_callable_fn(e->fn->ctype) : NULL);
			int nparams = fn_t ? symbol_list_size(fn_t->arguments) : 0;
			int nargs = expression_list_size(e->args);
			if (!fn_t || fn_t->variadic || fn_t->kr_args || nargs != nparams)
				no_alias = false;
			bool is_ovf_p = ts_is_overflow_p_builtin_call(e);
			int idx = 0;
			struct expression *arg;
			FOR_EACH_PTR(e->args, arg) {
				if (is_ovf_p && idx >= 2) {
					idx++;
					continue;
				}
				if (no_alias && idx < nparams) {
					struct symbol *param = ptr_list_nth(fn_t->arguments, idx);
					if (param && is_ptr_sym(param) &&
					    is_const_pointee_sym(param) &&
					    !ts_callee_has_escape_sibling_param(fn_t->arguments, idx))
						mark_safe_addrofs(sc, arg, 0);
				}
				scan_expr(sc, arg);
				idx++;
			} END_FOR_EACH_PTR(arg);
			break;
		}

		case EXPR_STATEMENT:
			scan_stmt(sc, e->statement);
			break;

		case EXPR_SLICE:
			e = e->base;
			continue;

		case EXPR_INITIALIZER: {
			struct expression *sub;
			FOR_EACH_PTR(e->expr_list, sub) {
				scan_expr(sc, sub);
			} END_FOR_EACH_PTR(sub);
			break;
		}

		case EXPR_POS:
			e = e->init_expr;
			continue;
		case EXPR_IDENTIFIER:
			e = e->ident_expression;
			continue;
		case EXPR_INDEX:
			e = e->idx_expression;
			continue;

		default:
			break;
		}
		break;
	}
	sc->depth--;
}

static void scan_stmt(struct ts_var_scan_ctx *sc, struct statement *s)
{
	if (!s)
		return;
	if (sc->depth > 512) {
		sc->depth_exceeded = true;
		return;
	}
	sc->depth++;
	while (s) {
		switch (s->type) {
		case STMT_CASE:
			s = s->case_statement;
			continue;
		case STMT_LABEL:
			s = s->label_statement;
			continue;
		default:
			break;
		}
		break;
	}
	if (!s) {
		sc->depth--;
		return;
	}
	switch (s->type) {
	case STMT_COMPOUND: {
		struct statement *sub;
		if (s->args)
			scan_stmt(sc, s->args);
		FOR_EACH_PTR(s->stmts, sub) {
			scan_stmt(sc, sub);
		} END_FOR_EACH_PTR(sub);
		break;
	}
	case STMT_DECLARATION: {
		struct symbol *d;
		FOR_EACH_PTR(s->typedefs, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				scan_expr(sc, sz);
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
		} END_FOR_EACH_PTR(d);
		FOR_EACH_PTR(s->declaration, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				scan_expr(sc, sz);
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (d->initializer && !(d->ctype.modifiers & MOD_STATIC))
				scan_expr(sc, d->initializer);
		} END_FOR_EACH_PTR(d);
		break;
	}
	case STMT_EXPRESSION:
		scan_expr(sc, s->expression);
		break;
	case STMT_RETURN:
		scan_expr(sc, s->ret_value);
		break;
	case STMT_IF: {
		struct statement *cur = s;
		while (cur) {
			scan_expr(sc, cur->if_conditional);
			scan_stmt(sc, cur->if_true);
			if (cur->if_false && cur->if_false->type == STMT_IF) {
				cur = cur->if_false;
			} else {
				scan_stmt(sc, cur->if_false);
				break;
			}
		}
		break;
	}
	case STMT_ITERATOR: {
		struct symbol *d;
		FOR_EACH_PTR(s->iterator_syms, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				scan_expr(sc, sz);
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (d->initializer)
				scan_expr(sc, d->initializer);
		} END_FOR_EACH_PTR(d);
		scan_stmt(sc, s->iterator_pre_statement);
		scan_expr(sc, s->iterator_pre_condition);
		scan_stmt(sc, s->iterator_statement);
		scan_stmt(sc, s->iterator_post_statement);
		scan_expr(sc, s->iterator_post_condition);
		break;
	}
	case STMT_SWITCH:
		scan_expr(sc, s->switch_expression);
		scan_stmt(sc, s->switch_statement);
		break;
	case STMT_CASE:
		scan_stmt(sc, s->case_statement);
		break;
	case STMT_LABEL:
		scan_stmt(sc, s->label_statement);
		break;
	case STMT_GOTO:
		if (!s->goto_label)
			scan_expr(sc, s->goto_expression);
		break;
	case STMT_ASM: {
		struct asm_operand *op;
		FOR_EACH_PTR(s->asm_outputs, op) {
			struct symbol **vars = NULL;
			unsigned int nv = 0;
			ts_collect_mod_lval_vars(op->expr, &vars, &nv);
			for (unsigned int i = 0; i < nv; i++)
				sym_vec_add_uniq(&sc->mod, &sc->nr_mod, vars[i]);
			free(vars);
			scan_expr(sc, op->expr);
		} END_FOR_EACH_PTR(op);
		FOR_EACH_PTR(s->asm_inputs, op) {
			scan_expr(sc, op->expr);
		} END_FOR_EACH_PTR(op);
		break;
	}
	default:
		break;
	}
	sc->depth--;
}

static void stmt_stack_push(struct statement ***stack, unsigned int *nr,
			    unsigned int *cap, struct ts_ptr_set *seen,
			    struct statement *s)
{
	if (!s || !ptr_set_insert(seen, s))
		return;
	if (*nr == *cap) {
		*cap = *cap ? *cap * 2 : 16;
		*stack = ts_xrealloc(*stack, *cap * sizeof(**stack));
	}
	(*stack)[(*nr)++] = s;
}

static void expr_stack_push(struct expression ***stack, unsigned int *nr,
			    unsigned int *cap, struct ts_ptr_set *seen,
			    struct expression *e)
{
	if (!e || !ptr_set_insert(seen, e))
		return;
	if (*nr == *cap) {
		*cap = *cap ? *cap * 2 : 16;
		*stack = ts_xrealloc(*stack, *cap * sizeof(**stack));
	}
	(*stack)[(*nr)++] = e;
}

static void push_type_vla_exprs(struct expression ***stack, unsigned int *nr,
				unsigned int *cap, struct ts_ptr_set *seen,
				struct symbol *sym)
{
	struct expression_list *vlas = NULL;
	struct expression *sz;

	ts_collect_type_vla_exprs(sym, true, &vlas);
	FOR_EACH_PTR(vlas, sz) {
		expr_stack_push(stack, nr, cap, seen, sz);
	} END_FOR_EACH_PTR(sz);
	free_ptr_list(&vlas);
}

static void mark_all_stmt_locals(struct ts_var_scan_ctx *sc, struct statement *root_stmt,
				 struct expression *root_expr)
{
	struct statement **sstack = NULL;
	struct expression **estack = NULL;
	struct ts_ptr_set seen = { 0 };
	unsigned int snr = 0, scap = 0, enr = 0, ecap = 0;

	stmt_stack_push(&sstack, &snr, &scap, &seen, root_stmt);
	expr_stack_push(&estack, &enr, &ecap, &seen, root_expr);
	while (snr > 0 || enr > 0) {
		while (snr > 0) {
			struct statement *s = sstack[--snr];
			switch (s->type) {
			case STMT_COMPOUND: {
				struct statement *sub;
				stmt_stack_push(&sstack, &snr, &scap, &seen, s->args);
				FOR_EACH_PTR(s->stmts, sub) {
					stmt_stack_push(&sstack, &snr, &scap, &seen, sub);
				} END_FOR_EACH_PTR(sub);
				break;
			}
			case STMT_DECLARATION: {
				struct symbol *d;
				FOR_EACH_PTR(s->typedefs, d) {
					if (!d)
						continue;
					push_type_vla_exprs(&estack, &enr, &ecap, &seen, d);
				} END_FOR_EACH_PTR(d);
				FOR_EACH_PTR(s->declaration, d) {
					if (!d)
						continue;
					if (ts_is_local_var(d)) {
						sym_vec_add_uniq(&sc->escaped, &sc->nr_escaped, d);
						sym_vec_add_uniq(&sc->mod, &sc->nr_mod, d);
					}
					push_type_vla_exprs(&estack, &enr, &ecap, &seen, d);
					expr_stack_push(&estack, &enr, &ecap, &seen, d->initializer);
					expr_stack_push(&estack, &enr, &ecap, &seen, d->cleanup);
				} END_FOR_EACH_PTR(d);
				break;
			}
			case STMT_EXPRESSION:
				expr_stack_push(&estack, &enr, &ecap, &seen, s->expression);
				break;
			case STMT_RETURN:
				expr_stack_push(&estack, &enr, &ecap, &seen, s->ret_value);
				break;
			case STMT_IF:
				expr_stack_push(&estack, &enr, &ecap, &seen, s->if_conditional);
				stmt_stack_push(&sstack, &snr, &scap, &seen, s->if_false);
				stmt_stack_push(&sstack, &snr, &scap, &seen, s->if_true);
				break;
			case STMT_ITERATOR: {
				struct symbol *d;
				FOR_EACH_PTR(s->iterator_syms, d) {
					if (!d)
						continue;
					if (ts_is_local_var(d)) {
						sym_vec_add_uniq(&sc->escaped, &sc->nr_escaped, d);
						sym_vec_add_uniq(&sc->mod, &sc->nr_mod, d);
					}
					push_type_vla_exprs(&estack, &enr, &ecap, &seen, d);
					expr_stack_push(&estack, &enr, &ecap, &seen, d->initializer);
					expr_stack_push(&estack, &enr, &ecap, &seen, d->cleanup);
				} END_FOR_EACH_PTR(d);
				expr_stack_push(&estack, &enr, &ecap, &seen, s->iterator_pre_condition);
				expr_stack_push(&estack, &enr, &ecap, &seen, s->iterator_post_condition);
				stmt_stack_push(&sstack, &snr, &scap, &seen, s->iterator_post_statement);
				stmt_stack_push(&sstack, &snr, &scap, &seen, s->iterator_statement);
				stmt_stack_push(&sstack, &snr, &scap, &seen, s->iterator_pre_statement);
				break;
			}
			case STMT_SWITCH:
				expr_stack_push(&estack, &enr, &ecap, &seen, s->switch_expression);
				stmt_stack_push(&sstack, &snr, &scap, &seen, s->switch_statement);
				break;
			case STMT_CASE:
				stmt_stack_push(&sstack, &snr, &scap, &seen, s->case_statement);
				break;
			case STMT_LABEL:
				stmt_stack_push(&sstack, &snr, &scap, &seen, s->label_statement);
				break;
			case STMT_GOTO:
				if (!s->goto_label)
					expr_stack_push(&estack, &enr, &ecap, &seen, s->goto_expression);
				break;
			case STMT_ASM: {
				struct asm_operand *op;
				FOR_EACH_PTR(s->asm_outputs, op) {
					expr_stack_push(&estack, &enr, &ecap, &seen, op->expr);
				} END_FOR_EACH_PTR(op);
				FOR_EACH_PTR(s->asm_inputs, op) {
					expr_stack_push(&estack, &enr, &ecap, &seen, op->expr);
				} END_FOR_EACH_PTR(op);
				break;
			}
			default:
				break;
			}
		}
		while (enr > 0) {
			struct expression *e = estack[--enr];
			if (e->ts_has_prov) {
				struct expression *orig_base = expr_ts_orig_base(e);
				struct expression *orig_index = expr_ts_orig_index(e);
				expr_stack_push(&estack, &enr, &ecap, &seen, orig_base);
				expr_stack_push(&estack, &enr, &ecap, &seen, orig_index);
				if (orig_base &&
				    (e->ts_is_member_deref || e->ts_is_addrof ||
				     e->ts_is_array_decay || e->ts_is_fn_decay))
					continue;
			}
			switch (e->type) {
			case EXPR_SYMBOL:
				if (e->symbol && ts_is_local_var(e->symbol)) {
					sym_vec_add_uniq(&sc->escaped, &sc->nr_escaped, e->symbol);
					sym_vec_add_uniq(&sc->mod, &sc->nr_mod, e->symbol);
				}
				break;
			case EXPR_PREOP: {
				struct symbol *cl_sym = anon_compound_literal_sym(e);
				if (cl_sym) {
					push_type_vla_exprs(&estack, &enr, &ecap, &seen, cl_sym);
					expr_stack_push(&estack, &enr, &ecap, &seen, cl_sym->initializer);
				} else {
					expr_stack_push(&estack, &enr, &ecap, &seen, e->unop);
				}
				break;
			}
			case EXPR_POSTOP:
				expr_stack_push(&estack, &enr, &ecap, &seen, e->unop);
				break;
			case EXPR_BINOP:
			case EXPR_ASSIGNMENT:
			case EXPR_COMPARE:
			case EXPR_LOGICAL:
			case EXPR_COMMA:
				expr_stack_push(&estack, &enr, &ecap, &seen, e->right);
				expr_stack_push(&estack, &enr, &ecap, &seen, e->left);
				break;
			case EXPR_CAST:
			case EXPR_FORCE_CAST:
			case EXPR_IMPLIED_CAST:
				if (e->type != EXPR_IMPLIED_CAST && e->cast_type)
					push_type_vla_exprs(&estack, &enr, &ecap, &seen, e->cast_type);
				expr_stack_push(&estack, &enr, &ecap, &seen, e->cast_expression);
				break;
			case EXPR_CONDITIONAL:
			case EXPR_SELECT:
				expr_stack_push(&estack, &enr, &ecap, &seen, e->cond_false);
				expr_stack_push(&estack, &enr, &ecap, &seen, e->cond_true);
				expr_stack_push(&estack, &enr, &ecap, &seen, e->conditional);
				break;
			case EXPR_CALL: {
				struct expression *arg;
				expr_stack_push(&estack, &enr, &ecap, &seen, e->fn);
				FOR_EACH_PTR(e->args, arg) {
					expr_stack_push(&estack, &enr, &ecap, &seen, arg);
				} END_FOR_EACH_PTR(arg);
				break;
			}
			case EXPR_STATEMENT:
				stmt_stack_push(&sstack, &snr, &scap, &seen, e->statement);
				break;
			case EXPR_SLICE:
				expr_stack_push(&estack, &enr, &ecap, &seen, e->base);
				break;
			case EXPR_INITIALIZER: {
				struct expression *sub;
				FOR_EACH_PTR(e->expr_list, sub) {
					expr_stack_push(&estack, &enr, &ecap, &seen, sub);
				} END_FOR_EACH_PTR(sub);
				break;
			}
			case EXPR_POS:
				expr_stack_push(&estack, &enr, &ecap, &seen, e->init_expr);
				break;
			case EXPR_IDENTIFIER:
				expr_stack_push(&estack, &enr, &ecap, &seen, e->ident_expression);
				break;
			case EXPR_INDEX:
				expr_stack_push(&estack, &enr, &ecap, &seen, e->idx_expression);
				break;
			default:
				break;
			}
		}
	}
	free(seen.slots);
	free(estack);
	free(sstack);
}

static bool scan_trylock_vars_opts(struct statement *root_stmt,
				   struct expression *root_expr,
				   bool no_const_addrof,
				   struct symbol ***escaped_out,
				   unsigned int *nr_escaped_out,
				   struct symbol ***mod_out,
				   unsigned int *nr_mod_out,
				   bool *depth_exceeded_out)
{
	struct ts_var_scan_ctx sc;
	memset(&sc, 0, sizeof(sc));
	sc.no_const_addrof = no_const_addrof;
	if (root_stmt)
		scan_stmt(&sc, root_stmt);
	if (root_expr)
		scan_expr(&sc, root_expr);
	if (sc.depth_exceeded && !depth_exceeded_out)
		mark_all_stmt_locals(&sc, root_stmt, root_expr);
	free(sc.safe_addrofs);
	if (depth_exceeded_out)
		*depth_exceeded_out = sc.depth_exceeded;
	if (escaped_out) {
		*escaped_out = sc.escaped;
		*nr_escaped_out = sc.nr_escaped;
	} else {
		free(sc.escaped);
	}
	if (mod_out) {
		*mod_out = sc.mod;
		*nr_mod_out = sc.nr_mod;
	} else {
		free(sc.mod);
	}
	return !sc.depth_exceeded;
}

static bool scan_trylock_vars_internal(struct statement *root_stmt,
				       struct expression *root_expr,
				       struct symbol ***escaped_out,
				       unsigned int *nr_escaped_out,
				       struct symbol ***mod_out,
				       unsigned int *nr_mod_out,
				       bool *depth_exceeded_out)
{
	return scan_trylock_vars_opts(root_stmt, root_expr, false,
				      escaped_out, nr_escaped_out,
				      mod_out, nr_mod_out, depth_exceeded_out);
}

bool ts_scan_trylock_vars(struct statement *root_stmt, struct expression *root_expr,
			  struct symbol ***escaped_out, unsigned int *nr_escaped_out,
			  struct symbol ***mod_out, unsigned int *nr_mod_out)
{
	return scan_trylock_vars_internal(root_stmt, root_expr, escaped_out, nr_escaped_out,
					  mod_out, nr_mod_out, NULL);
}

/* Tree containment & variable reference helpers */

static bool expr_contains_rec(struct expression *root, struct expression *target,
			      int depth, bool on_overflow);

static bool stmt_contains_rec(struct statement *s, struct expression *target,
			      int depth, bool on_overflow)
{
	if (!s || !target)
		return false;
	if (depth > 256)
		return on_overflow;
	switch (s->type) {
	case STMT_COMPOUND: {
		struct statement *sub;
		if (s->args && stmt_contains_rec(s->args, target, depth + 1, on_overflow))
			return true;
		FOR_EACH_PTR(s->stmts, sub) {
			if (stmt_contains_rec(sub, target, depth + 1, on_overflow))
				return true;
		} END_FOR_EACH_PTR(sub);
		return false;
	}
	case STMT_DECLARATION: {
		struct symbol *d;
		FOR_EACH_PTR(s->typedefs, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool hit = false;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_contains_rec(sz, target, depth + 1, on_overflow)) {
					hit = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (hit)
				return true;
		} END_FOR_EACH_PTR(d);
		FOR_EACH_PTR(s->declaration, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool hit = false;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_contains_rec(sz, target, depth + 1, on_overflow)) {
					hit = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (hit)
				return true;
			if (d->initializer && expr_contains_rec(d->initializer, target, depth + 1, on_overflow))
				return true;
		} END_FOR_EACH_PTR(d);
		return false;
	}
	case STMT_EXPRESSION:
		return expr_contains_rec(s->expression, target, depth + 1, on_overflow);
	case STMT_RETURN:
		return expr_contains_rec(s->ret_value, target, depth + 1, on_overflow);
	case STMT_IF:
		return expr_contains_rec(s->if_conditional, target, depth + 1, on_overflow) ||
		       stmt_contains_rec(s->if_true, target, depth + 1, on_overflow) ||
		       stmt_contains_rec(s->if_false, target, depth + 1, on_overflow);
	case STMT_ITERATOR: {
		struct symbol *d;
		FOR_EACH_PTR(s->iterator_syms, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool hit = false;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_contains_rec(sz, target, depth + 1, on_overflow)) {
					hit = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (hit)
				return true;
			if (d->initializer && expr_contains_rec(d->initializer, target, depth + 1, on_overflow))
				return true;
		} END_FOR_EACH_PTR(d);
		return stmt_contains_rec(s->iterator_pre_statement, target, depth + 1, on_overflow) ||
		       expr_contains_rec(s->iterator_pre_condition, target, depth + 1, on_overflow) ||
		       stmt_contains_rec(s->iterator_statement, target, depth + 1, on_overflow) ||
		       stmt_contains_rec(s->iterator_post_statement, target, depth + 1, on_overflow) ||
		       expr_contains_rec(s->iterator_post_condition, target, depth + 1, on_overflow);
	}
	case STMT_SWITCH:
		return expr_contains_rec(s->switch_expression, target, depth + 1, on_overflow) ||
		       stmt_contains_rec(s->switch_statement, target, depth + 1, on_overflow);
	case STMT_CASE:
		return stmt_contains_rec(s->case_statement, target, depth + 1, on_overflow);
	case STMT_LABEL:
		return stmt_contains_rec(s->label_statement, target, depth + 1, on_overflow);
	case STMT_GOTO:
		return !s->goto_label && expr_contains_rec(s->goto_expression, target, depth + 1, on_overflow);
	case STMT_ASM: {
		struct asm_operand *op;
		FOR_EACH_PTR(s->asm_outputs, op) {
			if (expr_contains_rec(op->expr, target, depth + 1, on_overflow))
				return true;
		} END_FOR_EACH_PTR(op);
		FOR_EACH_PTR(s->asm_inputs, op) {
			if (expr_contains_rec(op->expr, target, depth + 1, on_overflow))
				return true;
		} END_FOR_EACH_PTR(op);
		return false;
	}
	default:
		return false;
	}
}

static bool expr_contains_rec(struct expression *root, struct expression *target,
			      int depth, bool on_overflow)
{
	if (!root || !target)
		return false;
	if (depth > 256)
		return on_overflow;
	if (root == target)
		return true;
	if (root->ts_has_prov) {
		struct ts_expr_prov *prov = expr_ts_prov_lookup(root);
		if (prov) {
			if (root->type == EXPR_VALUE)
				return expr_contains_rec(prov->orig_base, target,
							 depth + 1, on_overflow) ||
				       expr_contains_rec(prov->orig_index, target,
							 depth + 1, on_overflow);
			if ((root->ts_is_member_deref || root->ts_is_addrof ||
			     root->ts_is_array_decay || root->ts_is_fn_decay) &&
			    prov->orig_base)
				return expr_contains_rec(prov->orig_base, target,
							 depth + 1, on_overflow);
		}
	}
	switch (root->type) {
	case EXPR_PREOP: {
		struct symbol *cl_sym = anon_compound_literal_sym(root);
		if (cl_sym) {
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool hit = false;
			ts_collect_type_vla_exprs(cl_sym, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_contains_rec(sz, target, depth + 1, on_overflow)) {
					hit = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (hit)
				return true;
			return cl_sym->initializer &&
			       expr_contains_rec(cl_sym->initializer, target, depth + 1, on_overflow);
		}
		return expr_contains_rec(root->unop, target, depth + 1, on_overflow);
	}
	case EXPR_POSTOP:
		return expr_contains_rec(root->unop, target, depth + 1, on_overflow);
	case EXPR_BINOP:
	case EXPR_ASSIGNMENT:
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
	case EXPR_COMMA:
		return expr_contains_rec(root->left, target, depth + 1, on_overflow) ||
		       expr_contains_rec(root->right, target, depth + 1, on_overflow);
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		if (root->type != EXPR_IMPLIED_CAST && root->cast_type) {
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool hit = false;
			ts_collect_type_vla_exprs(root->cast_type, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_contains_rec(sz, target, depth + 1, on_overflow)) {
					hit = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (hit)
				return true;
		}
		return expr_contains_rec(root->cast_expression, target, depth + 1, on_overflow);
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		return expr_contains_rec(root->conditional, target, depth + 1, on_overflow) ||
		       (root->cond_true && expr_contains_rec(root->cond_true, target, depth + 1, on_overflow)) ||
		       expr_contains_rec(root->cond_false, target, depth + 1, on_overflow);
	case EXPR_CALL: {
		if (expr_contains_rec(root->fn, target, depth + 1, on_overflow))
			return true;
		struct expression *arg;
		FOR_EACH_PTR(root->args, arg) {
			if (expr_contains_rec(arg, target, depth + 1, on_overflow))
				return true;
		} END_FOR_EACH_PTR(arg);
		return false;
	}
	case EXPR_STATEMENT:
		return stmt_contains_rec(root->statement, target, depth + 1, on_overflow);
	case EXPR_SLICE:
		return expr_contains_rec(root->base, target, depth + 1, on_overflow);
	case EXPR_INITIALIZER: {
		struct expression *sub;
		FOR_EACH_PTR(root->expr_list, sub) {
			if (expr_contains_rec(sub, target, depth + 1, on_overflow))
				return true;
		} END_FOR_EACH_PTR(sub);
		return false;
	}
	case EXPR_POS:
		return expr_contains_rec(root->init_expr, target, depth + 1, on_overflow);
	case EXPR_IDENTIFIER:
		return expr_contains_rec(root->ident_expression, target, depth + 1, on_overflow);
	case EXPR_INDEX:
		return expr_contains_rec(root->idx_expression, target, depth + 1, on_overflow);
	default:
		return false;
	}
}

bool ts_stmt_contains_expr(struct statement *s, struct expression *root,
			   struct expression *target, bool on_overflow)
{
	if (s && stmt_contains_rec(s, target, 0, on_overflow))
		return true;
	if (root && expr_contains_rec(root, target, 0, on_overflow))
		return true;
	return false;
}

static bool expr_refs_any_rec(struct expression *e, struct symbol **vars, unsigned int nr, int depth);

static bool stmt_refs_any_rec(struct statement *s, struct symbol **vars, unsigned int nr, int depth)
{
	if (!s)
		return false;
	if (depth > 256)
		return true;
	switch (s->type) {
	case STMT_COMPOUND: {
		struct statement *sub;
		if (s->args && stmt_refs_any_rec(s->args, vars, nr, depth + 1))
			return true;
		FOR_EACH_PTR(s->stmts, sub) {
			if (stmt_refs_any_rec(sub, vars, nr, depth + 1))
				return true;
		} END_FOR_EACH_PTR(sub);
		return false;
	}
	case STMT_DECLARATION: {
		struct symbol *d;
		FOR_EACH_PTR(s->typedefs, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool hit = false;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_refs_any_rec(sz, vars, nr, depth + 1)) {
					hit = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (hit)
				return true;
		} END_FOR_EACH_PTR(d);
		FOR_EACH_PTR(s->declaration, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool hit = false;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_refs_any_rec(sz, vars, nr, depth + 1)) {
					hit = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (hit)
				return true;
			if (d->initializer && expr_refs_any_rec(d->initializer, vars, nr, depth + 1))
				return true;
		} END_FOR_EACH_PTR(d);
		return false;
	}
	case STMT_EXPRESSION:
		return expr_refs_any_rec(s->expression, vars, nr, depth + 1);
	case STMT_RETURN:
		return expr_refs_any_rec(s->ret_value, vars, nr, depth + 1);
	case STMT_IF:
		return expr_refs_any_rec(s->if_conditional, vars, nr, depth + 1) ||
		       stmt_refs_any_rec(s->if_true, vars, nr, depth + 1) ||
		       stmt_refs_any_rec(s->if_false, vars, nr, depth + 1);
	case STMT_ITERATOR: {
		struct symbol *d;
		FOR_EACH_PTR(s->iterator_syms, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool hit = false;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_refs_any_rec(sz, vars, nr, depth + 1)) {
					hit = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (hit)
				return true;
			if (d->initializer && expr_refs_any_rec(d->initializer, vars, nr, depth + 1))
				return true;
		} END_FOR_EACH_PTR(d);
		return stmt_refs_any_rec(s->iterator_pre_statement, vars, nr, depth + 1) ||
		       expr_refs_any_rec(s->iterator_pre_condition, vars, nr, depth + 1) ||
		       stmt_refs_any_rec(s->iterator_statement, vars, nr, depth + 1) ||
		       stmt_refs_any_rec(s->iterator_post_statement, vars, nr, depth + 1) ||
		       expr_refs_any_rec(s->iterator_post_condition, vars, nr, depth + 1);
	}
	case STMT_SWITCH:
		return expr_refs_any_rec(s->switch_expression, vars, nr, depth + 1) ||
		       stmt_refs_any_rec(s->switch_statement, vars, nr, depth + 1);
	case STMT_CASE:
		return stmt_refs_any_rec(s->case_statement, vars, nr, depth + 1);
	case STMT_LABEL:
		return stmt_refs_any_rec(s->label_statement, vars, nr, depth + 1);
	case STMT_GOTO:
		return !s->goto_label && expr_refs_any_rec(s->goto_expression, vars, nr, depth + 1);
	case STMT_ASM: {
		struct asm_operand *op;
		FOR_EACH_PTR(s->asm_outputs, op) {
			if (expr_refs_any_rec(op->expr, vars, nr, depth + 1))
				return true;
		} END_FOR_EACH_PTR(op);
		FOR_EACH_PTR(s->asm_inputs, op) {
			if (expr_refs_any_rec(op->expr, vars, nr, depth + 1))
				return true;
		} END_FOR_EACH_PTR(op);
		return false;
	}
	default:
		return false;
	}
}

static bool expr_refs_any_rec(struct expression *e, struct symbol **vars, unsigned int nr, int depth)
{
	if (!e || nr == 0)
		return false;
	if (depth > 256)
		return true;
	if (e->type == EXPR_SYMBOL && e->symbol) {
		if (sym_vec_has(vars, nr, e->symbol))
			return true;
	}
	if (e->ts_has_prov) {
		struct ts_expr_prov *prov = expr_ts_prov_lookup(e);
		if (prov) {
			if (e->type == EXPR_VALUE)
				return expr_refs_any_rec(prov->orig_base, vars, nr, depth + 1) ||
				       expr_refs_any_rec(prov->orig_index, vars, nr, depth + 1);
			if ((e->ts_is_member_deref || e->ts_is_addrof ||
			     e->ts_is_array_decay || e->ts_is_fn_decay) &&
			    prov->orig_base)
				return expr_refs_any_rec(prov->orig_base, vars, nr, depth + 1);
		}
	}
	switch (e->type) {
	case EXPR_PREOP: {
		struct symbol *cl_sym = anon_compound_literal_sym(e);
		if (cl_sym) {
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool hit = false;
			ts_collect_type_vla_exprs(cl_sym, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_refs_any_rec(sz, vars, nr, depth + 1)) {
					hit = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (hit)
				return true;
			return cl_sym->initializer &&
			       expr_refs_any_rec(cl_sym->initializer, vars, nr, depth + 1);
		}
		return expr_refs_any_rec(e->unop, vars, nr, depth + 1);
	}
	case EXPR_POSTOP:
		return expr_refs_any_rec(e->unop, vars, nr, depth + 1);
	case EXPR_BINOP:
	case EXPR_ASSIGNMENT:
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
	case EXPR_COMMA:
		return expr_refs_any_rec(e->left, vars, nr, depth + 1) ||
		       expr_refs_any_rec(e->right, vars, nr, depth + 1);
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		if (e->type != EXPR_IMPLIED_CAST && e->cast_type) {
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool hit = false;
			ts_collect_type_vla_exprs(e->cast_type, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_refs_any_rec(sz, vars, nr, depth + 1)) {
					hit = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (hit)
				return true;
		}
		return expr_refs_any_rec(e->cast_expression, vars, nr, depth + 1);
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		return expr_refs_any_rec(e->conditional, vars, nr, depth + 1) ||
		       (e->cond_true && expr_refs_any_rec(e->cond_true, vars, nr, depth + 1)) ||
		       expr_refs_any_rec(e->cond_false, vars, nr, depth + 1);
	case EXPR_CALL: {
		if (expr_refs_any_rec(e->fn, vars, nr, depth + 1))
			return true;
		struct expression *arg;
		FOR_EACH_PTR(e->args, arg) {
			if (expr_refs_any_rec(arg, vars, nr, depth + 1))
				return true;
		} END_FOR_EACH_PTR(arg);
		return false;
	}
	case EXPR_STATEMENT:
		return stmt_refs_any_rec(e->statement, vars, nr, depth + 1);
	case EXPR_SLICE:
		return expr_refs_any_rec(e->base, vars, nr, depth + 1);
	case EXPR_INITIALIZER: {
		struct expression *sub;
		FOR_EACH_PTR(e->expr_list, sub) {
			if (expr_refs_any_rec(sub, vars, nr, depth + 1))
				return true;
		} END_FOR_EACH_PTR(sub);
		return false;
	}
	case EXPR_POS:
		return expr_refs_any_rec(e->init_expr, vars, nr, depth + 1);
	case EXPR_IDENTIFIER:
		return expr_refs_any_rec(e->ident_expression, vars, nr, depth + 1);
	case EXPR_INDEX:
		return expr_refs_any_rec(e->idx_expression, vars, nr, depth + 1);
	default:
		return false;
	}
}

bool ts_expr_refs_any_var(struct expression *e, struct symbol **vars, unsigned int nr_vars)
{
	return expr_refs_any_rec(e, vars, nr_vars, 0);
}

bool ts_expr_refs_mod_vars(struct expression *e, struct expression *mod_side)
{
	if (!e || !mod_side)
		return false;
	struct symbol **mod = NULL;
	unsigned int nr_mod = 0;
	bool depth_exceeded = false;
	scan_trylock_vars_internal(NULL, mod_side, NULL, NULL, &mod, &nr_mod, &depth_exceeded);
	bool res = depth_exceeded || (nr_mod > 0 && ts_expr_refs_any_var(e, mod, nr_mod));
	free(mod);
	return res;
}

bool ts_is_trackable_local_var(struct symbol *var, struct symbol **escaped, unsigned int nr_escaped)
{
	struct ts_domain dom;

	if (!var || !ts_is_local_var(var))
		return false;
	if (var->ctype.modifiers & MOD_VOLATILE)
		return false;
	if (sym_vec_has(escaped, nr_escaped, var))
		return false;
	return ts_domain_for_scalar(var, &dom);
}

static bool call_arg_clobbered_by_sibling(struct expression_list *args,
					  struct expression *target_arg,
					  unsigned int target_idx);

struct symbol *ts_extract_trackable_var(struct expression *e,
					struct symbol **escaped, unsigned int nr_escaped)
{
	for (int guard = 0; guard < 64 && e; guard++) {
		e = ts_strip_noop_wrappers(e);
		if (!e)
			return NULL;
		if (e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
		    e->type == EXPR_IMPLIED_CAST) {
			if (ts_is_value_preserving_cast(e)) {
				e = e->cast_expression;
				continue;
			}
			return NULL;
		}
		if (e->type == EXPR_CALL && ts_is_builtin_expect_call(e) && e->args) {
			struct expression *arg0 = first_expression(e->args);
			if (!call_arg_clobbered_by_sibling(e->args, arg0, 0)) {
				e = arg0;
				continue;
			}
			return NULL;
		}
		if (e->type == EXPR_ASSIGNMENT && e->op == '=') {
			e = e->left;
			continue;
		}
		struct symbol *sym = NULL;
		if (ts_unwrap_direct_lval_sym(e, &sym)) {
			sym = ts_canonical_sym(sym);
			return ts_is_trackable_local_var(sym, escaped, nr_escaped) ? sym : NULL;
		}
		return NULL;
	}
	return NULL;
}

/* ========================================================================
 * TU-Wide Caches: TrivialInlineBody & PureStmtExpr
 * ======================================================================== */

struct ts_inline_cache_entry {
	struct symbol *def_fn;
	struct ts_trivial_inline *body; /* NULL if ineligible */
};

struct ts_pure_se_entry {
	struct expression *se;
	struct expression *inner; /* NULL if impure */
};

static struct ts_inline_cache_entry *inline_cache = NULL;
static unsigned int nr_inline_cache = 0;
static unsigned int cap_inline_cache = 0;

static struct ts_pure_se_entry *pure_se_cache = NULL;
static unsigned int nr_pure_se_cache = 0;
static unsigned int cap_pure_se_cache = 0;

void ts_clear_value_caches(void)
{
	for (unsigned int i = 0; i < cap_inline_cache; i++) {
		if (inline_cache[i].def_fn && inline_cache[i].body) {
			free(inline_cache[i].body->callee_escaped);
			free(inline_cache[i].body);
		}
	}
	free(inline_cache);
	inline_cache = NULL;
	nr_inline_cache = 0;
	cap_inline_cache = 0;

	free(pure_se_cache);
	pure_se_cache = NULL;
	nr_pure_se_cache = 0;
	cap_pure_se_cache = 0;
}

static unsigned int count_returns_expr_rec(struct expression *e, bool in_stmt_expr,
					   bool *has_se_jump, int depth);

static unsigned int count_returns_rec(struct statement *s, bool in_stmt_expr,
				      bool *has_se_jump, int depth)
{
	if (!s)
		return 0;
	if (depth > 128) {
		*has_se_jump = true;
		return 100;
	}
	switch (s->type) {
	case STMT_RETURN:
		if (in_stmt_expr)
			*has_se_jump = true;
		return 1 + count_returns_expr_rec(s->ret_value, in_stmt_expr,
						  has_se_jump, depth + 1);
	case STMT_COMPOUND: {
		unsigned int c = 0;
		struct statement *sub;
		if (s->args)
			c += count_returns_rec(s->args, in_stmt_expr, has_se_jump, depth + 1);
		FOR_EACH_PTR(s->stmts, sub) {
			c += count_returns_rec(sub, in_stmt_expr, has_se_jump, depth + 1);
		} END_FOR_EACH_PTR(sub);
		return c;
	}
	case STMT_DECLARATION: {
		unsigned int c = 0;
		struct symbol *d;
		FOR_EACH_PTR(s->typedefs, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				c += count_returns_expr_rec(sz, in_stmt_expr,
							    has_se_jump, depth + 1);
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
		} END_FOR_EACH_PTR(d);
		FOR_EACH_PTR(s->declaration, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				c += count_returns_expr_rec(sz, in_stmt_expr,
							    has_se_jump, depth + 1);
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (d->initializer)
				c += count_returns_expr_rec(d->initializer, in_stmt_expr,
							    has_se_jump, depth + 1);
		} END_FOR_EACH_PTR(d);
		return c;
	}
	case STMT_EXPRESSION:
		return count_returns_expr_rec(s->expression, in_stmt_expr,
					      has_se_jump, depth + 1);
	case STMT_IF:
		return count_returns_expr_rec(s->if_conditional, in_stmt_expr,
					      has_se_jump, depth + 1) +
		       count_returns_rec(s->if_true, in_stmt_expr, has_se_jump, depth + 1) +
		       count_returns_rec(s->if_false, in_stmt_expr, has_se_jump, depth + 1);
	case STMT_ITERATOR: {
		unsigned int c = 0;
		struct symbol *d;
		FOR_EACH_PTR(s->iterator_syms, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				c += count_returns_expr_rec(sz, in_stmt_expr,
							    has_se_jump, depth + 1);
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (d->initializer)
				c += count_returns_expr_rec(d->initializer, in_stmt_expr,
							    has_se_jump, depth + 1);
		} END_FOR_EACH_PTR(d);
		c += count_returns_rec(s->iterator_pre_statement, in_stmt_expr,
				       has_se_jump, depth + 1);
		c += count_returns_expr_rec(s->iterator_pre_condition, in_stmt_expr,
					    has_se_jump, depth + 1);
		c += count_returns_rec(s->iterator_statement, in_stmt_expr,
				       has_se_jump, depth + 1);
		c += count_returns_rec(s->iterator_post_statement, in_stmt_expr,
				       has_se_jump, depth + 1);
		c += count_returns_expr_rec(s->iterator_post_condition, in_stmt_expr,
					    has_se_jump, depth + 1);
		return c;
	}
	case STMT_SWITCH:
		return count_returns_expr_rec(s->switch_expression, in_stmt_expr,
					      has_se_jump, depth + 1) +
		       count_returns_rec(s->switch_statement, in_stmt_expr,
					 has_se_jump, depth + 1);
	case STMT_CASE:
		return count_returns_rec(s->case_statement, in_stmt_expr,
					 has_se_jump, depth + 1);
	case STMT_LABEL:
		return count_returns_rec(s->label_statement, in_stmt_expr,
					 has_se_jump, depth + 1);
	case STMT_GOTO:
		if (in_stmt_expr)
			*has_se_jump = true;
		if (!s->goto_label)
			return count_returns_expr_rec(s->goto_expression, in_stmt_expr,
						      has_se_jump, depth + 1);
		return 0;
	case STMT_ASM: {
		unsigned int c = 0;
		struct asm_operand *op;
		if (in_stmt_expr && s->asm_labels)
			*has_se_jump = true;
		FOR_EACH_PTR(s->asm_outputs, op) {
			c += count_returns_expr_rec(op->expr, in_stmt_expr,
						    has_se_jump, depth + 1);
		} END_FOR_EACH_PTR(op);
		FOR_EACH_PTR(s->asm_inputs, op) {
			c += count_returns_expr_rec(op->expr, in_stmt_expr,
						    has_se_jump, depth + 1);
		} END_FOR_EACH_PTR(op);
		return c;
	}
	default:
		return 0;
	}
}

static unsigned int count_returns_expr_rec(struct expression *e, bool in_stmt_expr,
					   bool *has_se_jump, int depth)
{
	if (!e)
		return 0;
	if (depth > 128) {
		*has_se_jump = true;
		return 100;
	}
	unsigned int c = 0;
	if (e->ts_has_prov) {
		struct ts_expr_prov *prov = expr_ts_prov_lookup(e);
		if (prov) {
			if (e->type == EXPR_VALUE)
				return count_returns_expr_rec(prov->orig_base, in_stmt_expr,
							      has_se_jump, depth + 1) +
				       count_returns_expr_rec(prov->orig_index, in_stmt_expr,
							      has_se_jump, depth + 1);
			if ((e->ts_is_member_deref || e->ts_is_addrof ||
			     e->ts_is_array_decay || e->ts_is_fn_decay) &&
			    prov->orig_base)
				return count_returns_expr_rec(prov->orig_base, in_stmt_expr,
							      has_se_jump, depth + 1);
		}
	}
	switch (e->type) {
	case EXPR_PREOP: {
		struct symbol *cl_sym = anon_compound_literal_sym(e);
		if (cl_sym) {
			struct expression_list *vlas = NULL;
			struct expression *sz;
			ts_collect_type_vla_exprs(cl_sym, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				c += count_returns_expr_rec(sz, in_stmt_expr,
							    has_se_jump, depth + 1);
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (cl_sym->initializer)
				c += count_returns_expr_rec(cl_sym->initializer, in_stmt_expr,
							    has_se_jump, depth + 1);
		} else {
			c += count_returns_expr_rec(e->unop, in_stmt_expr,
						    has_se_jump, depth + 1);
		}
		return c;
	}
	case EXPR_POSTOP:
		return c + count_returns_expr_rec(e->unop, in_stmt_expr,
						  has_se_jump, depth + 1);
	case EXPR_BINOP:
	case EXPR_ASSIGNMENT:
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
	case EXPR_COMMA:
		return c + count_returns_expr_rec(e->left, in_stmt_expr,
						  has_se_jump, depth + 1) +
		       count_returns_expr_rec(e->right, in_stmt_expr,
					      has_se_jump, depth + 1);
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		if (e->type != EXPR_IMPLIED_CAST && e->cast_type) {
			struct expression_list *vlas = NULL;
			struct expression *sz;
			ts_collect_type_vla_exprs(e->cast_type, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				c += count_returns_expr_rec(sz, in_stmt_expr,
							    has_se_jump, depth + 1);
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
		}
		return c + count_returns_expr_rec(e->cast_expression, in_stmt_expr,
						  has_se_jump, depth + 1);
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		c += count_returns_expr_rec(e->conditional, in_stmt_expr,
					    has_se_jump, depth + 1);
		if (e->cond_true)
			c += count_returns_expr_rec(e->cond_true, in_stmt_expr,
						    has_se_jump, depth + 1);
		c += count_returns_expr_rec(e->cond_false, in_stmt_expr,
					    has_se_jump, depth + 1);
		return c;
	case EXPR_CALL: {
		struct expression *arg;
		if (ts_is_unevaluated_builtin_call(e))
			return c;
		c += count_returns_expr_rec(e->fn, in_stmt_expr, has_se_jump, depth + 1);
		FOR_EACH_PTR(e->args, arg) {
			c += count_returns_expr_rec(arg, in_stmt_expr, has_se_jump, depth + 1);
		} END_FOR_EACH_PTR(arg);
		return c;
	}
	case EXPR_STATEMENT:
		return c + count_returns_rec(e->statement, true, has_se_jump, depth + 1);
	case EXPR_SLICE:
		return c + count_returns_expr_rec(e->base, in_stmt_expr,
						  has_se_jump, depth + 1);
	case EXPR_INITIALIZER: {
		struct expression *sub;
		FOR_EACH_PTR(e->expr_list, sub) {
			c += count_returns_expr_rec(sub, in_stmt_expr, has_se_jump, depth + 1);
		} END_FOR_EACH_PTR(sub);
		return c;
	}
	case EXPR_POS:
		return c + count_returns_expr_rec(e->init_expr, in_stmt_expr,
						  has_se_jump, depth + 1);
	case EXPR_IDENTIFIER:
		return c + count_returns_expr_rec(e->ident_expression, in_stmt_expr,
						  has_se_jump, depth + 1);
	case EXPR_INDEX:
		return c + count_returns_expr_rec(e->idx_expression, in_stmt_expr,
						  has_se_jump, depth + 1);
	default:
		return c;
	}
}

static struct statement *unwrap_single_return(struct statement *s)
{
	while (s && s->type == STMT_COMPOUND) {
		if (ptr_list_size((struct ptr_list *)s->stmts) != 1)
			return NULL;
		s = first_ptr_list((struct ptr_list *)s->stmts);
	}
	if (s && s->type == STMT_RETURN && s->ret_value)
		return s;
	return NULL;
}

static bool expr_has_ts_call_effects_rec(struct expression *e, int depth);

static bool cleanup_expr_has_ts_effects(struct expression *cl_expr, int depth)
{
	if (!cl_expr)
		return false;
	if (cl_expr->type == EXPR_CALL)
		return expr_has_ts_call_effects_rec(cl_expr, depth + 1);
	struct expression *e = cl_expr;
	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if ((e->ts_is_fn_decay || e->ts_is_addrof) && expr_ts_orig_base(e)) {
			e = expr_ts_orig_base(e);
			continue;
		}
		break;
	}
	struct symbol *callee = NULL;
	if (e && e->type == EXPR_SYMBOL)
		callee = e->symbol;
	else if (e && e->type == EXPR_PREOP && e->op == '*' && e->ts_is_lval_deref &&
		 e->unop && e->unop->type == EXPR_SYMBOL)
		callee = e->unop->symbol;
	if (!callee || ts_has_call_effects(callee))
		return true;
	return expr_has_ts_call_effects_rec(cl_expr, depth + 1);
}

static bool stmt_has_ts_call_effects_rec(struct statement *s, int depth)
{
	if (!s)
		return false;
	if (depth > 128)
		return true;
	switch (s->type) {
	case STMT_COMPOUND: {
		struct statement *sub;
		if (s->args && stmt_has_ts_call_effects_rec(s->args, depth + 1))
			return true;
		FOR_EACH_PTR(s->stmts, sub) {
			if (stmt_has_ts_call_effects_rec(sub, depth + 1))
				return true;
		} END_FOR_EACH_PTR(sub);
		return false;
	}
	case STMT_DECLARATION: {
		struct symbol *d;
		FOR_EACH_PTR(s->typedefs, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool vla_eff = false;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_has_ts_call_effects_rec(sz, depth + 1)) {
					vla_eff = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (vla_eff)
				return true;
		} END_FOR_EACH_PTR(d);
		FOR_EACH_PTR(s->declaration, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool vla_eff = false;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_has_ts_call_effects_rec(sz, depth + 1)) {
					vla_eff = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (vla_eff)
				return true;
			if (d->cleanup && cleanup_expr_has_ts_effects(d->cleanup, depth + 1))
				return true;
			if (d->initializer && expr_has_ts_call_effects_rec(d->initializer, depth + 1))
				return true;
		} END_FOR_EACH_PTR(d);
		return false;
	}
	case STMT_EXPRESSION:
		return expr_has_ts_call_effects_rec(s->expression, depth + 1);
	case STMT_RETURN:
		return expr_has_ts_call_effects_rec(s->ret_value, depth + 1);
	case STMT_IF:
		return expr_has_ts_call_effects_rec(s->if_conditional, depth + 1) ||
		       stmt_has_ts_call_effects_rec(s->if_true, depth + 1) ||
		       stmt_has_ts_call_effects_rec(s->if_false, depth + 1);
	case STMT_ITERATOR: {
		struct symbol *d;
		FOR_EACH_PTR(s->iterator_syms, d) {
			if (!d)
				continue;
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool vla_eff = false;
			ts_collect_type_vla_exprs(d, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_has_ts_call_effects_rec(sz, depth + 1)) {
					vla_eff = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (vla_eff)
				return true;
			if (d->cleanup && cleanup_expr_has_ts_effects(d->cleanup, depth + 1))
				return true;
			if (d->initializer &&
			    expr_has_ts_call_effects_rec(d->initializer, depth + 1))
				return true;
		} END_FOR_EACH_PTR(d);
		return stmt_has_ts_call_effects_rec(s->iterator_pre_statement, depth + 1) ||
		       expr_has_ts_call_effects_rec(s->iterator_pre_condition, depth + 1) ||
		       stmt_has_ts_call_effects_rec(s->iterator_statement, depth + 1) ||
		       stmt_has_ts_call_effects_rec(s->iterator_post_statement, depth + 1) ||
		       expr_has_ts_call_effects_rec(s->iterator_post_condition, depth + 1);
	}
	case STMT_SWITCH:
		return expr_has_ts_call_effects_rec(s->switch_expression, depth + 1) ||
		       stmt_has_ts_call_effects_rec(s->switch_statement, depth + 1);
	case STMT_CASE:
		return stmt_has_ts_call_effects_rec(s->case_statement, depth + 1);
	case STMT_LABEL:
		return stmt_has_ts_call_effects_rec(s->label_statement, depth + 1);
	case STMT_GOTO:
		return !s->goto_label && expr_has_ts_call_effects_rec(s->goto_expression, depth + 1);
	case STMT_ASM: {
		struct asm_operand *op;
		FOR_EACH_PTR(s->asm_outputs, op) {
			if (expr_has_ts_call_effects_rec(op->expr, depth + 1))
				return true;
		} END_FOR_EACH_PTR(op);
		FOR_EACH_PTR(s->asm_inputs, op) {
			if (expr_has_ts_call_effects_rec(op->expr, depth + 1))
				return true;
		} END_FOR_EACH_PTR(op);
		return false;
	}
	default:
		return false;
	}
}

static bool expr_has_ts_call_effects_rec(struct expression *e, int depth)
{
	if (!e)
		return false;
	if (depth > 128)
		return true;
	if (e->type == EXPR_CALL) {
		if (ts_is_unevaluated_builtin_call(e))
			return false;
		struct symbol *callee = ts_get_call_decl(e);
		if (!callee || ts_has_call_effects(callee))
			return true;
		struct expression *arg;
		FOR_EACH_PTR(e->args, arg) {
			if (expr_has_ts_call_effects_rec(arg, depth + 1))
				return true;
		} END_FOR_EACH_PTR(arg);
		return expr_has_ts_call_effects_rec(e->fn, depth + 1);
	}
	if (e->ts_has_prov) {
		struct ts_expr_prov *prov = expr_ts_prov_lookup(e);
		if (prov) {
			if (e->type == EXPR_VALUE)
				return expr_has_ts_call_effects_rec(prov->orig_base, depth + 1) ||
				       expr_has_ts_call_effects_rec(prov->orig_index, depth + 1);
			if ((e->ts_is_member_deref || e->ts_is_addrof ||
			     e->ts_is_array_decay || e->ts_is_fn_decay) &&
			    prov->orig_base)
				return expr_has_ts_call_effects_rec(prov->orig_base, depth + 1);
		}
	}
	switch (e->type) {
	case EXPR_PREOP: {
		struct symbol *cl_sym = anon_compound_literal_sym(e);
		if (cl_sym) {
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool vla_eff = false;
			ts_collect_type_vla_exprs(cl_sym, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_has_ts_call_effects_rec(sz, depth + 1)) {
					vla_eff = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (vla_eff)
				return true;
			return cl_sym->initializer &&
			       expr_has_ts_call_effects_rec(cl_sym->initializer, depth + 1);
		}
		return expr_has_ts_call_effects_rec(e->unop, depth + 1);
	}
	case EXPR_POSTOP:
		return expr_has_ts_call_effects_rec(e->unop, depth + 1);
	case EXPR_BINOP:
	case EXPR_ASSIGNMENT:
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
	case EXPR_COMMA:
		return expr_has_ts_call_effects_rec(e->left, depth + 1) ||
		       expr_has_ts_call_effects_rec(e->right, depth + 1);
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		if (e->type != EXPR_IMPLIED_CAST && e->cast_type) {
			struct expression_list *vlas = NULL;
			struct expression *sz;
			bool vla_eff = false;
			ts_collect_type_vla_exprs(e->cast_type, true, &vlas);
			FOR_EACH_PTR(vlas, sz) {
				if (expr_has_ts_call_effects_rec(sz, depth + 1)) {
					vla_eff = true;
					break;
				}
			} END_FOR_EACH_PTR(sz);
			free_ptr_list(&vlas);
			if (vla_eff)
				return true;
		}
		return expr_has_ts_call_effects_rec(e->cast_expression, depth + 1);
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		return expr_has_ts_call_effects_rec(e->conditional, depth + 1) ||
		       (e->cond_true && expr_has_ts_call_effects_rec(e->cond_true, depth + 1)) ||
		       expr_has_ts_call_effects_rec(e->cond_false, depth + 1);
	case EXPR_STATEMENT:
		return stmt_has_ts_call_effects_rec(e->statement, depth + 1);
	case EXPR_SLICE:
		return expr_has_ts_call_effects_rec(e->base, depth + 1);
	case EXPR_INITIALIZER: {
		struct expression *sub;
		FOR_EACH_PTR(e->expr_list, sub) {
			if (expr_has_ts_call_effects_rec(sub, depth + 1))
				return true;
		} END_FOR_EACH_PTR(sub);
		return false;
	}
	case EXPR_POS:
		return expr_has_ts_call_effects_rec(e->init_expr, depth + 1);
	case EXPR_IDENTIFIER:
		return expr_has_ts_call_effects_rec(e->ident_expression, depth + 1);
	case EXPR_INDEX:
		return expr_has_ts_call_effects_rec(e->idx_expression, depth + 1);
	default:
		return false;
	}
}

static struct ts_trivial_inline *analyze_trivial_inline_body(struct symbol *def_fn)
{
	struct symbol *fn_t = ts_get_callable_fn(def_fn);
	if (!fn_t)
		return NULL;
	if (!(def_fn->ctype.modifiers & (MOD_INLINE | MOD_CONSTEXPR)) &&
	    !(fn_t->ctype.modifiers & (MOD_INLINE | MOD_CONSTEXPR)))
		return NULL;
	if (sym_is_weak_any_decl(def_fn) || fn_t->variadic || fn_t->kr_args)
		return NULL;
	if (def_fn->ts_had_error ||
	    ts_has_call_effects(def_fn) ||
	    ts_attr_list_has(ts_get_decl_attrs(def_fn), TS_ATTR_NO_THREAD_SAFETY_ANALYSIS))
		return NULL;

	/* Evaluate unevaluated inline function body before inspecting it */
	if (!fn_t->stmt && fn_t->inline_stmt) {
		if (!ts_evaluate_inline_muted(def_fn)) {
			def_fn->ts_had_error = 1;
			return NULL;
		}
	}
	struct statement *body = fn_t->stmt;
	if (!body || body->type != STMT_COMPOUND)
		return NULL;

	struct symbol *p;
	FOR_EACH_PTR(fn_t->arguments, p) {
		if (!p || (p->ctype.modifiers & MOD_VOLATILE))
			return NULL;
	} END_FOR_EACH_PTR(p);

	/* Collect non-empty statements in body (sparse may keep empty statements) */
	struct statement *stmts[4];
	unsigned int nstmts = 0;
	struct statement *s;
	FOR_EACH_PTR(body->stmts, s) {
		if (!s || s->type == STMT_NONE)
			continue;
		if (nstmts >= 3)
			return NULL;
		stmts[nstmts++] = s;
	} END_FOR_EACH_PTR(s);
	if (nstmts == 0 || nstmts > 2)
		return NULL;

	if (stmt_has_ts_call_effects_rec(body, 0))
		return NULL;

	struct symbol **esc = NULL, **mod = NULL;
	unsigned int nesc = 0, nmod = 0;
	bool depth_exceeded = false;
	scan_trylock_vars_opts(body, NULL, true, &esc, &nesc, &mod, &nmod, &depth_exceeded);
	if (depth_exceeded) {
		free(esc);
		free(mod);
		return NULL;
	}

	FOR_EACH_PTR(fn_t->arguments, p) {
		if (sym_vec_has(esc, nesc, p) || sym_vec_has(mod, nmod, p)) {
			free(esc);
			free(mod);
			return NULL;
		}
	} END_FOR_EACH_PTR(p);
	free(mod);

	bool has_se_jump = false;
	unsigned int nrets = count_returns_rec(body, false, &has_se_jump, 0);
	if (has_se_jump) {
		free(esc);
		return NULL;
	}
	if (nrets == 1 && stmts[nstmts - 1]->type == STMT_RETURN &&
	    stmts[nstmts - 1]->ret_value) {
		bool lead_jump = false;
		bool lead_ok = (nstmts == 1 ||
				(count_returns_rec(stmts[0], true, &lead_jump, 0) == 0 &&
				 !lead_jump));
		if (lead_ok) {
			struct ts_trivial_inline *info = ts_xcalloc(1, sizeof(*info));
			info->def_fn = def_fn;
			info->single_ret = stmts[nstmts - 1]->ret_value;
			info->callee_escaped = esc;
			info->nr_callee_escaped = nesc;
			info->identity_param = -2;
			return info;
		}
	} else if (nrets == 2) {
		if (nstmts == 1 && stmts[0]->type == STMT_IF &&
		    stmts[0]->if_conditional && stmts[0]->if_false) {
			struct statement *tr = unwrap_single_return(stmts[0]->if_true);
			struct statement *fr = unwrap_single_return(stmts[0]->if_false);
			if (tr && fr) {
				struct ts_trivial_inline *info = ts_xcalloc(1, sizeof(*info));
				info->def_fn = def_fn;
				info->cond_expr = stmts[0]->if_conditional;
				info->then_ret = tr->ret_value;
				info->else_ret = fr->ret_value;
				info->callee_escaped = esc;
				info->nr_callee_escaped = nesc;
				info->identity_param = -2;
				return info;
			}
		} else if (nstmts == 2 && stmts[0]->type == STMT_IF &&
			   stmts[0]->if_conditional && !stmts[0]->if_false &&
			   stmts[1]->type == STMT_RETURN && stmts[1]->ret_value) {
			struct statement *tr = unwrap_single_return(stmts[0]->if_true);
			if (tr) {
				struct ts_trivial_inline *info = ts_xcalloc(1, sizeof(*info));
				info->def_fn = def_fn;
				info->cond_expr = stmts[0]->if_conditional;
				info->then_ret = tr->ret_value;
				info->else_ret = stmts[1]->ret_value;
				info->callee_escaped = esc;
				info->nr_callee_escaped = nesc;
				info->identity_param = -2;
				return info;
			}
		}
	}

	free(esc);
	return NULL;
}

struct ts_trivial_inline *ts_lookup_trivial_inline_body(struct expression *call)
{
	struct symbol *callee = ts_get_direct_callee(call);
	if (!callee)
		return NULL;
	struct symbol *def_fn = callee->definition ? callee->definition : callee;
	if (!same_tu_pos(callee->pos, def_fn->pos) ||
	    !stream_in_current_tu(def_fn->pos.stream))
		return NULL;
	struct symbol *fn_t = ts_get_callable_fn(def_fn);
	if (!fn_t || (!fn_t->stmt && !fn_t->inline_stmt) || fn_t->variadic || fn_t->kr_args)
		return NULL;
	if (expression_list_size(call->args) != symbol_list_size(fn_t->arguments))
		return NULL;
	if (sym_is_weak_any_decl(callee) || sym_is_weak_any_decl(def_fn) ||
	    ts_has_call_effects(callee) || ts_has_call_effects(def_fn) ||
	    ts_attr_list_has(ts_get_decl_attrs(callee), TS_ATTR_NO_THREAD_SAFETY_ANALYSIS) ||
	    ts_attr_list_has(ts_get_decl_attrs(def_fn), TS_ATTR_NO_THREAD_SAFETY_ANALYSIS))
		return NULL;

	if (cap_inline_cache) {
		size_t mask = cap_inline_cache - 1;
		size_t h = ts_ptr_hash(def_fn) & mask;
		while (inline_cache[h].def_fn) {
			if (inline_cache[h].def_fn == def_fn)
				return inline_cache[h].body;
			h = (h + 1) & mask;
		}
	}

	struct ts_trivial_inline *body = analyze_trivial_inline_body(def_fn);
	if (nr_inline_cache * 2 >= cap_inline_cache) {
		unsigned int ncap = cap_inline_cache ? cap_inline_cache * 2 : 32;
		struct ts_inline_cache_entry *nt = ts_xcalloc(ncap, sizeof(*nt));
		size_t nmask = ncap - 1;
		for (unsigned int i = 0; i < cap_inline_cache; i++) {
			if (!inline_cache[i].def_fn)
				continue;
			size_t nh = ts_ptr_hash(inline_cache[i].def_fn) & nmask;
			while (nt[nh].def_fn)
				nh = (nh + 1) & nmask;
			nt[nh] = inline_cache[i];
		}
		free(inline_cache);
		inline_cache = nt;
		cap_inline_cache = ncap;
	}
	size_t mask = cap_inline_cache - 1;
	size_t h = ts_ptr_hash(def_fn) & mask;
	while (inline_cache[h].def_fn) {
		if (inline_cache[h].def_fn == def_fn) {
			if (body) {
				free(body->callee_escaped);
				free(body);
			}
			return inline_cache[h].body;
		}
		h = (h + 1) & mask;
	}
	inline_cache[h].def_fn = def_fn;
	inline_cache[h].body = body;
	nr_inline_cache++;
	return body;
}

static bool is_active_inline(const struct ts_analyzer *a, struct symbol *def_fn)
{
	for (unsigned int i = 0; i < a->nr_active_inline_fns; i++) {
		if (a->active_inline_fns[i] == def_fn)
			return true;
	}
	return false;
}

struct ts_trivial_inline *ts_get_trivial_inline_body(struct ts_analyzer *a,
						     struct expression *call)
{
	if (a->inline_expansion_count >= TS_MAX_INLINE_EXPANSIONS) {
		a->inline_hit_cutoff = true;
		return NULL;
	}
	struct ts_trivial_inline *info = ts_lookup_trivial_inline_body(call);
	if (!info || is_active_inline(a, info->def_fn))
		return NULL;
	return info;
}

static bool push_inline_scope(struct ts_analyzer *a, const struct ts_trivial_inline *info)
{
	if (a->nr_active_inline_fns >= 64 ||
	    a->inline_expansion_count >= TS_MAX_INLINE_EXPANSIONS) {
		a->inline_hit_cutoff = true;
		return false;
	}
	a->inline_expansion_count++;
	a->inline_depth++;
	a->active_inline_fns[a->nr_active_inline_fns++] = info->def_fn;
	return true;
}

static void pop_inline_scope(struct ts_analyzer *a)
{
	if (a->nr_active_inline_fns > 0)
		a->nr_active_inline_fns--;
	if (a->inline_depth > 0)
		a->inline_depth--;
}

static struct symbol *inline_param_sym(const struct ts_trivial_inline *info, unsigned int i)
{
	struct symbol *fn_t = ts_get_callable_fn(info->def_fn);
	if (!fn_t)
		return NULL;
	return ts_canonical_sym(ptr_list_nth(fn_t->arguments, (int)i));
}

struct expression *ts_extract_pure_stmt_expr(struct expression *se)
{
	if (!se || se->type != EXPR_STATEMENT)
		return NULL;
	if (cap_pure_se_cache) {
		size_t mask = cap_pure_se_cache - 1;
		size_t h = ts_ptr_hash(se) & mask;
		while (pure_se_cache[h].se) {
			if (pure_se_cache[h].se == se)
				return pure_se_cache[h].inner;
			h = (h + 1) & mask;
		}
	}

	struct expression *res = NULL;
	struct statement *cs = se->statement;
	if (!cs || cs->type != STMT_COMPOUND || !cs->stmts)
		goto cache;

	int n = ptr_list_size((struct ptr_list *)cs->stmts);
	if (n == 0)
		goto cache;
	struct statement *last_s = last_ptr_list((struct ptr_list *)cs->stmts);
	if (!last_s || last_s->type != STMT_EXPRESSION || !last_s->expression)
		goto cache;
	struct expression *last_expr = last_s->expression;

	struct symbol **local_decls = NULL;
	struct expression **local_inits = NULL;
	unsigned int nr_locals = 0, cap_locals = 0;
	bool ok = true;

	int idx = 0;
	struct statement *s;
	FOR_EACH_PTR(cs->stmts, s) {
		if (idx == n - 1)
			break;
		idx++;
		if (!s || s->type == STMT_NONE)
			continue;
		if (s->type == STMT_DECLARATION) {
			struct symbol *d;
			FOR_EACH_PTR(s->typedefs, d) {
				if (!d)
					continue;
				struct expression_list *vlas = NULL;
				ts_collect_type_vla_exprs(d, true, &vlas);
				if (vlas) {
					free_ptr_list(&vlas);
					ok = false;
					break;
				}
			} END_FOR_EACH_PTR(d);
			if (!ok)
				break;
			FOR_EACH_PTR(s->declaration, d) {
				if (!d || !ts_is_local_var(d) ||
				    (d->ctype.modifiers & MOD_VOLATILE) || d->cleanup) {
					ok = false;
					break;
				}
				struct expression_list *vlas = NULL;
				ts_collect_type_vla_exprs(d, true, &vlas);
				if (vlas) {
					free_ptr_list(&vlas);
					ok = false;
					break;
				}
				if (nr_locals == cap_locals) {
					cap_locals = cap_locals ? cap_locals * 2 : 4;
					local_decls = ts_xrealloc(local_decls,
							      cap_locals * sizeof(*local_decls));
					local_inits = ts_xrealloc(local_inits,
							      cap_locals * sizeof(*local_inits));
				}
				local_decls[nr_locals] = ts_canonical_sym(d);
				local_inits[nr_locals] = d->initializer;
				nr_locals++;
			} END_FOR_EACH_PTR(d);
			if (!ok)
				break;
		} else if (s->type != STMT_EXPRESSION) {
			ok = false;
			break;
		}
	} END_FOR_EACH_PTR(s);

	if (ok) {
		struct symbol **esc = NULL, **mod = NULL;
		unsigned int nesc = 0, nmod = 0;
		bool depth_exceeded = false;
		scan_trylock_vars_opts(cs, NULL, true, &esc, &nesc, &mod, &nmod, &depth_exceeded);
		if (!depth_exceeded && nmod == 0) {
			struct symbol *sym = NULL;
			if (ts_unwrap_direct_lval_sym(ts_strip_noop_wrappers(last_expr), &sym)) {
				sym = ts_canonical_sym(sym);
				for (unsigned int i = 0; i < nr_locals; i++) {
					if (local_decls[i] == sym && !sym_vec_has(esc, nesc, sym)) {
						if (local_inits[i] &&
						    !ts_expr_refs_any_var(local_inits[i], local_decls, nr_locals))
							res = local_inits[i];
						goto done_scan;
					}
				}
			}
			if (nr_locals == 0)
				res = last_expr;
		}
done_scan:
		free(esc);
		free(mod);
	}
	free(local_decls);
	free(local_inits);

cache:
	if (nr_pure_se_cache * 2 >= cap_pure_se_cache) {
		unsigned int ncap = cap_pure_se_cache ? cap_pure_se_cache * 2 : 32;
		struct ts_pure_se_entry *nt = ts_xcalloc(ncap, sizeof(*nt));
		size_t nmask = ncap - 1;
		for (unsigned int i = 0; i < cap_pure_se_cache; i++) {
			if (!pure_se_cache[i].se)
				continue;
			size_t nh = ts_ptr_hash(pure_se_cache[i].se) & nmask;
			while (nt[nh].se)
				nh = (nh + 1) & nmask;
			nt[nh] = pure_se_cache[i];
		}
		free(pure_se_cache);
		pure_se_cache = nt;
		cap_pure_se_cache = ncap;
	}
	size_t mask = cap_pure_se_cache - 1;
	size_t h = ts_ptr_hash(se) & mask;
	while (pure_se_cache[h].se) {
		if (pure_se_cache[h].se == se)
			return pure_se_cache[h].inner;
		h = (h + 1) & mask;
	}
	pure_se_cache[h].se = se;
	pure_se_cache[h].inner = res;
	nr_pure_se_cache++;
	return res;
}

static int get_identity_inline_param(struct ts_analyzer *a, struct expression *call)
{
	if (!call || call->type != EXPR_CALL || expression_list_size(call->args) != 1 ||
	    !ts_is_range_trylock_return_type(call->ctype))
		return -1;

	struct ts_trivial_inline *info = ts_lookup_trivial_inline_body(call);
	if (!info)
		return -1;
	struct symbol *fn_t = ts_get_callable_fn(info->def_fn);
	struct symbol *param0 = fn_t ? ptr_list_nth(fn_t->arguments, 0) : NULL;
	struct expression *arg0 = first_expression(call->args);
	struct ts_domain adom, pdom;
	if (!param0 || !arg0 || !arg0->ctype ||
	    !ts_domain_for_scalar(arg0->ctype, &adom) ||
	    !ts_domain_for_scalar(param0, &pdom) ||
	    !param_conversion_is_injective(arg0->ctype, &adom, param0, &pdom))
		return -1;
	if (info->identity_param != -2)
		return info->identity_param;
	if (!ts_get_trivial_inline_body(a, call))
		return -1;

	bool saved_cutoff = a->inline_hit_cutoff;
	a->inline_hit_cutoff = false;
	if (!push_inline_scope(a, info)) {
		a->inline_hit_cutoff |= saved_cutoff;
		return -1;
	}

	int res = -1;
	if (info->single_ret && fn_t && fn_t->stmt && fn_t->stmt->type == STMT_COMPOUND &&
	    ptr_list_size((struct ptr_list *)fn_t->stmt->stmts) == 1 &&
	    symbol_list_size(fn_t->arguments) == 1) {
		struct symbol *param = ptr_list_nth(fn_t->arguments, 0);
		struct expression *unw = ts_skip_value_preserving_wrappers(a, info->single_ret,
									   NULL, false);
		struct symbol *sym = NULL;
		if (param && ts_is_range_trylock_return_type(param) &&
		    ts_unwrap_direct_lval_sym(unw, &sym) &&
		    ts_canonical_sym(sym) == ts_canonical_sym(param))
			res = 0;
	}

	pop_inline_scope(a);
	if (res >= 0 || !a->inline_hit_cutoff)
		info->identity_param = res;
	a->inline_hit_cutoff |= saved_cutoff;
	return res;
}

/*
 * Unwrap a simple assignment expression `lhs = rhs` to `rhs`, adjusting
 * `*ctx_inout` to the pre-assignment vmap context when available so that
 * self-assignments like `r = !r` do not evaluate `rhs` against the
 * post-assignment definition of `r`.
 */
static struct expression *unwrap_assign_rhs(struct ts_analyzer *a,
					    struct expression *assign,
					    unsigned int *ctx_inout)
{
	if (!assign || assign->type != EXPR_ASSIGNMENT || assign->op != '=' ||
	    ts_refers_to_bitfield(assign->left, NULL))
		return NULL;
	if (ctx_inout && *ctx_inout != 0) {
		struct symbol *lsym = NULL;
		if (ts_unwrap_direct_lval_sym(assign->left, &lsym)) {
			unsigned int c = *ctx_inout;
			struct expression *def = ts_vmap_lookup_value_expr(a, lsym, &c);
			if (def == assign->right) {
				*ctx_inout = c;
				return def;
			}
		}
		struct symbol **mvars = NULL;
		unsigned int nmv = 0;
		ts_collect_mod_lval_vars(assign->left, &mvars, &nmv);
		bool self_ref = nmv > 0 && ts_expr_refs_any_var(assign->right, mvars, nmv);
		free(mvars);
		if (self_ref || ts_expr_refs_mod_vars(assign->right, assign->left))
			return NULL;
	}
	return assign->right;
}

struct expression *ts_skip_value_preserving_wrappers(struct ts_analyzer *a, struct expression *e,
						     unsigned int *ctx_inout,
						     bool ignore_side_effects)
{
	for (int guard = 0; guard < 128 && e; guard++) {
		e = ts_strip_noop_wrappers(e);
		if (!e)
			return NULL;
		if (e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
		    e->type == EXPR_IMPLIED_CAST) {
			if (!ts_is_value_preserving_cast(e))
				return e;
			e = e->cast_expression;
			continue;
		}
		struct symbol *sym = NULL;
		if (ts_unwrap_direct_lval_sym(e, &sym)) {
			if (!ctx_inout)
				return e;
			struct expression *def = ts_vmap_lookup_value_expr(a, sym, ctx_inout);
			if (!def)
				return e;
			e = def;
			continue;
		}
		if (e->type == EXPR_ASSIGNMENT && e->op == '=') {
			if (!ignore_side_effects)
				return e;
			struct expression *rhs = unwrap_assign_rhs(a, e, ctx_inout);
			if (!rhs)
				return e;
			e = rhs;
			continue;
		}
		if (e->type == EXPR_STATEMENT) {
			if (ignore_side_effects) {
				struct statement *cs = e->statement;
				if (!cs || cs->type != STMT_COMPOUND || !cs->stmts)
					return e;
				struct statement *last =
					ts_unwrap_labeled_stmt(last_ptr_list((struct ptr_list *)cs->stmts));
				if (!last || last->type != STMT_EXPRESSION)
					return e;
				e = last->expression;
				continue;
			}
			struct expression *inner = ts_extract_pure_stmt_expr(e);
			if (inner) {
				e = inner;
				continue;
			}
			return e;
		}
		if (e->type == EXPR_CALL) {
			if (ts_is_builtin_expect_call(e) && e->args) {
				struct expression *arg0 = first_expression(e->args);
				if (!call_arg_clobbered_by_sibling(e->args, arg0, 0)) {
					e = arg0;
					continue;
				}
				return e;
			}
			int pidx = get_identity_inline_param(a, e);
			if (pidx >= 0) {
				e = ptr_list_nth(e->args, pidx);
				continue;
			}
			return e;
		}
		return e;
	}
	return e;
}

static struct expression *unwrap_value_to_call(struct ts_analyzer *a, struct expression *e,
					       unsigned int *ctx_inout)
{
	struct expression *u = ts_skip_value_preserving_wrappers(a, e, ctx_inout, true);
	return (u && u->type == EXPR_CALL) ? u : NULL;
}

static struct expression *unwrap_trylock_call(struct ts_analyzer *a, struct expression *e,
					      unsigned int *ctx_inout)
{
	struct expression *call = unwrap_value_to_call(a, e, ctx_inout);
	return ts_get_trylock_callee(call) ? call : NULL;
}

static bool is_guaranteed_zero_or_one(struct ts_analyzer *a, struct expression *e,
				      unsigned int ctx_id)
{
	if (!e)
		return false;
	struct ts_int iv;
	if (is_bool_sym(e->ctype))
		return true;
	if (is_int_or_enum_sym(e->ctype) && ts_eval_runtime_const(e, &iv))
		return ts_int_is_zero(iv) || ts_int_eq(iv, ts_int_from_u64(1));

	unsigned int c = ctx_id;
	e = ts_skip_value_preserving_wrappers(a, e, &c, true);
	if (!e)
		return false;
	if (is_bool_sym(e->ctype))
		return true;
	if (is_int_or_enum_sym(e->ctype) && ts_eval_runtime_const(e, &iv))
		return ts_int_is_zero(iv) || ts_int_eq(iv, ts_int_from_u64(1));
	if (e->type == EXPR_CALL) {
		struct ts_trivial_inline *info = ts_get_trivial_inline_body(a, e);
		if (!info || !push_inline_scope(a, info))
			return false;
		bool r;
		if (info->single_ret)
			r = is_guaranteed_zero_or_one(a, info->single_ret, 0);
		else
			r = is_guaranteed_zero_or_one(a, info->then_ret, 0) &&
			    is_guaranteed_zero_or_one(a, info->else_ret, 0);
		pop_inline_scope(a);
		return r;
	}
	if (e->type == EXPR_PREOP && e->op == '!')
		return true;
	if (e->type == EXPR_COMPARE || is_logical_op(e))
		return true;
	return false;
}

/* ========================================================================
 * Value State Operations (ts_val_state)
 * ======================================================================== */

void ts_val_state_init(struct ts_val_state *s)
{
	memset(s, 0, sizeof(*s));
}

void ts_val_state_free(struct ts_val_state *s)
{
	if (!s)
		return;
	for (unsigned int i = 0; i < s->nr_var_ranges; i++)
		ts_rs_free(&s->var_ranges[i].range);
	free(s->var_ranges);
	for (unsigned int i = 0; i < s->nr_expr_ranges; i++)
		ts_rs_free(&s->expr_ranges[i].range);
	free(s->expr_ranges);
	free(s->sc_ops);
	free(s->acquired_attrs);
	free(s->consumed_attrs);
	for (unsigned int i = 0; i < s->nr_mat_attr_cov; i++)
		ts_rs_free(&s->mat_attr_cov[i].covered);
	free(s->mat_attr_cov);
	free(s->discarded_calls);
	free(s->unmat_defs);
	for (unsigned int i = 0; i < s->nr_overwritten_defs; i++)
		if (s->overwritten_defs[i].has_allowed)
			ts_rs_free(&s->overwritten_defs[i].allowed);
	free(s->overwritten_defs);
	free(s->deref_nonnull);
	memset(s, 0, sizeof(*s));
}

struct ts_val_state ts_val_state_clone(const struct ts_val_state *s)
{
	struct ts_val_state out;
	ts_val_state_init(&out);
	out.infeasible = s->infeasible;

	if (s->nr_var_ranges) {
		out.var_ranges = ts_xmalloc(s->nr_var_ranges * sizeof(*out.var_ranges));
		out.nr_var_ranges = out.cap_var_ranges = s->nr_var_ranges;
		for (unsigned int i = 0; i < s->nr_var_ranges; i++) {
			out.var_ranges[i].var = s->var_ranges[i].var;
			out.var_ranges[i].range = ts_rs_clone(&s->var_ranges[i].range);
		}
	}
	if (s->nr_expr_ranges) {
		out.expr_ranges = ts_xmalloc(s->nr_expr_ranges * sizeof(*out.expr_ranges));
		out.nr_expr_ranges = out.cap_expr_ranges = s->nr_expr_ranges;
		for (unsigned int i = 0; i < s->nr_expr_ranges; i++) {
			out.expr_ranges[i].expr = s->expr_ranges[i].expr;
			out.expr_ranges[i].range = ts_rs_clone(&s->expr_ranges[i].range);
		}
	}
	if (s->nr_sc_ops) {
		out.sc_ops = ts_xmalloc(ts_pow2_cap(s->nr_sc_ops) * sizeof(*out.sc_ops));
		memcpy(out.sc_ops, s->sc_ops, s->nr_sc_ops * sizeof(*out.sc_ops));
		out.nr_sc_ops = s->nr_sc_ops;
	}
	if (s->nr_acquired_attrs) {
		out.acquired_attrs = ts_xmalloc(ts_pow2_cap(s->nr_acquired_attrs) *
					    sizeof(*out.acquired_attrs));
		memcpy(out.acquired_attrs, s->acquired_attrs,
		       s->nr_acquired_attrs * sizeof(*out.acquired_attrs));
		out.nr_acquired_attrs = s->nr_acquired_attrs;
	}
	if (s->nr_consumed_attrs) {
		out.consumed_attrs = ts_xmalloc(ts_pow2_cap(s->nr_consumed_attrs) *
					    sizeof(*out.consumed_attrs));
		memcpy(out.consumed_attrs, s->consumed_attrs,
		       s->nr_consumed_attrs * sizeof(*out.consumed_attrs));
		out.nr_consumed_attrs = s->nr_consumed_attrs;
	}
	if (s->nr_mat_attr_cov) {
		out.mat_attr_cov = ts_xmalloc(ts_pow2_cap(s->nr_mat_attr_cov) *
					      sizeof(*out.mat_attr_cov));
		for (unsigned int i = 0; i < s->nr_mat_attr_cov; i++) {
			out.mat_attr_cov[i].call = s->mat_attr_cov[i].call;
			out.mat_attr_cov[i].attr = s->mat_attr_cov[i].attr;
			out.mat_attr_cov[i].covered = ts_rs_clone(&s->mat_attr_cov[i].covered);
		}
		out.nr_mat_attr_cov = s->nr_mat_attr_cov;
	}
	if (s->nr_discarded_calls) {
		out.discarded_calls = ts_xmalloc(ts_pow2_cap(s->nr_discarded_calls) *
					     sizeof(*out.discarded_calls));
		memcpy(out.discarded_calls, s->discarded_calls,
		       s->nr_discarded_calls * sizeof(*out.discarded_calls));
		out.nr_discarded_calls = s->nr_discarded_calls;
	}
	if (s->nr_unmat_defs) {
		out.unmat_defs = ts_xmalloc(ts_pow2_cap(s->nr_unmat_defs) * sizeof(*out.unmat_defs));
		memcpy(out.unmat_defs, s->unmat_defs, s->nr_unmat_defs * sizeof(*out.unmat_defs));
		out.nr_unmat_defs = s->nr_unmat_defs;
	}
	if (s->nr_overwritten_defs) {
		out.overwritten_defs = ts_xmalloc(ts_pow2_cap(s->nr_overwritten_defs) *
					      sizeof(*out.overwritten_defs));
		out.nr_overwritten_defs = s->nr_overwritten_defs;
		for (unsigned int i = 0; i < s->nr_overwritten_defs; i++) {
			out.overwritten_defs[i] = s->overwritten_defs[i];
			if (s->overwritten_defs[i].has_allowed)
				out.overwritten_defs[i].allowed =
					ts_rs_clone(&s->overwritten_defs[i].allowed);
		}
	}
	if (s->nr_deref_nonnull) {
		out.deref_nonnull = ts_xmalloc(ts_pow2_cap(s->nr_deref_nonnull) *
					   sizeof(*out.deref_nonnull));
		memcpy(out.deref_nonnull, s->deref_nonnull,
		       s->nr_deref_nonnull * sizeof(*out.deref_nonnull));
		out.nr_deref_nonnull = s->nr_deref_nonnull;
	}
	return out;
}

void ts_val_state_set_var(struct ts_val_state *s, struct symbol *var, struct ts_range_set r)
{
	var = ts_canonical_sym(var);
	for (unsigned int i = 0; i < s->nr_var_ranges; i++) {
		if (s->var_ranges[i].var == var) {
			ts_rs_free(&s->var_ranges[i].range);
			s->var_ranges[i].range = r;
			return;
		}
	}
	if (s->nr_var_ranges == s->cap_var_ranges) {
		s->cap_var_ranges = s->cap_var_ranges ? s->cap_var_ranges * 2 : 8;
		s->var_ranges = ts_xrealloc(s->var_ranges, s->cap_var_ranges * sizeof(*s->var_ranges));
	}
	s->var_ranges[s->nr_var_ranges].var = var;
	s->var_ranges[s->nr_var_ranges].range = r;
	s->nr_var_ranges++;
}

struct ts_range_set *ts_val_state_find_var(struct ts_val_state *s, struct symbol *var)
{
	var = ts_canonical_sym(var);
	for (unsigned int i = 0; i < s->nr_var_ranges; i++) {
		if (s->var_ranges[i].var == var)
			return &s->var_ranges[i].range;
	}
	return NULL;
}

const struct ts_range_set *ts_val_state_find_var_const(const struct ts_val_state *s,
						       struct symbol *var)
{
	var = ts_canonical_sym(var);
	for (unsigned int i = 0; i < s->nr_var_ranges; i++) {
		if (s->var_ranges[i].var == var)
			return &s->var_ranges[i].range;
	}
	return NULL;
}

void ts_val_state_erase_var(struct ts_val_state *s, struct symbol *var)
{
	var = ts_canonical_sym(var);
	for (unsigned int i = 0; i < s->nr_var_ranges; i++) {
		if (s->var_ranges[i].var == var) {
			ts_rs_free(&s->var_ranges[i].range);
			s->var_ranges[i] = s->var_ranges[--s->nr_var_ranges];
			return;
		}
	}
}

void ts_val_state_set_expr(struct ts_val_state *s, struct expression *e, struct ts_range_set r)
{
	for (unsigned int i = 0; i < s->nr_expr_ranges; i++) {
		if (s->expr_ranges[i].expr == e) {
			ts_rs_free(&s->expr_ranges[i].range);
			s->expr_ranges[i].range = r;
			return;
		}
	}
	if (s->nr_expr_ranges == s->cap_expr_ranges) {
		s->cap_expr_ranges = s->cap_expr_ranges ? s->cap_expr_ranges * 2 : 8;
		s->expr_ranges = ts_xrealloc(s->expr_ranges,
					 s->cap_expr_ranges * sizeof(*s->expr_ranges));
	}
	s->expr_ranges[s->nr_expr_ranges].expr = e;
	s->expr_ranges[s->nr_expr_ranges].range = r;
	s->nr_expr_ranges++;
}

struct ts_range_set *ts_val_state_find_expr(struct ts_val_state *s, struct expression *e)
{
	for (unsigned int i = 0; i < s->nr_expr_ranges; i++) {
		if (s->expr_ranges[i].expr == e)
			return &s->expr_ranges[i].range;
	}
	return NULL;
}

const struct ts_range_set *ts_val_state_find_expr_const(const struct ts_val_state *s,
							struct expression *e)
{
	for (unsigned int i = 0; i < s->nr_expr_ranges; i++) {
		if (s->expr_ranges[i].expr == e)
			return &s->expr_ranges[i].range;
	}
	return NULL;
}

void ts_val_state_erase_expr(struct ts_val_state *s, struct expression *e)
{
	for (unsigned int i = 0; i < s->nr_expr_ranges; i++) {
		if (s->expr_ranges[i].expr == e) {
			ts_rs_free(&s->expr_ranges[i].range);
			s->expr_ranges[i] = s->expr_ranges[--s->nr_expr_ranges];
			return;
		}
	}
}

bool ts_val_state_has_acquired(const struct ts_val_state *s, struct expression *call,
			       const struct ts_attr *attr)
{
	for (unsigned int i = 0; i < s->nr_acquired_attrs; i++) {
		if (s->acquired_attrs[i].call == call && s->acquired_attrs[i].attr == attr)
			return true;
	}
	return false;
}

void ts_val_state_add_acquired(struct ts_val_state *s, struct expression *call,
			       const struct ts_attr *attr)
{
	if (ts_val_state_has_acquired(s, call, attr))
		return;
	s->acquired_attrs = ts_pow2_grow_buf(s->acquired_attrs, s->nr_acquired_attrs,
					     sizeof(*s->acquired_attrs));
	s->acquired_attrs[s->nr_acquired_attrs].call = call;
	s->acquired_attrs[s->nr_acquired_attrs].attr = attr;
	s->nr_acquired_attrs++;
}

static void add_consumed_key_nodup(struct ts_consumed_key **arr, unsigned int *nr,
				   struct ts_consumed_key k)
{
	int replace_idx = -1;
	for (unsigned int i = 0; i < *nr; i++) {
		if ((*arr)[i].call != k.call || (*arr)[i].attr != k.attr)
			continue;
		if ((*arr)[i].cap_idx == TS_CONSUMED_ALL_CAPS ||
		    (k.cap_idx != TS_CONSUMED_ALL_CAPS && (*arr)[i].cap_idx == k.cap_idx))
			return;
		if (k.cap_idx == TS_CONSUMED_ALL_CAPS) {
			if (replace_idx < 0) {
				(*arr)[i].cap_idx = TS_CONSUMED_ALL_CAPS;
				replace_idx = (int)i;
			} else {
				(*arr)[i] = (*arr)[--(*nr)];
				i--;
			}
		}
	}
	if (replace_idx >= 0)
		return;
	*arr = ts_pow2_grow_buf(*arr, *nr, sizeof(**arr));
	(*arr)[(*nr)++] = k;
}

bool ts_val_state_has_consumed_cap(const struct ts_val_state *s, struct expression *call,
				   const struct ts_attr *attr, int cap_idx)
{
	for (unsigned int i = 0; i < s->nr_consumed_attrs; i++) {
		if (s->consumed_attrs[i].call == call && s->consumed_attrs[i].attr == attr &&
		    (s->consumed_attrs[i].cap_idx == TS_CONSUMED_ALL_CAPS ||
		     (cap_idx != TS_CONSUMED_ALL_CAPS &&
		      s->consumed_attrs[i].cap_idx == cap_idx)))
			return true;
	}
	return false;
}

bool ts_val_state_has_any_consumed(const struct ts_val_state *s, struct expression *call,
				   const struct ts_attr *attr)
{
	for (unsigned int i = 0; i < s->nr_consumed_attrs; i++) {
		if (s->consumed_attrs[i].call == call && s->consumed_attrs[i].attr == attr)
			return true;
	}
	return false;
}

bool ts_val_state_has_consumed(const struct ts_val_state *s, struct expression *call,
			       const struct ts_attr *attr)
{
	return ts_val_state_has_consumed_cap(s, call, attr, TS_CONSUMED_ALL_CAPS);
}

void ts_val_state_add_consumed_cap(struct ts_val_state *s, struct expression *call,
				   const struct ts_attr *attr, int cap_idx)
{
	add_consumed_key_nodup(&s->consumed_attrs, &s->nr_consumed_attrs,
			       (struct ts_consumed_key){
				       .call = call,
				       .attr = attr,
				       .cap_idx = cap_idx,
			       });
}

void ts_val_state_add_consumed_cap_n(struct ts_val_state *s, struct expression *call,
				     const struct ts_attr *attr, int cap_idx,
				     unsigned int ncaps)
{
	if (cap_idx == TS_CONSUMED_ALL_CAPS || ncaps <= 1) {
		ts_val_state_add_consumed_cap(s, call, attr, TS_CONSUMED_ALL_CAPS);
		return;
	}
	ts_val_state_add_consumed_cap(s, call, attr, cap_idx);
	for (unsigned int i = 0; i < ncaps; i++) {
		if (!ts_val_state_has_consumed_cap(s, call, attr, (int)i))
			return;
	}
	ts_val_state_add_consumed_cap(s, call, attr, TS_CONSUMED_ALL_CAPS);
}

void ts_val_state_add_consumed(struct ts_val_state *s, struct expression *call,
			       const struct ts_attr *attr)
{
	ts_val_state_add_consumed_cap(s, call, attr, TS_CONSUMED_ALL_CAPS);
}

void ts_val_state_add_discarded(struct ts_val_state *s, struct expression *call)
{
	for (unsigned int i = 0; i < s->nr_discarded_calls; i++) {
		if (s->discarded_calls[i] == call)
			return;
	}
	s->discarded_calls = ts_pow2_grow_buf(s->discarded_calls, s->nr_discarded_calls,
					      sizeof(*s->discarded_calls));
	s->discarded_calls[s->nr_discarded_calls++] = call;
}

bool ts_val_state_has_deref_nonnull(const struct ts_val_state *s, struct symbol *var)
{
	var = ts_canonical_sym(var);
	for (unsigned int i = 0; i < s->nr_deref_nonnull; i++) {
		if (s->deref_nonnull[i] == var)
			return true;
	}
	return false;
}

void ts_val_state_add_deref_nonnull(struct ts_val_state *s, struct symbol *var)
{
	var = ts_canonical_sym(var);
	if (ts_val_state_has_deref_nonnull(s, var))
		return;
	s->deref_nonnull = ts_pow2_grow_buf(s->deref_nonnull, s->nr_deref_nonnull,
					    sizeof(*s->deref_nonnull));
	s->deref_nonnull[s->nr_deref_nonnull++] = var;
}

void ts_val_state_erase_deref_nonnull(struct ts_val_state *s, struct symbol *var)
{
	var = ts_canonical_sym(var);
	for (unsigned int i = 0; i < s->nr_deref_nonnull; i++) {
		if (s->deref_nonnull[i] == var) {
			s->deref_nonnull[i] = s->deref_nonnull[--s->nr_deref_nonnull];
			return;
		}
	}
}

static bool expr_contains_in_value_pos(struct expression *root,
				       struct expression *target, int depth)
{
	if (!root || !target || depth > 256)
		return false;
	if (root == target)
		return true;
	if (root->ts_has_prov) {
		struct ts_expr_prov *prov = expr_ts_prov_lookup(root);
		if (prov) {
			if (root->type == EXPR_VALUE)
				return expr_contains_in_value_pos(prov->orig_base, target, depth + 1) ||
				       expr_contains_in_value_pos(prov->orig_index, target, depth + 1);
			if ((root->ts_is_member_deref || root->ts_is_addrof ||
			     root->ts_is_array_decay || root->ts_is_fn_decay) &&
			    prov->orig_base)
				return expr_contains_in_value_pos(prov->orig_base, target, depth + 1);
		}
	}
	switch (root->type) {
	case EXPR_CALL: {
		if (ts_is_unevaluated_builtin_call(root))
			return false;
		if (ts_is_builtin_expect_call(root))
			return root->args &&
			       expr_contains_in_value_pos(first_expression(root->args),
							  target, depth + 1);
		if (expr_contains_in_value_pos(root->fn, target, depth + 1))
			return true;
		struct expression *arg;
		FOR_EACH_PTR(root->args, arg) {
			if (expr_contains_in_value_pos(arg, target, depth + 1))
				return true;
		} END_FOR_EACH_PTR(arg);
		return false;
	}
	case EXPR_PREOP: {
		struct symbol *cl_sym = anon_compound_literal_sym(root);
		if (cl_sym)
			return cl_sym->initializer &&
			       expr_contains_in_value_pos(cl_sym->initializer, target, depth + 1);
		return expr_contains_in_value_pos(root->unop, target, depth + 1);
	}
	case EXPR_POSTOP:
		return expr_contains_in_value_pos(root->unop, target, depth + 1);
	case EXPR_COMMA:
		return expr_contains_in_value_pos(root->right, target, depth + 1);
	case EXPR_ASSIGNMENT:
		if (root->op == '=')
			return expr_contains_in_value_pos(root->right, target, depth + 1);
		return expr_contains_in_value_pos(root->left, target, depth + 1) ||
		       expr_contains_in_value_pos(root->right, target, depth + 1);
	case EXPR_BINOP:
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
		return expr_contains_in_value_pos(root->left, target, depth + 1) ||
		       expr_contains_in_value_pos(root->right, target, depth + 1);
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		return expr_contains_in_value_pos(root->cast_expression, target, depth + 1);
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		return expr_contains_in_value_pos(root->conditional, target, depth + 1) ||
		       (root->cond_true &&
			expr_contains_in_value_pos(root->cond_true, target, depth + 1)) ||
		       expr_contains_in_value_pos(root->cond_false, target, depth + 1);
	case EXPR_STATEMENT: {
		struct expression *inner = ts_extract_pure_stmt_expr(root);
		if (inner)
			return expr_contains_in_value_pos(inner, target, depth + 1);
		struct statement *cs = root->statement;
		if (!cs || cs->type != STMT_COMPOUND || !cs->stmts)
			return false;
		struct statement *last_s =
			ts_unwrap_labeled_stmt(last_ptr_list((struct ptr_list *)cs->stmts));
		if (!last_s || last_s->type != STMT_EXPRESSION || !last_s->expression)
			return false;
		return expr_contains_in_value_pos(last_s->expression, target, depth + 1);
	}
	case EXPR_SLICE:
		return expr_contains_in_value_pos(root->base, target, depth + 1);
	case EXPR_INITIALIZER: {
		struct expression *sub;
		FOR_EACH_PTR(root->expr_list, sub) {
			if (expr_contains_in_value_pos(sub, target, depth + 1))
				return true;
		} END_FOR_EACH_PTR(sub);
		return false;
	}
	case EXPR_POS:
		return expr_contains_in_value_pos(root->init_expr, target, depth + 1);
	case EXPR_IDENTIFIER:
		return expr_contains_in_value_pos(root->ident_expression, target, depth + 1);
	case EXPR_INDEX:
		return expr_contains_in_value_pos(root->idx_expression, target, depth + 1);
	default:
		return false;
	}
}

void ts_val_state_add_overwritten(struct ts_val_state *s, struct ts_overwritten_def def,
				  bool check_unmat)
{
	if (check_unmat) {
		for (unsigned int i = 0; i < s->nr_unmat_defs; i++) {
			if (expr_contains_in_value_pos(s->unmat_defs[i].def_expr,
						       def.def_expr, 0)) {
				if (def.has_allowed)
					ts_rs_free(&def.allowed);
				return;
			}
		}
	}
	for (unsigned int i = 0; i < s->nr_overwritten_defs; i++) {
		struct ts_overwritten_def *ex = &s->overwritten_defs[i];
		if (ex->def_expr != def.def_expr)
			continue;
		ex->from_earlier_iter |= def.from_earlier_iter;
		if (!ex->has_allowed || !def.has_allowed ||
		    unwrap_node(ex->type) != unwrap_node(def.type)) {
			if (ex->has_allowed)
				ts_rs_free(&ex->allowed);
			ex->has_allowed = false;
		} else {
			struct ts_range_set u = ts_rs_union(&ex->allowed, &def.allowed);
			ts_rs_widen(&u, TS_MAX_STATE_RANGE_INTERVALS);
			ts_rs_free(&ex->allowed);
			ex->allowed = u;
		}
		if (def.has_allowed)
			ts_rs_free(&def.allowed);
		return;
	}
	s->overwritten_defs = ts_pow2_grow_buf(s->overwritten_defs, s->nr_overwritten_defs,
					       sizeof(*s->overwritten_defs));
	s->overwritten_defs[s->nr_overwritten_defs++] = def;
}

static bool range_covers_type_domain(const struct ts_range_set *r, struct symbol *type)
{
	struct ts_domain dom;
	if (!ts_domain_for_scalar(type, &dom) || r->nr != 1)
		return false;
	return ts_int_cmp(r->ranges[0].lo, dom.lo) <= 0 &&
	       ts_int_cmp(r->ranges[0].hi, dom.hi) >= 0;
}

static bool state_call_attr_impossible(const struct ts_val_state *s,
				       struct expression *call, const struct ts_attr *at)
{
	if (!s || !call || !at)
		return false;
	struct ts_domain cdom = ts_get_trylock_call_domain(call);
	struct ts_range_set succ;
	if (!ts_get_trylock_success_set(at, &cdom, &succ))
		return false;
	if (ts_rs_empty(&succ)) {
		ts_rs_free(&succ);
		return true;
	}

	struct expression *ckey = ts_strip_noop_wrappers(call);
	for (unsigned int i = 0; i < s->nr_discarded_calls; i++) {
		if (ts_strip_noop_wrappers(s->discarded_calls[i]) == ckey) {
			ts_rs_free(&succ);
			return false;
		}
	}
	for (unsigned int i = 0; i < s->nr_overwritten_defs; i++) {
		if (expr_contains_rec(s->overwritten_defs[i].def_expr, call, 0, true)) {
			ts_rs_free(&succ);
			return false;
		}
	}

	const struct ts_range_set *er = ts_val_state_find_expr_const(s, ckey);
	if (er) {
		struct ts_range_set proj = ts_rs_reproject(er, &cdom);
		bool inter = ts_rs_intersects_set(&proj, &succ);
		ts_rs_free(&proj);
		if (!inter) {
			ts_rs_free(&succ);
			return true;
		}
	}

	for (unsigned int i = 0; i < s->nr_unmat_defs; i++) {
		struct symbol *vd = s->unmat_defs[i].var;
		const struct ts_range_set *vr = ts_val_state_find_var_const(s, vd);
		struct ts_domain vdom;
		if (!vr || !ts_domain_for_scalar(vd, &vdom))
			continue;

		struct ts_range_set cr = ts_rs_clone(vr);
		struct expression *e = ts_strip_noop_wrappers(s->unmat_defs[i].def_expr);
		if (!e || !e->ctype) {
			ts_rs_free(&cr);
			continue;
		}
		struct ts_domain edom;
		if (!ts_domain_for_scalar(e->ctype, &edom)) {
			ts_rs_free(&cr);
			continue;
		}
		if (is_bool_sym(vd) && !is_bool_sym(e->ctype)) {
			bool may0 = ts_rs_may_be_zero(&cr);
			bool maynz = ts_rs_may_be_nonzero(&cr);
			ts_rs_free(&cr);
			if (may0 && !maynz) {
				cr = ts_rs_truth(&edom, false);
			} else if (!may0 && maynz) {
				cr = ts_rs_truth(&edom, true);
			} else {
				continue;
			}
		} else if (!ts_domain_eq(&vdom, &edom) &&
			   !(ts_int_cmp(vdom.lo, edom.lo) <= 0 &&
			     ts_int_cmp(vdom.hi, edom.hi) >= 0)) {
			ts_rs_free(&cr);
			continue;
		}

		bool matched = false;
		for (int guard = 0; guard < 32 && e; guard++) {
			e = ts_strip_noop_wrappers(e);
			if (!e)
				break;
			if (e == ckey) {
				matched = true;
				break;
			}
			if (e->type == EXPR_COMPARE && e->ts_is_bool_cast && e->left) {
				bool may0 = ts_rs_may_be_zero(&cr);
				bool maynz = ts_rs_may_be_nonzero(&cr);
				struct ts_domain subdom;
				if (!e->left->ctype ||
				    !ts_domain_for_scalar(e->left->ctype, &subdom))
					break;
				ts_rs_free(&cr);
				if (may0 && !maynz) {
					cr = ts_rs_truth(&subdom, false);
				} else if (!may0 && maynz) {
					cr = ts_rs_truth(&subdom, true);
				} else {
					ts_rs_init(&cr);
					break;
				}
				e = e->left;
				continue;
			}
			if (e->type == EXPR_PREOP && e->op == '!') {
				bool may0 = ts_rs_may_be_zero(&cr);
				bool maynz = ts_rs_may_be_nonzero(&cr);
				struct ts_domain subdom;
				if (!e->unop || !e->unop->ctype ||
				    !ts_domain_for_scalar(e->unop->ctype, &subdom))
					break;
				ts_rs_free(&cr);
				if (may0 && !maynz) {
					cr = ts_rs_truth(&subdom, true);
				} else if (!may0 && maynz) {
					cr = ts_rs_truth(&subdom, false);
				} else {
					ts_rs_init(&cr);
					break;
				}
				e = e->unop;
				continue;
			}
			if (e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
			    e->type == EXPR_IMPLIED_CAST) {
				if (ts_is_value_preserving_cast(e)) {
					e = e->cast_expression;
					continue;
				}
				if (ts_is_bijective_reinterpret_cast(e)) {
					struct ts_domain sdom;
					if (e->cast_expression && e->cast_expression->ctype &&
					    ts_domain_for_scalar(e->cast_expression->ctype, &sdom)) {
						struct expression *arr[1] = { e };
						struct ts_range_set mapped =
							ts_map_backward_bijective(&cr, arr, 1, &sdom);
						ts_rs_free(&cr);
						cr = mapped;
						e = e->cast_expression;
						continue;
					}
				}
				if (is_bool_sym(e->ctype)) {
					bool may0 = ts_rs_may_be_zero(&cr);
					bool maynz = ts_rs_may_be_nonzero(&cr);
					struct ts_domain subdom;
					if (!e->cast_expression || !e->cast_expression->ctype ||
					    !ts_domain_for_scalar(e->cast_expression->ctype, &subdom))
						break;
					ts_rs_free(&cr);
					if (may0 && !maynz) {
						cr = ts_rs_truth(&subdom, false);
					} else if (!may0 && maynz) {
						cr = ts_rs_truth(&subdom, true);
					} else {
						ts_rs_init(&cr);
						break;
					}
					e = e->cast_expression;
					continue;
				}
			}
			break;
		}
		if (matched) {
			struct ts_range_set proj = ts_rs_reproject(&cr, &cdom);
			bool inter = ts_rs_intersects_set(&proj, &succ);
			ts_rs_free(&proj);
			ts_rs_free(&cr);
			if (!inter) {
				ts_rs_free(&succ);
				return true;
			}
		} else {
			ts_rs_free(&cr);
		}
	}

	ts_rs_free(&succ);
	return false;
}

void ts_val_state_union(struct ts_val_state *dst, const struct ts_val_state *src)
{
	if (src->infeasible)
		return;
	if (dst->infeasible) {
		ts_val_state_free(dst);
		*dst = ts_val_state_clone(src);
		return;
	}

	/*
	 * Compute joined acquired_attrs and consumed_attrs BEFORE mutating
	 * dst's var_ranges / expr_ranges / unmat_defs: an attribute acquired
	 * or consumed on one branch stays accounted-for across the join iff
	 * the sibling branch also acquired/consumed it or constrains the call
	 * so that it cannot acquire that attribute.
	 */
	struct ts_acquired_key *new_acq = NULL;
	struct ts_consumed_key *new_cons = NULL;
	unsigned int nr_new_acq = 0, nr_new_cons = 0;
	struct ts_mat_attr_cov *new_cov = NULL;
	unsigned int nr_new_cov = 0;

	for (unsigned int i = 0; i < dst->nr_mat_attr_cov; i++) {
		const struct ts_mat_attr_cov *dc = &dst->mat_attr_cov[i];
		const struct ts_mat_attr_cov *sc = NULL;
		for (unsigned int j = 0; j < src->nr_mat_attr_cov; j++) {
			if (src->mat_attr_cov[j].call == dc->call &&
			    src->mat_attr_cov[j].attr == dc->attr) {
				sc = &src->mat_attr_cov[j];
				break;
			}
		}
		if (sc) {
			struct ts_range_set inter = ts_rs_intersect(&dc->covered, &sc->covered);
			if (!ts_rs_empty(&inter)) {
				new_cov = ts_pow2_grow_buf(new_cov, nr_new_cov, sizeof(*new_cov));
				new_cov[nr_new_cov].call = dc->call;
				new_cov[nr_new_cov].attr = dc->attr;
				new_cov[nr_new_cov].covered = inter;
				nr_new_cov++;
			} else {
				ts_rs_free(&inter);
			}
		} else if (state_call_attr_impossible(src, dc->call, dc->attr)) {
			new_cov = ts_pow2_grow_buf(new_cov, nr_new_cov, sizeof(*new_cov));
			new_cov[nr_new_cov].call = dc->call;
			new_cov[nr_new_cov].attr = dc->attr;
			new_cov[nr_new_cov].covered = ts_rs_clone(&dc->covered);
			nr_new_cov++;
		}
	}
	for (unsigned int j = 0; j < src->nr_mat_attr_cov; j++) {
		const struct ts_mat_attr_cov *sc = &src->mat_attr_cov[j];
		bool in_dst = false;
		for (unsigned int i = 0; i < dst->nr_mat_attr_cov; i++) {
			if (dst->mat_attr_cov[i].call == sc->call &&
			    dst->mat_attr_cov[i].attr == sc->attr) {
				in_dst = true;
				break;
			}
		}
		if (!in_dst && state_call_attr_impossible(dst, sc->call, sc->attr)) {
			new_cov = ts_pow2_grow_buf(new_cov, nr_new_cov, sizeof(*new_cov));
			new_cov[nr_new_cov].call = sc->call;
			new_cov[nr_new_cov].attr = sc->attr;
			new_cov[nr_new_cov].covered = ts_rs_clone(&sc->covered);
			nr_new_cov++;
		}
	}

	for (unsigned int i = 0; i < dst->nr_acquired_attrs; i++) {
		struct ts_acquired_key k = dst->acquired_attrs[i];
		if (ts_val_state_has_acquired(src, k.call, k.attr) ||
		    ts_val_state_has_consumed(src, k.call, k.attr) ||
		    state_call_attr_impossible(src, k.call, k.attr)) {
			new_acq = ts_pow2_grow_buf(new_acq, nr_new_acq, sizeof(*new_acq));
			new_acq[nr_new_acq++] = k;
		}
	}
	for (unsigned int j = 0; j < src->nr_acquired_attrs; j++) {
		struct ts_acquired_key k = src->acquired_attrs[j];
		if (ts_val_state_has_acquired(dst, k.call, k.attr))
			continue;
		if (ts_val_state_has_consumed(dst, k.call, k.attr) ||
		    state_call_attr_impossible(dst, k.call, k.attr)) {
			new_acq = ts_pow2_grow_buf(new_acq, nr_new_acq, sizeof(*new_acq));
			new_acq[nr_new_acq++] = k;
		}
	}
	for (unsigned int i = 0; i < dst->nr_consumed_attrs; i++) {
		struct ts_consumed_key k = dst->consumed_attrs[i];
		if (ts_val_state_has_consumed_cap(src, k.call, k.attr, k.cap_idx) ||
		    state_call_attr_impossible(src, k.call, k.attr))
			add_consumed_key_nodup(&new_cons, &nr_new_cons, k);
	}
	for (unsigned int j = 0; j < src->nr_consumed_attrs; j++) {
		struct ts_consumed_key k = src->consumed_attrs[j];
		if (ts_val_state_has_consumed_cap(dst, k.call, k.attr, k.cap_idx) ||
		    state_call_attr_impossible(dst, k.call, k.attr))
			add_consumed_key_nodup(&new_cons, &nr_new_cons, k);
	}

	/* Handle unmaterialized trylock var defs that differ across paths */
	struct ts_overwritten_def *lost = NULL;
	unsigned int nr_lost = 0, cap_lost = 0;
	for (unsigned int i = 0; i < dst->nr_unmat_defs; ) {
		struct ts_unmat_def_entry *de = &dst->unmat_defs[i];
		bool matched = false;
		for (unsigned int j = 0; j < src->nr_unmat_defs; j++) {
			if (src->unmat_defs[j].var == de->var &&
			    src->unmat_defs[j].def_expr == de->def_expr) {
				matched = true;
				break;
			}
		}
		if (!matched) {
			struct ts_overwritten_def od = {
				.def_expr = de->def_expr,
				.def_ctx = de->def_ctx,
				.type = de->var,
				.has_allowed = false,
				.from_earlier_iter = false,
			};
			struct ts_range_set *vr = ts_val_state_find_var(dst, de->var);
			if (vr) {
				od.has_allowed = true;
				od.allowed = ts_rs_clone(vr);
			}
			if (nr_lost == cap_lost) {
				cap_lost = cap_lost ? cap_lost * 2 : 4;
				lost = ts_xrealloc(lost, cap_lost * sizeof(*lost));
			}
			lost[nr_lost++] = od;
			dst->unmat_defs[i] = dst->unmat_defs[--dst->nr_unmat_defs];
			continue;
		}
		i++;
	}
	for (unsigned int j = 0; j < src->nr_unmat_defs; j++) {
		const struct ts_unmat_def_entry *se = &src->unmat_defs[j];
		bool matched = false;
		for (unsigned int i = 0; i < dst->nr_unmat_defs; i++) {
			if (dst->unmat_defs[i].var == se->var &&
			    dst->unmat_defs[i].def_expr == se->def_expr) {
				matched = true;
				break;
			}
		}
		if (!matched) {
			struct ts_overwritten_def od = {
				.def_expr = se->def_expr,
				.def_ctx = se->def_ctx,
				.type = se->var,
				.has_allowed = false,
				.from_earlier_iter = false,
			};
			for (unsigned int k = 0; k < src->nr_var_ranges; k++) {
				if (src->var_ranges[k].var == se->var) {
					od.has_allowed = true;
					od.allowed = ts_rs_clone(&src->var_ranges[k].range);
					break;
				}
			}
			if (nr_lost == cap_lost) {
				cap_lost = cap_lost ? cap_lost * 2 : 4;
				lost = ts_xrealloc(lost, cap_lost * sizeof(*lost));
			}
			lost[nr_lost++] = od;
		}
	}
	for (unsigned int i = 0; i < nr_lost; i++)
		ts_val_state_add_overwritten(dst, lost[i], true);
	free(lost);

	for (unsigned int i = 0; i < src->nr_overwritten_defs; i++) {
		struct ts_overwritten_def cp = src->overwritten_defs[i];
		if (cp.has_allowed)
			cp.allowed = ts_rs_clone(&cp.allowed);
		ts_val_state_add_overwritten(dst, cp, false);
	}

	/* Join var_ranges (keep only vars present in both, drop full-domain entries) */
	for (unsigned int i = 0; i < dst->nr_var_ranges; ) {
		struct symbol *v = dst->var_ranges[i].var;
		const struct ts_range_set *sr = NULL;
		for (unsigned int j = 0; j < src->nr_var_ranges; j++) {
			if (src->var_ranges[j].var == v) {
				sr = &src->var_ranges[j].range;
				break;
			}
		}
		if (!sr) {
			ts_rs_free(&dst->var_ranges[i].range);
			dst->var_ranges[i] = dst->var_ranges[--dst->nr_var_ranges];
			continue;
		}
		struct ts_range_set u = ts_rs_union(&dst->var_ranges[i].range, sr);
		ts_rs_widen(&u, TS_MAX_STATE_RANGE_INTERVALS);
		ts_rs_free(&dst->var_ranges[i].range);
		if (range_covers_type_domain(&u, v)) {
			ts_rs_free(&u);
			dst->var_ranges[i] = dst->var_ranges[--dst->nr_var_ranges];
			continue;
		}
		dst->var_ranges[i].range = u;
		i++;
	}

	/* Join expr_ranges */
	for (unsigned int i = 0; i < dst->nr_expr_ranges; ) {
		struct expression *e = dst->expr_ranges[i].expr;
		const struct ts_range_set *sr = NULL;
		for (unsigned int j = 0; j < src->nr_expr_ranges; j++) {
			if (src->expr_ranges[j].expr == e) {
				sr = &src->expr_ranges[j].range;
				break;
			}
		}
		if (!sr) {
			ts_rs_free(&dst->expr_ranges[i].range);
			dst->expr_ranges[i] = dst->expr_ranges[--dst->nr_expr_ranges];
			continue;
		}
		struct ts_range_set u = ts_rs_union(&dst->expr_ranges[i].range, sr);
		ts_rs_widen(&u, TS_MAX_STATE_RANGE_INTERVALS);
		ts_rs_free(&dst->expr_ranges[i].range);
		if (range_covers_type_domain(&u, e->ctype)) {
			ts_rs_free(&u);
			dst->expr_ranges[i] = dst->expr_ranges[--dst->nr_expr_ranges];
			continue;
		}
		dst->expr_ranges[i].range = u;
		i++;
	}

	/* Intersect ShortCircuitedOps */
	for (unsigned int i = 0; i < dst->nr_sc_ops; ) {
		bool keep = false;
		for (unsigned int j = 0; j < src->nr_sc_ops; j++) {
			if (src->sc_ops[j].expr == dst->sc_ops[i].expr &&
			    src->sc_ops[j].val == dst->sc_ops[i].val) {
				keep = true;
				break;
			}
		}
		if (!keep)
			dst->sc_ops[i] = dst->sc_ops[--dst->nr_sc_ops];
		else
			i++;
	}

	/* Install joined acquired_attrs, consumed_attrs, and mat_attr_cov */
	free(dst->acquired_attrs);
	dst->acquired_attrs = new_acq;
	dst->nr_acquired_attrs = nr_new_acq;
	free(dst->consumed_attrs);
	dst->consumed_attrs = new_cons;
	dst->nr_consumed_attrs = nr_new_cons;
	for (unsigned int i = 0; i < dst->nr_mat_attr_cov; i++)
		ts_rs_free(&dst->mat_attr_cov[i].covered);
	free(dst->mat_attr_cov);
	dst->mat_attr_cov = new_cov;
	dst->nr_mat_attr_cov = nr_new_cov;

	/* Union discarded_calls */
	for (unsigned int j = 0; j < src->nr_discarded_calls; j++)
		ts_val_state_add_discarded(dst, src->discarded_calls[j]);

	/* Intersect deref_nonnull */
	for (unsigned int i = 0; i < dst->nr_deref_nonnull; ) {
		if (!ts_val_state_has_deref_nonnull(src, dst->deref_nonnull[i]))
			dst->deref_nonnull[i] = dst->deref_nonnull[--dst->nr_deref_nonnull];
		else
			i++;
	}
}

void ts_restrict_var_range(struct ts_val_state *s, struct symbol *var,
			   const struct ts_domain *dom, const struct ts_range_set *constraint)
{
	var = ts_canonical_sym(var);
	struct ts_range_set *existing = ts_val_state_find_var(s, var);
	struct ts_range_set cur = existing ? ts_rs_clone(existing) : ts_rs_full(dom);
	struct ts_range_set res = ts_rs_intersect(&cur, constraint);
	ts_rs_free(&cur);
	if (ts_rs_empty(&res)) {
		ts_rs_free(&res);
		s->infeasible = true;
		return;
	}
	ts_rs_widen(&res, TS_MAX_STATE_RANGE_INTERVALS);
	ts_val_state_set_var(s, var, res);
}

void ts_erase_mod_vars_from_state(struct ts_val_state *s, struct symbol **vars, unsigned int nr_vars,
				  struct expression **pinned, unsigned int nr_pinned)
{
	for (unsigned int i = 0; i < nr_vars; i++) {
		ts_val_state_erase_var(s, vars[i]);
		ts_val_state_erase_deref_nonnull(s, vars[i]);
	}
	for (unsigned int i = 0; i < s->nr_expr_ranges; ) {
		struct expression *e = s->expr_ranges[i].expr;
		bool is_pinned = false;
		for (unsigned int k = 0; k < nr_pinned; k++) {
			if (pinned[k] == e) {
				is_pinned = true;
				break;
			}
		}
		if (e->type != EXPR_CALL && !is_pinned &&
		    (e->type != EXPR_STATEMENT || ts_expr_refs_any_var(e, vars, nr_vars))) {
			ts_rs_free(&s->expr_ranges[i].range);
			s->expr_ranges[i] = s->expr_ranges[--s->nr_expr_ranges];
			continue;
		}
		i++;
	}
}

/* ========================================================================
 * Pure Expression Range Evaluation (ts_eval_pure_expr_range)
 * ======================================================================== */

static struct ts_range_set valid_obj_ptr_range(const struct ts_domain *dom)
{
	return ts_rs_truth(dom, true);
}

static bool is_known_valid_object_lval(struct expression *e)
{
	for (int guard = 0; guard < 32 && e; guard++) {
		e = ts_strip_noop_wrappers(e);
		if (!e)
			return false;
		if (e->type == EXPR_STRING)
			return true;
		if (e->ts_is_member_deref && expr_ts_orig_base(e)) {
			if (e->ts_is_arrow)
				return false;
			e = expr_ts_orig_base(e);
			continue;
		}
		struct symbol *sym = NULL;
		if (ts_unwrap_direct_lval_sym(e, &sym)) {
			if (sym_is_weak_any_decl(sym))
				return false;
			return true;
		}
		return false;
	}
	return false;
}

static bool is_valid_object_lval(struct ts_analyzer *a, struct expression *e,
				 const struct ts_val_state *state,
				 const struct ts_range_eval_ctx *ec, unsigned int depth);

static bool is_valid_deref_ptr(struct ts_analyzer *a, struct expression *ptr_e,
			       const struct ts_val_state *state,
			       const struct ts_range_eval_ctx *ec, unsigned int depth)
{
	if (++a->eval_step_count > TS_MAX_EVAL_STEPS || depth > TS_MAX_CONSTRAIN_DEPTH) {
		a->inline_hit_cutoff = true;
		return false;
	}
	ptr_e = ts_strip_noop_wrappers(ptr_e);
	if (!ptr_e)
		return false;
	if ((ptr_e->ts_is_addrof || ptr_e->ts_is_array_decay || ptr_e->ts_is_fn_decay) &&
	    expr_ts_orig_base(ptr_e))
		return is_valid_object_lval(a, expr_ts_orig_base(ptr_e), state, ec, depth + 1);
	if (ptr_e->type == EXPR_PREOP && ptr_e->op == '&')
		return is_valid_object_lval(a, ptr_e->unop, state, ec, depth + 1);
	struct symbol *sym = NULL;
	if (ts_unwrap_direct_lval_sym(ptr_e, &sym)) {
		if (ec && ec->assume_deref_valid && state &&
		    ts_val_state_has_deref_nonnull(state, ts_canonical_sym(sym)))
			return true;
	}
	return false;
}

static bool is_valid_object_lval(struct ts_analyzer *a, struct expression *e,
				 const struct ts_val_state *state,
				 const struct ts_range_eval_ctx *ec, unsigned int depth)
{
	while (e) {
		if (++a->eval_step_count > TS_MAX_EVAL_STEPS || depth > TS_MAX_CONSTRAIN_DEPTH) {
			a->inline_hit_cutoff = true;
			return false;
		}
		e = ts_strip_noop_wrappers(e);
		if (!e)
			return false;
		if (is_known_valid_object_lval(e))
			return true;
		if (e->ts_is_member_deref && expr_ts_orig_base(e)) {
			if (e->ts_is_arrow)
				return is_valid_deref_ptr(a, expr_ts_orig_base(e), state, ec, depth + 1);
			e = expr_ts_orig_base(e);
			depth++;
			continue;
		}
		if (e->type == EXPR_PREOP && e->op == '*' && e->ts_is_subscript &&
		    e->unop && e->unop->type == EXPR_BINOP && e->unop->op == '+') {
			struct expression *base = e->unop->left;
			if (base && base->ts_is_array_decay && expr_ts_orig_base(base)) {
				struct expression *idx_e = expr_ts_orig_index(e->unop);
				if (idx_e) {
					struct ts_range_set ir;
					if (ts_eval_pure_expr_range(a, idx_e, state, ec, depth + 1, &ir)) {
						bool may_neg = !ts_rs_empty(&ir) &&
							       ts_int_is_neg(ir.ranges[0].lo);
						ts_rs_free(&ir);
						if (may_neg)
							return false;
					} else {
						struct ts_domain idom;
						if (!idx_e->ctype ||
						    !ts_domain_for_scalar(idx_e->ctype, &idom) ||
						    !idom.is_unsigned)
							return false;
					}
				}
				e = expr_ts_orig_base(base);
				depth++;
				continue;
			}
			return false;
		}
		if (e->type == EXPR_PREOP && e->op == '*' && !e->ts_is_lval_deref &&
		    e->ctype && unwrap_node(e->ctype) && unwrap_node(e->ctype)->type != SYM_FN) {
			return is_valid_deref_ptr(a, e->unop, state, ec, depth + 1);
		}
		return false;
	}
	return false;
}

static bool call_arg_clobbered_by_sibling(struct expression_list *args,
					  struct expression *target_arg,
					  unsigned int target_idx)
{
	unsigned int j = 0;
	struct expression *other;
	FOR_EACH_PTR(args, other) {
		if (j != target_idx && ts_expr_refs_mod_vars(target_arg, other))
			return true;
		j++;
	} END_FOR_EACH_PTR(other);
	return false;
}

static struct expression *get_stmt_expr_local_value(struct expression *se)
{
	struct statement *cs = (se && se->type == EXPR_STATEMENT) ? se->statement : NULL;
	if (!cs || cs->type != STMT_COMPOUND || !cs->stmts)
		return NULL;
	struct statement *last_s =
		ts_unwrap_labeled_stmt(last_ptr_list((struct ptr_list *)cs->stmts));
	if (!last_s || last_s->type != STMT_EXPRESSION || !last_s->expression)
		return NULL;
	struct expression *last = last_s->expression;

	struct symbol **locals = NULL;
	unsigned int nr_locals = 0;
	struct statement *s;
	FOR_EACH_PTR(cs->stmts, s) {
		if (s && s->type == STMT_DECLARATION) {
			struct symbol *d;
			FOR_EACH_PTR(s->declaration, d) {
				if (d && ts_is_local_var(d) &&
				    !(d->ctype.modifiers & MOD_VOLATILE))
					sym_vec_add_uniq(&locals, &nr_locals, d);
			} END_FOR_EACH_PTR(d);
		}
	} END_FOR_EACH_PTR(s);
	if (nr_locals == 0)
		return NULL;

	/* Quick check: last must not have side effects or reference outer locals */
	struct symbol **mod = NULL;
	unsigned int nmod = 0;
	bool depth_exceeded = false;
	scan_trylock_vars_internal(NULL, last, NULL, NULL, &mod, &nmod, &depth_exceeded);
	free(mod);
	if (depth_exceeded || nmod > 0) {
		free(locals);
		return NULL;
	}
	struct symbol *sym = NULL;
	if (ts_unwrap_direct_lval_sym(ts_strip_noop_wrappers(last), &sym)) {
		bool ok = sym_vec_has(locals, nr_locals, sym);
		free(locals);
		return ok ? last : NULL;
	}
	free(locals);
	return NULL;
}

static bool eval_inline_call_range(struct ts_analyzer *a, struct expression *call,
				   const struct ts_domain *dom, const struct ts_val_state *state,
				   const struct ts_range_eval_ctx *ec, unsigned int depth,
				   struct ts_range_set *out)
{
	struct ts_trivial_inline *info = ts_lookup_trivial_inline_body(call);
	if (!info || is_active_inline(a, info->def_fn))
		return false;
	if (a->inline_expansion_count >= TS_MAX_INLINE_EXPANSIONS) {
		a->inline_hit_cutoff = true;
		return false;
	}

	/* Build callee state from argument ranges */
	struct ts_val_state callee_state;
	ts_val_state_init(&callee_state);
	unsigned int idx = 0;
	struct expression *arg;
	FOR_EACH_PTR(call->args, arg) {
		struct symbol *pvd = inline_param_sym(info, idx);
		struct ts_domain pdom;
		if (pvd && ts_domain_for_scalar(pvd, &pdom) &&
		    !call_arg_clobbered_by_sibling(call->args, arg, idx)) {
			struct ts_range_set ar;
			if (ts_eval_pure_expr_range(a, arg, state, ec, depth + 1, &ar)) {
				struct ts_range_set proj = convert_arg_range_to_param(&ar, pvd, &pdom);
				ts_rs_free(&ar);
				ts_val_state_set_var(&callee_state, pvd, proj);
			}
		}
		idx++;
	} END_FOR_EACH_PTR(arg);

	if (!push_inline_scope(a, info)) {
		ts_val_state_free(&callee_state);
		return false;
	}

	struct ts_range_eval_ctx callee_ec = {
		.escaped = info->callee_escaped,
		.nr_escaped = info->nr_callee_escaped,
		.assume_deref_valid = ec ? ec->assume_deref_valid : false,
		.pinned = NULL,
		.nr_pinned = 0,
	};

	bool ok = true;
	struct ts_range_set res;
	ts_rs_init(&res);

	if (info->single_ret) {
		struct ts_range_set r;
		if (ts_eval_pure_expr_range(a, info->single_ret, &callee_state, &callee_ec,
					    depth + 1, &r)) {
			struct ts_range_set proj = ts_rs_reproject(&r, dom);
			ts_rs_free(&r);
			res = proj;
		} else {
			ok = false;
		}
	} else {
		struct ts_val_state tstate = ts_val_state_clone(&callee_state);
		struct ts_val_state fstate = ts_val_state_clone(&callee_state);
		struct ts_range_eval_ctx cond_ec = callee_ec;
		cond_ec.assume_deref_valid = false;
		ts_constrain_leaf_cond(a, &tstate, info->cond_expr, true, &cond_ec, depth + 1);
		ts_constrain_leaf_cond(a, &fstate, info->cond_expr, false, &cond_ec, depth + 1);

		if (!tstate.infeasible) {
			struct ts_range_set r;
			if (ts_eval_pure_expr_range(a, info->then_ret, &tstate, &callee_ec,
						    depth + 1, &r)) {
				struct ts_range_set proj = ts_rs_reproject(&r, dom);
				struct ts_range_set u = ts_rs_union(&res, &proj);
				ts_rs_free(&r);
				ts_rs_free(&proj);
				ts_rs_free(&res);
				res = u;
			} else {
				ok = false;
			}
		}
		if (ok && !fstate.infeasible) {
			struct ts_range_set r;
			if (ts_eval_pure_expr_range(a, info->else_ret, &fstate, &callee_ec,
						    depth + 1, &r)) {
				struct ts_range_set proj = ts_rs_reproject(&r, dom);
				struct ts_range_set u = ts_rs_union(&res, &proj);
				ts_rs_free(&r);
				ts_rs_free(&proj);
				ts_rs_free(&res);
				res = u;
			} else {
				ok = false;
			}
		}
		ts_val_state_free(&tstate);
		ts_val_state_free(&fstate);
	}

	pop_inline_scope(a);
	ts_val_state_free(&callee_state);

	if (!ok) {
		ts_rs_free(&res);
		return false;
	}
	*out = res;
	return true;
}

bool ts_eval_pure_expr_range(struct ts_analyzer *a, struct expression *e,
			     const struct ts_val_state *state,
			     const struct ts_range_eval_ctx *ec, unsigned int depth,
			     struct ts_range_set *out)
{
	ts_rs_init(out);
	if (depth == 0 && a->inline_depth == 0)
		a->eval_step_count = 0;
	if (!e || ++a->eval_step_count > TS_MAX_EVAL_STEPS || depth > TS_MAX_CONSTRAIN_DEPTH) {
		if (e && (a->eval_step_count > TS_MAX_EVAL_STEPS || depth > TS_MAX_CONSTRAIN_DEPTH))
			a->inline_hit_cutoff = true;
		return false;
	}

	e = ts_strip_noop_wrappers(e);
	if (!e || !e->ctype)
		return false;

	struct ts_domain dom;
	if (!ts_domain_for_scalar(e->ctype, &dom))
		return false;

	/* Short-circuited logical ops */
	if (state && is_logical_op(e)) {
		for (unsigned int i = 0; i < state->nr_sc_ops; i++) {
			if (state->sc_ops[i].expr == e) {
				*out = ts_rs_single(&dom, ts_int_from_u64(state->sc_ops[i].val ? 1 : 0));
				return true;
			}
		}
	}

	/* Recorded ExprRanges */
	if (state) {
		for (unsigned int i = 0; i < state->nr_expr_ranges; i++) {
			if (state->expr_ranges[i].expr == e) {
				*out = ts_rs_reproject(&state->expr_ranges[i].range, &dom);
				return true;
			}
		}
	}

	/* Lowered &obj / array decay / function decay */
	if ((e->ts_is_addrof || e->ts_is_array_decay || e->ts_is_fn_decay) && expr_ts_orig_base(e)) {
		struct expression *sub = ts_strip_noop_wrappers(expr_ts_orig_base(e));
		/* &*p or (*p) array decay => value of p */
		if (sub && sub->type == EXPR_PREOP && sub->op == '*' &&
		    !sub->ts_is_lval_deref && !sub->ts_is_member_deref && !sub->ts_is_subscript) {
			struct ts_range_set sr;
			if (!ts_eval_pure_expr_range(a, sub->unop, state, ec, depth + 1, &sr))
				return false;
			*out = ts_rs_reproject(&sr, &dom);
			ts_rs_free(&sr);
			return true;
		}
		if (is_valid_object_lval(a, sub, state, ec, depth + 1)) {
			*out = valid_obj_ptr_range(&dom);
			return true;
		}
		/* Fall through for lowered pointer arithmetic (e.g. &p->field, p->arr, &p[i]) */
		if (e->type != EXPR_BINOP || (e->op != '+' && e->op != '-'))
			return false;
	}

	/* Direct variable reference */
	struct symbol *sym = NULL;
	if (ts_unwrap_direct_lval_sym(e, &sym)) {
		struct symbol *canon = ts_canonical_sym(sym);
		bool has_var = false;
		struct ts_range_set vr;
		ts_rs_init(&vr);
		if (state) {
			for (unsigned int i = 0; i < state->nr_var_ranges; i++) {
				if (state->var_ranges[i].var == canon) {
					vr = ts_rs_reproject(&state->var_ranges[i].range, &dom);
					has_var = true;
					break;
				}
			}
		}
		if (!has_var && is_nullptr_sym(e->ctype)) {
			*out = ts_rs_single(&dom, ts_int_from_u64(0));
			return true;
		}
		if (!has_var && is_int_or_enum_sym(e->ctype)) {
			bool try_const = sym->enum_member ||
					 ((sym->ctype.modifiers & (MOD_CONST | MOD_CONSTEXPR)) != 0);
			struct ts_int iv;
			if (try_const && ts_eval_runtime_const(e, &iv)) {
				*out = ts_rs_single(&dom, iv);
				return true;
			}
		}
		if (ec && ec->assume_deref_valid && state &&
		    ts_val_state_has_deref_nonnull(state, canon)) {
			struct ts_range_set vp = valid_obj_ptr_range(&dom);
			struct ts_range_set nn = has_var ? ts_rs_intersect(&vr, &vp) : ts_rs_clone(&vp);
			ts_rs_free(&vp);
			if (!ts_rs_empty(&nn)) {
				ts_rs_free(&vr);
				*out = nn;
				return true;
			}
			ts_rs_free(&nn);
		}
		if (has_var) {
			*out = vr;
			return true;
		}
		return false;
	}

	/* Casts */
	if (e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST || e->type == EXPR_IMPLIED_CAST) {
		if ((is_ptr_sym(e->ctype) || is_nullptr_sym(e->ctype)) && is_null_ptr_const(e)) {
			*out = ts_rs_single(&dom, ts_int_from_u64(0));
			return true;
		}
		if (!ts_is_range_mappable_cast(e)) {
			struct ts_int iv;
			if (is_int_or_enum_sym(e->ctype) && ts_eval_runtime_const(e, &iv)) {
				*out = ts_rs_single(&dom, iv);
				return true;
			}
			return false;
		}
		struct ts_range_set sr;
		if (!ts_eval_pure_expr_range(a, e->cast_expression, state, ec, depth + 1, &sr))
			return false;
		*out = ts_apply_cast_range(e, &sr, &dom);
		ts_rs_free(&sr);
		return true;
	}

	/* Calls */
	if (e->type == EXPR_CALL) {
		if (ts_is_builtin_expect_call(e) && e->args) {
			struct expression *arg0 = first_expression(e->args);
			if (call_arg_clobbered_by_sibling(e->args, arg0, 0))
				return false;
			struct ts_range_set sr;
			if (!ts_eval_pure_expr_range(a, arg0,
						     state, ec, depth + 1, &sr))
				return false;
			*out = ts_rs_cast(&sr, scalar_int_type_for(e->ctype));
			ts_rs_free(&sr);
			return true;
		}
		if (eval_inline_call_range(a, e, &dom, state, ec, depth, out))
			return true;
		if (is_int_or_enum_sym(e->ctype)) {
			struct ts_int iv;
			if (ts_eval_runtime_const(e, &iv)) {
				*out = ts_rs_single(&dom, iv);
				return true;
			}
		}
		return false;
	}

	/* Unary ops */
	if (e->type == EXPR_PREOP) {
		if (e->op == '&') {
			struct expression *sub = ts_strip_noop_wrappers(e->unop);
			if (sub && sub->type == EXPR_PREOP && sub->op == '*' &&
			    !sub->ts_is_lval_deref && !sub->ts_is_member_deref && !sub->ts_is_subscript) {
				struct ts_range_set sr;
				if (!ts_eval_pure_expr_range(a, sub->unop, state, ec, depth + 1, &sr))
					return false;
				*out = ts_rs_reproject(&sr, &dom);
				ts_rs_free(&sr);
				return true;
			}
			if (is_valid_object_lval(a, sub, state, ec, depth + 1)) {
				*out = valid_obj_ptr_range(&dom);
				return true;
			}
			if (sub && sub->type == EXPR_PREOP && sub->op == '*' &&
			    sub->unop && sub->unop->type == EXPR_BINOP &&
			    (sub->unop->op == '+' || sub->unop->op == '-')) {
				struct ts_range_set sr;
				if (!ts_eval_pure_expr_range(a, sub->unop, state, ec, depth + 1, &sr))
					return false;
				*out = ts_rs_reproject(&sr, &dom);
				ts_rs_free(&sr);
				return true;
			}
			return false;
		}
		if (e->op == '+')
			return ts_eval_pure_expr_range(a, e->unop, state, ec, depth + 1, out);
		if (e->op == '-' && is_int_or_enum_sym(e->ctype)) {
			struct ts_range_set sr;
			if (!ts_eval_pure_expr_range(a, e->unop, state, ec, depth + 1, &sr))
				return false;
			*out = ts_rs_negate(&sr, e->ctype);
			ts_rs_free(&sr);
			return true;
		}
		if (e->op == '~' && is_int_or_enum_sym(e->ctype)) {
			struct ts_range_set sr;
			struct ts_int v;
			if (!ts_eval_pure_expr_range(a, e->unop, state, ec, depth + 1, &sr))
				return false;
			bool single = ts_rs_is_single(&sr, &v);
			ts_rs_free(&sr);
			if (!single)
				return false;
			*out = ts_rs_single(&dom, ts_int_trunc(ts_int_not(v), dom.bits, dom.is_unsigned));
			return true;
		}
		if (e->op == '!') {
			struct ts_range_set sr;
			if (!ts_eval_pure_expr_range(a, e->unop, state, ec, depth + 1, &sr))
				return false;
			*out = ts_rs_bool_set(&dom, ts_rs_may_be_nonzero(&sr), ts_rs_may_be_zero(&sr));
			ts_rs_free(&sr);
			return true;
		}
		return false;
	}

	/* Comma */
	if (e->type == EXPR_COMMA) {
		if (ec) {
			struct symbol **lmod = NULL;
			unsigned int nlmod = 0;
			bool depth_exceeded = false;
			scan_trylock_vars_internal(NULL, e->left, NULL, NULL,
						   &lmod, &nlmod, &depth_exceeded);
			if (depth_exceeded) {
				free(lmod);
				return false;
			}
			if (nlmod > 0 && ts_expr_refs_any_var(e->right, lmod, nlmod)) {
				struct ts_val_state rstate = state ? ts_val_state_clone(state)
								   : (struct ts_val_state){ 0 };
				ts_erase_mod_vars_from_state(&rstate, lmod, nlmod,
							     ec->pinned, ec->nr_pinned);
				bool ok = ts_eval_pure_expr_range(a, e->right, &rstate, ec,
								  depth + 1, out);
				ts_val_state_free(&rstate);
				free(lmod);
				return ok;
			}
			free(lmod);
		}
		return ts_eval_pure_expr_range(a, e->right, state, ec, depth + 1, out);
	}

	/* Assignment */
	if (e->type == EXPR_ASSIGNMENT && e->op == '=') {
		struct ts_range_set sr;
		bool ok;
		if (ec) {
			struct symbol **lmod = NULL;
			unsigned int nlmod = 0;
			ts_collect_mod_lval_vars(e->left, &lmod, &nlmod);
			if (nlmod > 0 && ts_expr_refs_any_var(e->right, lmod, nlmod)) {
				struct ts_val_state rstate = state ? ts_val_state_clone(state)
								   : (struct ts_val_state){ 0 };
				ts_erase_mod_vars_from_state(&rstate, lmod, nlmod,
							     ec->pinned, ec->nr_pinned);
				ok = ts_eval_pure_expr_range(a, e->right, &rstate, ec,
							     depth + 1, &sr);
				ts_val_state_free(&rstate);
				free(lmod);
			} else {
				free(lmod);
				ok = ts_eval_pure_expr_range(a, e->right, state, ec,
							     depth + 1, &sr);
			}
		} else {
			ok = ts_eval_pure_expr_range(a, e->right, state, ec, depth + 1, &sr);
		}
		if (!ok)
			return false;
		unsigned int bw = 0;
		if (ts_refers_to_bitfield(e->left, &bw)) {
			if (bw == 0) {
				ts_rs_free(&sr);
				return false;
			}
			*out = ts_rs_truncate_bitfield(&sr, bw, e->ctype, &dom);
			ts_rs_free(&sr);
			return true;
		}
		*out = ts_rs_reproject(&sr, &dom);
		ts_rs_free(&sr);
		return true;
	}

	/* Logical && / || */
	if (is_logical_op(e)) {
		bool is_and = (e->op == SPECIAL_LOGICAL_AND);
		struct symbol **lmod = NULL, **rmod = NULL;
		unsigned int nlmod = 0, nrmod = 0;
		if (ec) {
			bool l_over = false, r_over = false;
			scan_trylock_vars_internal(NULL, e->left, NULL, NULL,
						   &lmod, &nlmod, &l_over);
			scan_trylock_vars_internal(NULL, e->right, NULL, NULL,
						   &rmod, &nrmod, &r_over);
			if (l_over || r_over) {
				free(lmod);
				free(rmod);
				return false;
			}
		}
		bool l_refs_rmod = nrmod > 0 && ts_expr_refs_any_var(e->left, rmod, nrmod);
		bool r_refs_lmod = nlmod > 0 && ts_expr_refs_any_var(e->right, lmod, nlmod);

		bool l0 = true, l1 = true;
		struct ts_range_set lr;
		bool lok;
		if (l_refs_rmod) {
			struct ts_val_state ls = state ? ts_val_state_clone(state)
						       : (struct ts_val_state){ 0 };
			ts_erase_mod_vars_from_state(&ls, rmod, nrmod, ec->pinned, ec->nr_pinned);
			lok = ts_eval_pure_expr_range(a, e->left, &ls, ec, depth + 1, &lr);
			ts_val_state_free(&ls);
		} else {
			lok = ts_eval_pure_expr_range(a, e->left, state, ec, depth + 1, &lr);
		}
		if (lok) {
			l0 = ts_rs_may_be_zero(&lr);
			l1 = ts_rs_may_be_nonzero(&lr);
			ts_rs_free(&lr);
		}
		if (is_and ? !l1 : !l0) {
			free(lmod);
			free(rmod);
			*out = ts_rs_single(&dom, ts_int_from_u64(is_and ? 0 : 1));
			return true;
		}

		bool r0 = true, r1 = true;
		struct ts_range_set rr;
		if (r_refs_lmod || (depth < 8 && ec && !l_refs_rmod)) {
			struct ts_val_state rs = state ? ts_val_state_clone(state)
						       : (struct ts_val_state){ 0 };
			if (nlmod > 0 && ec)
				ts_erase_mod_vars_from_state(&rs, lmod, nlmod,
							     ec->pinned, ec->nr_pinned);
			if (depth < 8 && ec && !l_refs_rmod) {
				struct ts_range_eval_ctx cec = *ec;
				cec.assume_deref_valid = false;
				ts_constrain_leaf_cond(a, &rs, e->left, is_and, &cec, depth + 1);
				if (r_refs_lmod && !rs.infeasible)
					ts_erase_mod_vars_from_state(&rs, lmod, nlmod,
								     ec->pinned, ec->nr_pinned);
			}
			if (rs.infeasible) {
				r0 = r1 = false;
			} else if (ts_eval_pure_expr_range(a, e->right, &rs, ec, depth + 1, &rr)) {
				r0 = ts_rs_may_be_zero(&rr);
				r1 = ts_rs_may_be_nonzero(&rr);
				ts_rs_free(&rr);
			}
			ts_val_state_free(&rs);
		} else if (ts_eval_pure_expr_range(a, e->right, state, ec, depth + 1, &rr)) {
			r0 = ts_rs_may_be_zero(&rr);
			r1 = ts_rs_may_be_nonzero(&rr);
			ts_rs_free(&rr);
		}
		free(lmod);
		free(rmod);
		*out = ts_rs_bool_set(&dom, is_and ? (l0 || r0) : (l0 && r0),
				      is_and ? (l1 && r1) : (l1 || r1));
		return true;
	}

	/* Binary comparisons and arithmetic */
	if (e->type == EXPR_COMPARE || e->type == EXPR_BINOP) {
		if (ec &&
		    (ts_expr_refs_mod_vars(e->left, e->right) ||
		     ts_expr_refs_mod_vars(e->right, e->left)))
			return false;

		if (e->type == EXPR_COMPARE) {
			struct ts_range_set l, r;
			if (!ts_eval_pure_expr_range(a, e->left, state, ec, depth + 1, &l))
				return false;
			if (!ts_eval_pure_expr_range(a, e->right, state, ec, depth + 1, &r)) {
				ts_rs_free(&l);
				return false;
			}
			*out = ts_rs_compare(e->op, &l, &r, &dom);
			ts_rs_free(&l);
			ts_rs_free(&r);
			return true;
		}

		if (is_int_or_enum_sym(e->ctype)) {
			struct ts_range_set l, r;
			if (!ts_eval_pure_expr_range(a, e->left, state, ec, depth + 1, &l))
				return false;
			if (!ts_eval_pure_expr_range(a, e->right, state, ec, depth + 1, &r)) {
				ts_rs_free(&l);
				return false;
			}
			struct ts_int lv, rv, foldv;
			if (ts_rs_is_single(&l, &lv) && ts_rs_is_single(&r, &rv) &&
			    ts_fold_int_binop(e->op, lv, rv, e->ctype, &foldv)) {
				*out = ts_rs_single(&dom, foldv);
				ts_rs_free(&l);
				ts_rs_free(&r);
				return true;
			}
			if (e->op == '&' || e->op == '*') {
				if ((ts_rs_is_single(&l, &lv) && ts_int_is_zero(lv)) ||
				    (ts_rs_is_single(&r, &rv) && ts_int_is_zero(rv))) {
					*out = ts_rs_single(&dom, ts_int_from_u64(0));
					ts_rs_free(&l);
					ts_rs_free(&r);
					return true;
				}
			}
			if (e->op == '%' && ts_rs_is_single(&r, &rv) &&
			    ts_int_eq(rv, ts_int_from_u64(1))) {
				*out = ts_rs_single(&dom, ts_int_from_u64(0));
				ts_rs_free(&l);
				ts_rs_free(&r);
				return true;
			}
			if (e->op == '/' && dom.is_unsigned &&
			    ts_rs_is_single(&r, &rv) && !ts_int_is_zero(rv) &&
			    l.nr > 0 && ts_int_cmp(l.ranges[l.nr - 1].hi, rv) < 0) {
				*out = ts_rs_single(&dom, ts_int_from_u64(0));
				ts_rs_free(&l);
				ts_rs_free(&r);
				return true;
			}
			if ((e->op == '&' || e->op == '|') && ec) {
				struct symbol *lvd = ts_extract_trackable_var(e->left, ec->escaped,
									      ec->nr_escaped);
				if (lvd && lvd == ts_extract_trackable_var(e->right, ec->escaped,
									   ec->nr_escaped)) {
					struct ts_range_set inter = ts_rs_intersect(&l, &r);
					*out = ts_rs_reproject(&inter, &dom);
					ts_rs_free(&inter);
					ts_rs_free(&l);
					ts_rs_free(&r);
					return true;
				}
			}
			if (e->op == '+' || e->op == '-') {
				bool sub = (e->op == '-');
				if (ts_rs_is_single(&r, &rv)) {
					*out = ts_rs_add_const(&l, rv, sub, e->ctype);
					ts_rs_free(&l);
					ts_rs_free(&r);
					return true;
				}
				if (ts_rs_is_single(&l, &lv)) {
					*out = sub ? ts_rs_sub_from_const(lv, &r, e->ctype)
						   : ts_rs_add_const(&r, lv, false, e->ctype);
					ts_rs_free(&l);
					ts_rs_free(&r);
					return true;
				}
			}
			ts_rs_free(&l);
			ts_rs_free(&r);
		} else if (is_ptr_sym(e->ctype) && (e->op == '+' || e->op == '-')) {
			struct symbol *pint = scalar_int_type_for(e->ctype);
			struct ts_range_set l, r;
			if (!pint || !ts_eval_pure_expr_range(a, e->left, state, ec, depth + 1, &l))
				return false;
			if (!ts_eval_pure_expr_range(a, e->right, state, ec, depth + 1, &r)) {
				ts_rs_free(&l);
				return false;
			}
			struct ts_int lv, rv;
			bool sub = (e->op == '-');
			bool ok = false;
			struct ts_range_set raw;
			ts_rs_init(&raw);
			if (ts_rs_is_single(&r, &rv)) {
				raw = ts_rs_add_const(&l, rv, sub, pint);
				ok = true;
			} else if (!sub && ts_rs_is_single(&l, &lv)) {
				raw = ts_rs_add_const(&r, lv, false, pint);
				ok = true;
			}
			ts_rs_free(&l);
			ts_rs_free(&r);
			if (ok) {
				*out = ts_rs_reproject(&raw, &dom);
				ts_rs_free(&raw);
				return true;
			}
		}
		return false;
	}

	/* Conditional (ternary & GNU binary conditional a ?: b) */
	if (e->type == EXPR_CONDITIONAL || e->type == EXPR_SELECT) {
		if (!e->conditional)
			return false;
		if (!e->cond_true) {
			/* GNU binary conditional: conditional ?: cond_false */
			struct ts_domain cdom;
			if (!ts_domain_for_scalar(e->conditional->ctype, &cdom))
				return false;
			struct symbol **cmod = NULL, **fmod = NULL;
			unsigned int ncmod = 0, nfmod = 0;
			if (ec) {
				bool c_over = false, f_over = false;
				scan_trylock_vars_internal(NULL, e->conditional, NULL, NULL,
							   &cmod, &ncmod, &c_over);
				scan_trylock_vars_internal(NULL, e->cond_false, NULL, NULL,
							   &fmod, &nfmod, &f_over);
				if (c_over || f_over) {
					free(cmod);
					free(fmod);
					return false;
				}
			}
			bool crefs = nfmod > 0 && ts_expr_refs_any_var(e->conditional, fmod, nfmod);
			bool frefs_cmod = ncmod > 0 && ts_expr_refs_any_var(e->cond_false, cmod, ncmod);
			struct ts_range_set cr;
			bool has_cr;
			if (crefs) {
				struct ts_val_state cs = state ? ts_val_state_clone(state)
							       : (struct ts_val_state){ 0 };
				ts_erase_mod_vars_from_state(&cs, fmod, nfmod, ec->pinned, ec->nr_pinned);
				has_cr = ts_eval_pure_expr_range(a, e->conditional, &cs, ec, depth + 1, &cr);
				ts_val_state_free(&cs);
			} else {
				has_cr = ts_eval_pure_expr_range(a, e->conditional, state, ec, depth + 1, &cr);
			}
			free(fmod);
			bool may_t = !has_cr || ts_rs_may_be_nonzero(&cr);
			bool may_f = !has_cr || ts_rs_may_be_zero(&cr);
			struct ts_range_set res;
			ts_rs_init(&res);
			if (may_t) {
				struct ts_range_set nz = ts_rs_truth(&cdom, true);
				struct ts_range_set tv = has_cr ? ts_rs_intersect(&cr, &nz) : nz;
				if (has_cr)
					ts_rs_free(&nz);
				if (!ts_rs_empty(&tv)) {
					struct ts_range_set proj = ts_rs_reproject(&tv, &dom);
					struct ts_range_set u = ts_rs_union(&res, &proj);
					ts_rs_free(&proj);
					ts_rs_free(&res);
					res = u;
				}
				ts_rs_free(&tv);
			}
			ts_rs_free(&cr);
			if (may_f) {
				struct ts_range_set fr;
				bool fok = false;
				if (frefs_cmod || (depth < 8 && ec && !crefs)) {
					struct ts_val_state fs = state ? ts_val_state_clone(state)
								       : (struct ts_val_state){ 0 };
					if (ncmod > 0)
						ts_erase_mod_vars_from_state(&fs, cmod, ncmod,
									     ec->pinned, ec->nr_pinned);
					if (depth < 8 && ec && !crefs) {
						struct ts_range_eval_ctx cec = *ec;
						cec.assume_deref_valid = false;
						ts_constrain_leaf_cond(a, &fs, e->conditional, false, &cec, depth + 1);
						if (frefs_cmod && !fs.infeasible)
							ts_erase_mod_vars_from_state(&fs, cmod, ncmod,
										     ec->pinned, ec->nr_pinned);
					}
					if (fs.infeasible) {
						ts_rs_init(&fr);
						fok = true;
					} else {
						fok = ts_eval_pure_expr_range(a, e->cond_false, &fs, ec, depth + 1, &fr);
					}
					ts_val_state_free(&fs);
				} else {
					fok = ts_eval_pure_expr_range(a, e->cond_false, state, ec, depth + 1, &fr);
				}
				if (!fok) {
					free(cmod);
					ts_rs_free(&res);
					return false;
				}
				struct ts_range_set proj = ts_rs_reproject(&fr, &dom);
				struct ts_range_set u = ts_rs_union(&res, &proj);
				ts_rs_free(&fr);
				ts_rs_free(&proj);
				ts_rs_free(&res);
				res = u;
			}
			free(cmod);
			*out = res;
			return true;
		}

		/* Standard ternary c ? t : f */
		struct ts_domain cdom;
		if (!ts_domain_for_scalar(e->conditional->ctype, &cdom))
			return false;
		struct symbol **cmod = NULL, **tmod = NULL, **fmod = NULL;
		unsigned int ncmod = 0, ntmod = 0, nfmod = 0;
		if (ec) {
			bool c_over = false, t_over = false, f_over = false;
			scan_trylock_vars_internal(NULL, e->conditional, NULL, NULL,
						   &cmod, &ncmod, &c_over);
			scan_trylock_vars_internal(NULL, e->cond_true, NULL, NULL,
						   &tmod, &ntmod, &t_over);
			scan_trylock_vars_internal(NULL, e->cond_false, NULL, NULL,
						   &fmod, &nfmod, &f_over);
			if (c_over || t_over || f_over) {
				free(cmod);
				free(tmod);
				free(fmod);
				return false;
			}
		}
		bool cref_t = ntmod > 0 && ts_expr_refs_any_var(e->conditional, tmod, ntmod);
		bool cref_f = nfmod > 0 && ts_expr_refs_any_var(e->conditional, fmod, nfmod);
		bool tref_c = ncmod > 0 && ts_expr_refs_any_var(e->cond_true, cmod, ncmod);
		bool fref_c = ncmod > 0 && ts_expr_refs_any_var(e->cond_false, cmod, ncmod);
		struct ts_range_set cr;
		bool has_cr;
		if (cref_t || cref_f) {
			struct ts_val_state cs = state ? ts_val_state_clone(state)
						       : (struct ts_val_state){ 0 };
			ts_erase_mod_vars_from_state(&cs, tmod, ntmod, ec->pinned, ec->nr_pinned);
			ts_erase_mod_vars_from_state(&cs, fmod, nfmod, ec->pinned, ec->nr_pinned);
			has_cr = ts_eval_pure_expr_range(a, e->conditional, &cs, ec, depth + 1, &cr);
			ts_val_state_free(&cs);
		} else {
			has_cr = ts_eval_pure_expr_range(a, e->conditional, state, ec, depth + 1, &cr);
		}
		free(tmod);
		free(fmod);
		bool may_t = true, may_f = true;
		if (has_cr) {
			may_t = ts_rs_may_be_nonzero(&cr);
			may_f = ts_rs_may_be_zero(&cr);
			ts_rs_free(&cr);
		}

		struct ts_range_set res;
		ts_rs_init(&res);
		for (int arm = 0; arm < 2; arm++) {
			bool want_t = (arm == 0);
			if (want_t ? !may_t : !may_f)
				continue;
			struct expression *arm_e = want_t ? e->cond_true : e->cond_false;
			bool cref = want_t ? cref_t : cref_f;
			bool aref_c = want_t ? tref_c : fref_c;
			struct ts_range_set ar;
			bool aok;
			if (aref_c || (depth < 8 && ec && !cref)) {
				struct ts_val_state as = state ? ts_val_state_clone(state)
							       : (struct ts_val_state){ 0 };
				if (ncmod > 0)
					ts_erase_mod_vars_from_state(&as, cmod, ncmod,
								     ec->pinned, ec->nr_pinned);
				if (depth < 8 && ec && !cref) {
					struct ts_range_eval_ctx cec = *ec;
					cec.assume_deref_valid = false;
					ts_constrain_leaf_cond(a, &as, e->conditional, want_t, &cec, depth + 1);
					if (aref_c && !as.infeasible)
						ts_erase_mod_vars_from_state(&as, cmod, ncmod,
									     ec->pinned, ec->nr_pinned);
				}
				if (as.infeasible) {
					ts_rs_init(&ar);
					aok = true;
				} else {
					aok = ts_eval_pure_expr_range(a, arm_e, &as, ec, depth + 1, &ar);
				}
				ts_val_state_free(&as);
			} else {
				aok = ts_eval_pure_expr_range(a, arm_e, state, ec, depth + 1, &ar);
			}
			if (!aok) {
				free(cmod);
				ts_rs_free(&res);
				return false;
			}
			struct ts_range_set proj = ts_rs_reproject(&ar, &dom);
			struct ts_range_set u = ts_rs_union(&res, &proj);
			ts_rs_free(&ar);
			ts_rs_free(&proj);
			ts_rs_free(&res);
			res = u;
		}
		free(cmod);
		*out = res;
		return true;
	}

	/* Statement expression */
	if (e->type == EXPR_STATEMENT) {
		struct expression *inner = ts_extract_pure_stmt_expr(e);
		if (inner) {
			struct ts_range_set r;
			if (ts_eval_pure_expr_range(a, inner, state, ec, depth + 1, &r)) {
				*out = ts_rs_reproject(&r, &dom);
				ts_rs_free(&r);
				return true;
			}
		}
		struct expression *lv = get_stmt_expr_local_value(e);
		if (lv) {
			struct ts_range_set r;
			if (ts_eval_pure_expr_range(a, lv, state, ec, depth + 1, &r)) {
				*out = ts_rs_reproject(&r, &dom);
				ts_rs_free(&r);
				return true;
			}
		}
		if (ec)
			return false;
	}

	/* Leaf fallback: constant evaluation */
	if (e->type == EXPR_VALUE && is_nullptr_sym(e->ctype)) {
		*out = ts_rs_single(&dom, ts_int_from_u64(0));
		return true;
	}
	if (e->type == EXPR_VALUE && is_ptr_sym(e->ctype)) {
		*out = ts_rs_single(&dom, ts_int_from_u128(e->value, e->value_hi, false, dom.bits));
		return true;
	}
	if (is_int_or_enum_sym(e->ctype)) {
		struct ts_int iv;
		if (ts_eval_runtime_const(e, &iv)) {
			*out = ts_rs_single(&dom, iv);
			return true;
		}
	}
	return false;
}

/* ========================================================================
 * Condition Constraint Propagation (ts_constrain_leaf_cond)
 * ======================================================================== */

static bool constrain_expr_cmp(struct ts_analyzer *a, struct ts_val_state *state,
			       struct expression *var_side, int eff_op, struct ts_int kval,
			       const struct ts_range_eval_ctx *ec, unsigned int depth)
{
	if (depth == 0 && a->inline_depth == 0)
		a->eval_step_count = 0;
	if (state->infeasible || ++a->eval_step_count > TS_MAX_EVAL_STEPS ||
	    depth > TS_MAX_CONSTRAIN_DEPTH) {
		if (a->eval_step_count > TS_MAX_EVAL_STEPS || depth > TS_MAX_CONSTRAIN_DEPTH)
			a->inline_hit_cutoff = true;
		return false;
	}

	struct expression *e = var_side;
	while (e) {
		struct symbol *vd = ts_extract_trackable_var(e, ec->escaped, ec->nr_escaped);
		if (vd) {
			struct ts_domain vdom;
			if (!ts_domain_for_scalar(vd, &vdom))
				return false;
			struct ts_range_set c = ts_rs_for_cmp(&vdom, eff_op, kval);
			ts_restrict_var_range(state, vd, &vdom, &c);
			ts_rs_free(&c);
			return true;
		}

		e = ts_skip_value_preserving_wrappers(a, e, NULL, false);
		if (!e)
			return false;

		if (e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
		    e->type == EXPR_IMPLIED_CAST) {
			if (ts_is_bijective_reinterpret_cast(e)) {
				struct ts_domain cdom;
				if (ts_domain_for_scalar(e->ctype, &cdom)) {
					struct expression *casts[8];
					unsigned int ncasts = 0;
					casts[ncasts++] = e;
					struct expression *cur = e->cast_expression;
					while (ncasts < 8) {
						struct expression *sub =
							ts_skip_value_preserving_wrappers(a, cur, NULL, false);
						if (!sub || (sub->type != EXPR_CAST &&
							     sub->type != EXPR_FORCE_CAST &&
							     sub->type != EXPR_IMPLIED_CAST) ||
						    !ts_is_bijective_reinterpret_cast(sub))
							break;
						casts[ncasts++] = sub;
						cur = sub->cast_expression;
					}
					struct symbol *bvd = ts_extract_trackable_var(cur, ec->escaped,
										      ec->nr_escaped);
					struct ts_domain vdom;
					if (bvd && ts_domain_for_scalar(bvd, &vdom)) {
						struct ts_range_set cmpset = ts_rs_for_cmp(&cdom, eff_op, kval);
						struct ts_range_set mapped =
							ts_map_backward_bijective(&cmpset, casts, ncasts, &vdom);
						ts_restrict_var_range(state, bvd, &vdom, &mapped);
						ts_rs_free(&cmpset);
						ts_rs_free(&mapped);
						return true;
					}
				}
			}
			/* Narrowing integral cast preserves value if operand fits */
			if (is_int_or_enum_sym(e->ctype) && !is_bool_sym(e->ctype) &&
			    e->cast_expression && is_int_or_enum_sym(e->cast_expression->ctype)) {
				struct ts_domain ddom;
				struct ts_range_set subr;
				if (ts_domain_for_scalar(e->ctype, &ddom) &&
				    ts_eval_pure_expr_range(a, e->cast_expression, state, ec,
							    depth + 1, &subr)) {
					bool fits = ts_rs_subset_of(&subr, ddom.lo, ddom.hi);
					ts_rs_free(&subr);
					if (fits) {
						e = e->cast_expression;
						continue;
					}
				}
			}
			return false;
		}

		if (e->type == EXPR_CALL && expression_list_size(e->args) == 1) {
			struct expression *arg0 = first_expression(e->args);
			struct symbol *cvd = ts_extract_trackable_var(arg0, ec->escaped, ec->nr_escaped);
			struct ts_domain cdom;
			if (!cvd || !ts_domain_for_scalar(cvd, &cdom))
				return false;
			struct ts_trivial_inline *info = ts_get_trivial_inline_body(a, e);
			if (!info || !info->single_ret)
				return false;
			struct symbol *pvd = inline_param_sym(info, 0);
			struct ts_domain pdom;
			if (!pvd || !ts_domain_for_scalar(pvd, &pdom))
				return false;

			struct ts_range_set *ex = ts_val_state_find_var(state, cvd);
			struct ts_range_set cur = ex ? ts_rs_clone(ex) : ts_rs_full(&cdom);
			struct ts_val_state substate;
			ts_val_state_init(&substate);
			ts_val_state_set_var(&substate, pvd,
					     convert_arg_range_to_param(&cur, pvd, &pdom));
			ts_rs_free(&cur);

			if (!push_inline_scope(a, info)) {
				ts_val_state_free(&substate);
				return false;
			}
			struct ts_range_eval_ctx cec = *ec;
			cec.escaped = info->callee_escaped;
			cec.nr_escaped = info->nr_callee_escaped;
			bool ok = constrain_expr_cmp(a, &substate, info->single_ret, eff_op, kval,
						     &cec, depth + 1);
			pop_inline_scope(a);
			if (!ok) {
				ts_val_state_free(&substate);
				return false;
			}
			bool applied = true;
			if (substate.infeasible) {
				state->infeasible = true;
			} else {
				struct ts_range_set *pr = ts_val_state_find_var(&substate, pvd);
				if (pr) {
					struct ts_range_set mapped;
					if (map_param_range_back(pr, pvd, &pdom, cvd, &cdom,
								 &mapped)) {
						ts_restrict_var_range(state, cvd, &cdom, &mapped);
						ts_rs_free(&mapped);
					} else {
						applied = false;
					}
				}
			}
			ts_val_state_free(&substate);
			return applied;
		}
		return false;
	}
	return false;
}

static void constrain_inline_returns(struct ts_analyzer *a, struct ts_val_state *state,
				     const struct ts_trivial_inline *info,
				     const struct ts_range_eval_ctx *ec, unsigned int depth,
				     bool want_true, bool has_outer_cmp, int outer_op,
				     struct ts_int outer_k, const struct ts_domain *ret_dom);

static bool erase_expr_mod_vars(struct ts_val_state *s, struct expression *e,
				const struct ts_range_eval_ctx *ec)
{
	struct symbol **mod = NULL;
	unsigned int nmod = 0;
	bool over = false;

	if (!e)
		return true;
	scan_trylock_vars_internal(NULL, e, NULL, NULL, &mod, &nmod, &over);
	if (over) {
		free(mod);
		return false;
	}
	if (nmod > 0)
		ts_erase_mod_vars_from_state(s, mod, nmod,
					     ec ? ec->pinned : NULL,
					     ec ? ec->nr_pinned : 0);
	free(mod);
	return true;
}

static void constrain_inline_ret_expr(struct ts_analyzer *a, struct ts_val_state *s,
				      struct expression *ret_e, bool want_true,
				      bool has_outer_cmp, int outer_op, struct ts_int outer_k,
				      const struct ts_domain *ret_dom,
				      const struct ts_range_eval_ctx *cec, unsigned int depth)
{
	if (s->infeasible || !ret_e)
		return;
	if (++a->eval_step_count > TS_MAX_EVAL_STEPS || depth > TS_MAX_CONSTRAIN_DEPTH) {
		a->inline_hit_cutoff = true;
		return;
	}
	ret_e = ts_strip_noop_wrappers(ret_e);
	if (!ret_e)
		return;
	if (!has_outer_cmp) {
		ts_constrain_leaf_cond(a, s, ret_e, want_true, cec, depth + 1);
		return;
	}
	if (ret_e->type == EXPR_CONDITIONAL || ret_e->type == EXPR_SELECT) {
		if (!ret_e->conditional)
			return;
		if (!ret_e->cond_true) {
			bool can_common = !ts_expr_refs_mod_vars(ret_e->conditional, ret_e->cond_false);
			struct ts_val_state ts = ts_val_state_clone(s);
			struct ts_val_state fs = ts_val_state_clone(s);
			if (can_common) {
				ts_constrain_leaf_cond(a, &ts, ret_e->conditional, true, cec, depth + 1);
				if (!ts.infeasible)
					constrain_inline_ret_expr(a, &ts, ret_e->conditional, want_true,
								  has_outer_cmp, outer_op, outer_k,
								  ret_dom, cec, depth + 1);
				ts_constrain_leaf_cond(a, &fs, ret_e->conditional, false, cec, depth + 1);
			}
			if (!fs.infeasible && erase_expr_mod_vars(&fs, ret_e->conditional, cec))
				constrain_inline_ret_expr(a, &fs, ret_e->cond_false, want_true,
							  has_outer_cmp, outer_op, outer_k,
							  ret_dom, cec, depth + 1);
			ts_val_state_free(s);
			s->infeasible = true;
			ts_val_state_union(s, &ts);
			ts_val_state_union(s, &fs);
			ts_val_state_free(&ts);
			ts_val_state_free(&fs);
			return;
		}
		bool can_t = !ts_expr_refs_mod_vars(ret_e->conditional, ret_e->cond_true);
		bool can_f = !ts_expr_refs_mod_vars(ret_e->conditional, ret_e->cond_false);
		struct ts_val_state ts = ts_val_state_clone(s);
		struct ts_val_state fs = ts_val_state_clone(s);
		if (can_t)
			ts_constrain_leaf_cond(a, &ts, ret_e->conditional, true, cec, depth + 1);
		if (!ts.infeasible && erase_expr_mod_vars(&ts, ret_e->conditional, cec))
			constrain_inline_ret_expr(a, &ts, ret_e->cond_true, want_true,
						  has_outer_cmp, outer_op, outer_k,
						  ret_dom, cec, depth + 1);
		if (can_f)
			ts_constrain_leaf_cond(a, &fs, ret_e->conditional, false, cec, depth + 1);
		if (!fs.infeasible && erase_expr_mod_vars(&fs, ret_e->conditional, cec))
			constrain_inline_ret_expr(a, &fs, ret_e->cond_false, want_true,
						  has_outer_cmp, outer_op, outer_k,
						  ret_dom, cec, depth + 1);
		ts_val_state_free(s);
		s->infeasible = true;
		ts_val_state_union(s, &ts);
		ts_val_state_union(s, &fs);
		ts_val_state_free(&ts);
		ts_val_state_free(&fs);
		return;
	}
	int eff_op = want_true ? outer_op : negate_cmp_op(outer_op);
	struct ts_range_set allowed = ts_rs_for_cmp(ret_dom, eff_op, outer_k);
	if (ts_rs_empty(&allowed)) {
		ts_rs_free(&allowed);
		s->infeasible = true;
		return;
	}
	struct ts_range_set cur;
	if (ts_eval_pure_expr_range(a, ret_e, s, cec, depth + 1, &cur)) {
		struct ts_range_set proj = ts_rs_reproject(&cur, ret_dom);
		struct ts_range_set inter = ts_rs_intersect(&proj, &allowed);
		bool empty = ts_rs_empty(&inter);
		ts_rs_free(&cur);
		ts_rs_free(&proj);
		ts_rs_free(&inter);
		if (empty) {
			ts_rs_free(&allowed);
			s->infeasible = true;
			return;
		}
	}
	if (is_guaranteed_zero_or_one(a, ret_e, 0)) {
		struct ts_int z = ts_int_from_u64(0), o = ts_int_from_u64(1);
		bool can0 = ts_rs_intersects(&allowed, z, z);
		bool can1 = ts_rs_intersects(&allowed, o, o);
		ts_rs_free(&allowed);
		if (!can0 && !can1)
			s->infeasible = true;
		else if (can1 && !can0)
			ts_constrain_leaf_cond(a, s, ret_e, true, cec, depth + 1);
		else if (can0 && !can1)
			ts_constrain_leaf_cond(a, s, ret_e, false, cec, depth + 1);
		return;
	}
	ts_rs_free(&allowed);
	constrain_expr_cmp(a, s, ret_e, eff_op, outer_k, cec, depth + 1);
}

static void constrain_inline_returns(struct ts_analyzer *a, struct ts_val_state *state,
				     const struct ts_trivial_inline *info,
				     const struct ts_range_eval_ctx *ec, unsigned int depth,
				     bool want_true, bool has_outer_cmp, int outer_op,
				     struct ts_int outer_k, const struct ts_domain *ret_dom)
{
	struct ts_range_eval_ctx cec = *ec;
	cec.escaped = info->callee_escaped;
	cec.nr_escaped = info->nr_callee_escaped;

	if (info->single_ret) {
		constrain_inline_ret_expr(a, state, info->single_ret, want_true,
					  has_outer_cmp, outer_op, outer_k, ret_dom, &cec, depth);
		return;
	}

	struct ts_val_state tstate = ts_val_state_clone(state);
	struct ts_val_state fstate = ts_val_state_clone(state);

	ts_constrain_leaf_cond(a, &tstate, info->cond_expr, true, &cec, depth);
	if (!tstate.infeasible)
		constrain_inline_ret_expr(a, &tstate, info->then_ret, want_true,
					  has_outer_cmp, outer_op, outer_k, ret_dom, &cec, depth);

	ts_constrain_leaf_cond(a, &fstate, info->cond_expr, false, &cec, depth);
	if (!fstate.infeasible)
		constrain_inline_ret_expr(a, &fstate, info->else_ret, want_true,
					  has_outer_cmp, outer_op, outer_k, ret_dom, &cec, depth);

	ts_val_state_free(state);
	state->infeasible = true;
	ts_val_state_union(state, &tstate);
	ts_val_state_union(state, &fstate);
	ts_val_state_free(&tstate);
	ts_val_state_free(&fstate);
}

void ts_constrain_leaf_cond(struct ts_analyzer *a, struct ts_val_state *state,
			    struct expression *cond, bool want_true,
			    const struct ts_range_eval_ctx *ec, unsigned int depth)
{
	if (depth == 0 && a->inline_depth == 0)
		a->eval_step_count = 0;
	if (state->infeasible || !cond || ++a->eval_step_count > TS_MAX_EVAL_STEPS ||
	    depth > TS_MAX_CONSTRAIN_DEPTH) {
		if (cond && (a->eval_step_count > TS_MAX_EVAL_STEPS ||
			     depth > TS_MAX_CONSTRAIN_DEPTH))
			a->inline_hit_cutoff = true;
		return;
	}

	cond = ts_strip_noop_wrappers(cond);
	if (!cond)
		return;

	bool is_compound = (cond->type == EXPR_CONDITIONAL || cond->type == EXPR_SELECT ||
			    (cond->type == EXPR_PREOP && cond->op == '!') ||
			    is_logical_op(cond) || cond->type == EXPR_COMMA);
	struct ts_domain cdom = { 0 };
	if (cond->ctype && ts_domain_for_scalar(cond->ctype, &cdom)) {
		struct ts_range_set allowed = ts_rs_truth(&cdom, want_true);
		if (!is_compound) {
			struct ts_range_set cur;
			if (ts_eval_pure_expr_range(a, cond, state, ec, depth + 1, &cur)) {
				struct ts_range_set inter = ts_rs_intersect(&allowed, &cur);
				ts_rs_free(&allowed);
				ts_rs_free(&cur);
				allowed = inter;
				if (ts_rs_empty(&allowed)) {
					ts_rs_free(&allowed);
					state->infeasible = true;
					return;
				}
			}
		} else {
			const struct ts_range_set *old = ts_val_state_find_expr_const(state, cond);
			if (old) {
				struct ts_range_set oproj = ts_rs_reproject(old, &cdom);
				struct ts_range_set inter = ts_rs_intersect(&allowed, &oproj);
				ts_rs_free(&oproj);
				ts_rs_free(&allowed);
				allowed = inter;
				if (ts_rs_empty(&allowed)) {
					ts_rs_free(&allowed);
					state->infeasible = true;
					return;
				}
			}
		}
		ts_val_state_set_expr(state, cond, allowed);
	}

	/* Cast */
	if (cond->type == EXPR_CAST || cond->type == EXPR_FORCE_CAST ||
	    cond->type == EXPR_IMPLIED_CAST) {
		if (is_bool_sym(cond->ctype) || ts_is_value_preserving_cast(cond) ||
		    ts_is_bijective_reinterpret_cast(cond))
			ts_constrain_leaf_cond(a, state, cond->cast_expression, want_true, ec, depth + 1);
		return;
	}

	/* Call */
	if (cond->type == EXPR_CALL) {
		if (ts_is_builtin_expect_call(cond) && cond->args) {
			struct expression *arg0 = first_expression(cond->args);
			if (!call_arg_clobbered_by_sibling(cond->args, arg0, 0))
				ts_constrain_leaf_cond(a, state, arg0,
						       want_true, ec, depth + 1);
			return;
		}
		struct ts_trivial_inline *info = ts_lookup_trivial_inline_body(cond);
		if (!info || is_active_inline(a, info->def_fn))
			return;

		/* Check if any arg is a tracked var or has known range before burning budget */
		bool relevant = false;
		unsigned int nargs = expression_list_size(cond->args);
		struct ts_range_set *arg_ranges = ts_xcalloc(nargs ? nargs : 1, sizeof(*arg_ranges));
		bool *has_ar = ts_xcalloc(nargs ? nargs : 1, sizeof(*has_ar));
		unsigned int idx = 0;
		struct expression *arg;
		FOR_EACH_PTR(cond->args, arg) {
			bool clobbered = call_arg_clobbered_by_sibling(cond->args, arg, idx);
			struct ts_domain adom;
			if (!clobbered && arg && ts_domain_for_scalar(arg->ctype, &adom)) {
				struct ts_range_set ar;
				if (ts_eval_pure_expr_range(a, arg, state, ec, depth + 1, &ar)) {
					struct ts_range_set full = ts_rs_full(&adom);
					if (!ts_rs_subset_of_set(&full, &ar)) {
						arg_ranges[idx] = ar;
						has_ar[idx] = true;
						relevant = true;
					} else {
						ts_rs_free(&ar);
					}
					ts_rs_free(&full);
				}
			}
			if (!clobbered && ts_extract_trackable_var(arg, ec->escaped, ec->nr_escaped))
				relevant = true;
			idx++;
		} END_FOR_EACH_PTR(arg);

		if (!relevant || a->inline_expansion_count >= TS_MAX_INLINE_EXPANSIONS) {
			if (relevant)
				a->inline_hit_cutoff = true;
			for (unsigned int i = 0; i < nargs; i++)
				if (has_ar[i])
					ts_rs_free(&arg_ranges[i]);
			free(arg_ranges);
			free(has_ar);
			return;
		}

		struct ts_val_state cstate;
		ts_val_state_init(&cstate);
		for (unsigned int i = 0; i < nargs; i++) {
			struct symbol *pvd = inline_param_sym(info, i);
			struct ts_domain pdom;
			if (has_ar[i] && pvd && ts_domain_for_scalar(pvd, &pdom))
				ts_val_state_set_var(&cstate, pvd,
						     convert_arg_range_to_param(&arg_ranges[i],
										pvd, &pdom));
			if (has_ar[i])
				ts_rs_free(&arg_ranges[i]);
		}
		free(arg_ranges);
		free(has_ar);

		if (push_inline_scope(a, info)) {
			constrain_inline_returns(a, &cstate, info, ec, depth + 1, want_true,
						 false, 0, ts_int_from_u64(0), &cdom);
			pop_inline_scope(a);
		}
		if (cstate.infeasible) {
			state->infeasible = true;
		} else {
			idx = 0;
			FOR_EACH_PTR(cond->args, arg) {
				struct symbol *pvd = inline_param_sym(info, idx);
				struct ts_range_set *pr = pvd ? ts_val_state_find_var(&cstate, pvd) : NULL;
				if (pr && !call_arg_clobbered_by_sibling(cond->args, arg, idx)) {
					struct symbol *cvd = ts_extract_trackable_var(arg, ec->escaped,
										      ec->nr_escaped);
					struct ts_domain cvdom, pdom;
					if (cvd && ts_domain_for_scalar(cvd, &cvdom) &&
					    ts_domain_for_scalar(pvd, &pdom)) {
						struct ts_range_set mapped;
						if (map_param_range_back(pr, pvd, &pdom, cvd,
									 &cvdom, &mapped)) {
							ts_restrict_var_range(state, cvd, &cvdom,
									      &mapped);
							ts_rs_free(&mapped);
							if (state->infeasible)
								break;
						}
					}
				}
				idx++;
			} END_FOR_EACH_PTR(arg);
		}
		ts_val_state_free(&cstate);
		return;
	}

	/* Statement expression */
	if (cond->type == EXPR_STATEMENT) {
		struct expression *inner = ts_extract_pure_stmt_expr(cond);
		if (inner)
			ts_constrain_leaf_cond(a, state, inner, want_true, ec, depth + 1);
		else if ((inner = get_stmt_expr_local_value(cond)))
			ts_constrain_leaf_cond(a, state, inner, want_true, ec, depth + 1);
		return;
	}

	/* Unary ! */
	if (cond->type == EXPR_PREOP && cond->op == '!') {
		ts_constrain_leaf_cond(a, state, cond->unop, !want_true, ec, depth + 1);
		return;
	}

	/* Trackable variable */
	struct symbol *vd = ts_extract_trackable_var(cond, ec->escaped, ec->nr_escaped);
	if (vd) {
		struct ts_domain vdom;
		if (ts_domain_for_scalar(vd, &vdom)) {
			struct ts_range_set t = ts_rs_truth(&vdom, want_true);
			ts_restrict_var_range(state, vd, &vdom, &t);
			ts_rs_free(&t);
		}
		return;
	}

	/* Comma */
	if (cond->type == EXPR_COMMA) {
		if (!ts_expr_refs_mod_vars(cond->right, cond->left))
			ts_constrain_leaf_cond(a, state, cond->right, want_true, ec, depth + 1);
		return;
	}

	/* Logical && / || */
	if (is_logical_op(cond)) {
		bool is_and = (cond->op == SPECIAL_LOGICAL_AND);
		bool can_lhs = !ts_expr_refs_mod_vars(cond->left, cond->right);
		if (want_true == is_and) {
			if (can_lhs)
				ts_constrain_leaf_cond(a, state, cond->left, want_true, ec, depth + 1);
			if (!state->infeasible && erase_expr_mod_vars(state, cond->left, ec))
				ts_constrain_leaf_cond(a, state, cond->right, want_true, ec, depth + 1);
		} else {
			struct ts_val_state ls = ts_val_state_clone(state);
			struct ts_val_state rs = ts_val_state_clone(state);
			if (can_lhs)
				ts_constrain_leaf_cond(a, &ls, cond->left, want_true, ec, depth + 1);
			if (erase_expr_mod_vars(&rs, cond->left, ec))
				ts_constrain_leaf_cond(a, &rs, cond->right, want_true, ec, depth + 1);
			ts_val_state_free(state);
			state->infeasible = true;
			ts_val_state_union(state, &ls);
			ts_val_state_union(state, &rs);
			ts_val_state_free(&ls);
			ts_val_state_free(&rs);
		}
		return;
	}

	/* Comparisons */
	if (is_cmp_op(cond)) {
		if (ts_expr_refs_mod_vars(cond->left, cond->right) ||
		    ts_expr_refs_mod_vars(cond->right, cond->left))
			return;
		struct ts_range_set rr, lr;
		struct ts_int rk, lk;
		bool has_rk = ts_eval_pure_expr_range(a, cond->right, state, ec, depth + 1, &rr) &&
			      ts_rs_is_single(&rr, &rk);
		ts_rs_free(&rr);
		if (has_rk) {
			int eff = want_true ? cond->op : negate_cmp_op(cond->op);
			if (constrain_expr_cmp(a, state, cond->left, eff, rk, ec, depth + 1))
				return;
		}
		bool has_lk = ts_eval_pure_expr_range(a, cond->left, state, ec, depth + 1, &lr) &&
			      ts_rs_is_single(&lr, &lk);
		ts_rs_free(&lr);
		if (has_lk) {
			int rop = reverse_cmp_op(cond->op);
			int eff = want_true ? rop : negate_cmp_op(rop);
			if (constrain_expr_cmp(a, state, cond->right, eff, lk, ec, depth + 1))
				return;
		}
		for (int side = 0; side < 2; side++) {
			bool has_k = (side == 0) ? has_rk : has_lk;
			struct ts_int k = (side == 0) ? rk : lk;
			struct expression *sub = (side == 0) ? cond->left : cond->right;
			if (!has_k)
				continue;
			if (is_eq_op(cond) && ts_int_is_zero(k)) {
				bool eq = ((cond->op == SPECIAL_EQUAL) == want_true);
				ts_constrain_leaf_cond(a, state, sub, !eq, ec, depth + 1);
				return;
			}
			if (!is_guaranteed_zero_or_one(a, sub, 0))
				continue;
			struct ts_domain sdom;
			if (!sub || !sub->ctype || !ts_domain_for_scalar(sub->ctype, &sdom))
				continue;
			int op_side = (side == 0) ? cond->op : reverse_cmp_op(cond->op);
			int eff_op = want_true ? op_side : negate_cmp_op(op_side);
			struct ts_range_set allowed = ts_rs_for_cmp(&sdom, eff_op, k);
			struct ts_int z = ts_int_from_u64(0), o = ts_int_from_u64(1);
			bool can0 = ts_rs_intersects(&allowed, z, z);
			bool can1 = ts_rs_intersects(&allowed, o, o);
			ts_rs_free(&allowed);
			if (!can0 && !can1)
				state->infeasible = true;
			else if (can1 && !can0)
				ts_constrain_leaf_cond(a, state, sub, true, ec, depth + 1);
			else if (can0 && !can1)
				ts_constrain_leaf_cond(a, state, sub, false, ec, depth + 1);
			return;
		}
		return;
	}

	/* Conditional (ternary & GNU binary conditional) */
	if (cond->type == EXPR_CONDITIONAL || cond->type == EXPR_SELECT) {
		if (!cond->cond_true) {
			bool can_common = !ts_expr_refs_mod_vars(cond->conditional, cond->cond_false);
			if (!want_true) {
				if (can_common)
					ts_constrain_leaf_cond(a, state, cond->conditional, false, ec, depth + 1);
				if (!state->infeasible && erase_expr_mod_vars(state, cond->conditional, ec))
					ts_constrain_leaf_cond(a, state, cond->cond_false, false, ec, depth + 1);
			} else {
				struct ts_val_state ls = ts_val_state_clone(state);
				struct ts_val_state rs = ts_val_state_clone(state);
				if (can_common) {
					ts_constrain_leaf_cond(a, &ls, cond->conditional, true, ec, depth + 1);
					ts_constrain_leaf_cond(a, &rs, cond->conditional, false, ec, depth + 1);
				}
				if (!rs.infeasible && erase_expr_mod_vars(&rs, cond->conditional, ec))
					ts_constrain_leaf_cond(a, &rs, cond->cond_false, true, ec, depth + 1);
				ts_val_state_free(state);
				state->infeasible = true;
				ts_val_state_union(state, &ls);
				ts_val_state_union(state, &rs);
				ts_val_state_free(&ls);
				ts_val_state_free(&rs);
			}
			return;
		}
		bool can_t = !ts_expr_refs_mod_vars(cond->conditional, cond->cond_true);
		bool can_f = !ts_expr_refs_mod_vars(cond->conditional, cond->cond_false);
		struct ts_val_state ts = ts_val_state_clone(state);
		struct ts_val_state fs = ts_val_state_clone(state);
		if (can_t)
			ts_constrain_leaf_cond(a, &ts, cond->conditional, true, ec, depth + 1);
		if (!ts.infeasible && erase_expr_mod_vars(&ts, cond->conditional, ec))
			ts_constrain_leaf_cond(a, &ts, cond->cond_true, want_true, ec, depth + 1);
		if (can_f)
			ts_constrain_leaf_cond(a, &fs, cond->conditional, false, ec, depth + 1);
		if (!fs.infeasible && erase_expr_mod_vars(&fs, cond->conditional, ec))
			ts_constrain_leaf_cond(a, &fs, cond->cond_false, want_true, ec, depth + 1);
		ts_val_state_free(state);
		state->infeasible = true;
		ts_val_state_union(state, &ts);
		ts_val_state_union(state, &fs);
		ts_val_state_free(&ts);
		ts_val_state_free(&fs);
	}
}

/* ========================================================================
 * Switch Case Table & Branch Edge Kinds
 * ======================================================================== */

void ts_free_switch_table(struct ts_switch_table *t)
{
	if (!t)
		return;
	for (unsigned int i = 0; i < t->nr_cases; i++)
		ts_rs_free(&t->cases[i].set);
	free(t->cases);
	for (unsigned int i = 0; i < t->nr_succ_edges; i++)
		ts_rs_free(&t->succ_edges[i].set);
	free(t->succ_edges);
	ts_rs_free(&t->default_set);
	memset(t, 0, sizeof(*t));
}

static int cmp_ts_range_lo(const void *pa, const void *pb)
{
	const struct ts_range *a = pa, *b = pb;
	int c = ts_int_cmp(a->lo, b->lo);
	if (c != 0)
		return c;
	return ts_int_cmp(a->hi, b->hi);
}

static int cmp_switch_case_stmt(const void *pa, const void *pb)
{
	const struct ts_switch_case_entry *a = pa, *b = pb;
	uintptr_t xa = (uintptr_t)a->case_stmt;
	uintptr_t xb = (uintptr_t)b->case_stmt;
	return (xa > xb) - (xa < xb);
}

static const struct ts_switch_case_entry *
find_switch_case_entry(const struct ts_switch_table *t, const struct statement *cs)
{
	uintptr_t key = (uintptr_t)cs;
	unsigned int lo = 0, hi = t->nr_cases;
	while (lo < hi) {
		unsigned int mid = lo + (hi - lo) / 2;
		uintptr_t cur = (uintptr_t)t->cases[mid].case_stmt;
		if (cur < key)
			lo = mid + 1;
		else if (cur > key)
			hi = mid;
		else
			return &t->cases[mid];
	}
	return NULL;
}

struct ts_switch_succ_pair {
	const struct ts_cfg_block *succ;
	struct statement *case_stmt;
};

static int cmp_switch_succ_pair(const void *pa, const void *pb)
{
	const struct ts_switch_succ_pair *a = pa, *b = pb;
	uintptr_t xa = (uintptr_t)a->succ;
	uintptr_t xb = (uintptr_t)b->succ;
	return (xa > xb) - (xa < xb);
}

static struct ts_range_set merge_raw_ranges(struct ts_range *raw, unsigned int nr_raw)
{
	struct ts_range_set out;
	ts_rs_init(&out);
	if (nr_raw == 0)
		return out;
	qsort(raw, nr_raw, sizeof(*raw), cmp_ts_range_lo);
	out.ranges = ts_xmalloc(nr_raw * sizeof(*out.ranges));
	out.cap = nr_raw;
	out.ranges[0] = raw[0];
	out.nr = 1;
	for (unsigned int i = 1; i < nr_raw; i++) {
		struct ts_range *last = &out.ranges[out.nr - 1];
		struct ts_int adj = ts_int_add_u64(last->hi, 1);
		if (ts_int_cmp(raw[i].lo, adj) <= 0) {
			if (ts_int_cmp(raw[i].hi, last->hi) > 0)
				last->hi = raw[i].hi;
		} else {
			out.ranges[out.nr++] = raw[i];
		}
	}
	return out;
}

const struct ts_switch_table *ts_get_switch_table(struct ts_analyzer *a,
						  const struct ts_cfg_block *sw_bb,
						  const struct ts_domain *dom)
{
	for (unsigned int i = 0; i < a->nr_switch_cache; i++) {
		if (a->switch_cache[i].sw_bb == sw_bb && ts_domain_eq(&a->switch_cache[i].dom, dom))
			return a->switch_cache[i].table;
	}

	if (a->nr_switch_cache == a->cap_switch_cache) {
		a->cap_switch_cache = a->cap_switch_cache ? a->cap_switch_cache * 2 : 4;
		a->switch_cache = ts_xrealloc(a->switch_cache,
					  a->cap_switch_cache * sizeof(*a->switch_cache));
	}
	unsigned int idx = a->nr_switch_cache++;
	struct ts_switch_table *t = ts_xcalloc(1, sizeof(*t));
	a->switch_cache[idx].sw_bb = sw_bb;
	a->switch_cache[idx].dom = *dom;
	a->switch_cache[idx].table = t;
	t->valid = true;

	struct statement *sw = sw_bb ? sw_bb->term_stmt : NULL;
	struct ts_range_set all;
	ts_rs_init(&all);
	struct ts_range *raw = NULL;
	unsigned int nr_raw = 0, cap_raw = 0;

	if (sw && sw->switch_case) {
		unsigned int promo_bits;
		bool promo_unsigned;
		ts_switch_promoted_domain(sw->switch_expression ? sw->switch_expression->ctype : NULL,
					  dom, &promo_bits, &promo_unsigned);
		unsigned int cap_cases = 0;
		struct symbol *csym;
		FOR_EACH_PTR(sw->switch_case->symbol_list, csym) {
			struct statement *cs = csym->stmt;
			if (!cs || !cs->case_expression)
				continue;
			struct ts_int lo, hi;
			if (!ts_eval_ice(cs->case_expression, &lo, NULL)) {
				t->valid = false;
				break;
			}
			if (cs->case_to) {
				if (!ts_eval_ice(cs->case_to, &hi, NULL)) {
					t->valid = false;
					break;
				}
			} else {
				hi = lo;
			}
			lo = ts_int_trunc(lo, promo_bits, promo_unsigned);
			hi = ts_int_trunc(hi, promo_bits, promo_unsigned);
			struct ts_range_set cset = ts_rs_closed(dom, lo, hi);
			for (unsigned int ri = 0; ri < cset.nr; ri++) {
				if (nr_raw == cap_raw) {
					cap_raw = cap_raw ? cap_raw * 2 : 16;
					raw = ts_xrealloc(raw, cap_raw * sizeof(*raw));
				}
				raw[nr_raw++] = cset.ranges[ri];
			}

			if (t->nr_cases == cap_cases) {
				cap_cases = cap_cases ? cap_cases * 2 : 8;
				t->cases = ts_xrealloc(t->cases, cap_cases * sizeof(*t->cases));
			}
			t->cases[t->nr_cases].case_stmt = cs;
			t->cases[t->nr_cases].set = cset;
			t->nr_cases++;
		} END_FOR_EACH_PTR(csym);
	}

	if (t->valid) {
		if (t->nr_cases > 1)
			qsort(t->cases, t->nr_cases, sizeof(*t->cases), cmp_switch_case_stmt);
		all = merge_raw_ranges(raw, nr_raw);
		t->default_set = ts_rs_complement(&all, dom);

		if (sw_bb && sw_bb->nr_succs > 0 && sw_bb->switch_cases) {
			unsigned int nsucc = sw_bb->nr_succs;
			struct ts_switch_succ_pair *pairs = ts_xmalloc(nsucc * sizeof(*pairs));
			for (unsigned int i = 0; i < nsucc; i++) {
				pairs[i].succ = sw_bb->succs[i];
				pairs[i].case_stmt = sw_bb->switch_cases[i];
			}
			if (nsucc > 1)
				qsort(pairs, nsucc, sizeof(*pairs), cmp_switch_succ_pair);
			t->succ_pred = sw_bb;
			t->succ_edges = ts_xmalloc(nsucc * sizeof(*t->succ_edges));
			struct ts_range *eraw = NULL;
			unsigned int cap_eraw = 0;
			unsigned int i = 0;
			while (i < nsucc) {
				const struct ts_cfg_block *s = pairs[i].succ;
				unsigned int nr_eraw = 0;
				while (i < nsucc && pairs[i].succ == s) {
					const struct statement *cs = pairs[i].case_stmt;
					const struct ts_range_set *src = NULL;
					if (!cs || !cs->case_expression) {
						src = &t->default_set;
					} else {
						const struct ts_switch_case_entry *ce =
							find_switch_case_entry(t, cs);
						if (ce)
							src = &ce->set;
					}
					if (src && src->nr > 0) {
						if (nr_eraw + src->nr > cap_eraw) {
							cap_eraw = cap_eraw ? cap_eraw * 2 : 16;
							while (cap_eraw < nr_eraw + src->nr)
								cap_eraw *= 2;
							eraw = ts_xrealloc(eraw, cap_eraw * sizeof(*eraw));
						}
						memcpy(&eraw[nr_eraw], src->ranges,
						       src->nr * sizeof(*eraw));
						nr_eraw += src->nr;
					}
					i++;
				}
				t->succ_edges[t->nr_succ_edges].succ = s;
				t->succ_edges[t->nr_succ_edges].set = merge_raw_ranges(eraw, nr_eraw);
				t->nr_succ_edges++;
			}
			free(eraw);
			free(pairs);
		}
	} else {
		for (unsigned int i = 0; i < t->nr_cases; i++)
			ts_rs_free(&t->cases[i].set);
		free(t->cases);
		t->cases = NULL;
		t->nr_cases = 0;
	}
	free(raw);
	ts_rs_free(&all);
	return t;
}

struct ts_range_set ts_get_switch_edge_set(const struct ts_switch_table *t,
					   const struct ts_cfg_block *pred,
					   const struct ts_cfg_block *succ)
{
	struct ts_range_set out;
	ts_rs_init(&out);
	if (!t || !t->valid || !pred)
		return out;

	if (t->succ_pred == pred && t->nr_succ_edges > 0) {
		uintptr_t key = (uintptr_t)succ;
		unsigned int lo = 0, hi = t->nr_succ_edges;
		while (lo < hi) {
			unsigned int mid = lo + (hi - lo) / 2;
			uintptr_t cur = (uintptr_t)t->succ_edges[mid].succ;
			if (cur < key)
				lo = mid + 1;
			else if (cur > key)
				hi = mid;
			else
				return ts_rs_clone(&t->succ_edges[mid].set);
		}
		return ts_rs_clone(&t->default_set);
	}

	bool matched_any = false;
	for (unsigned int i = 0; i < pred->nr_succs; i++) {
		if (pred->succs[i] != succ)
			continue;
		matched_any = true;
		struct statement *cs = pred->switch_cases ? pred->switch_cases[i] : NULL;
		if (!cs || !cs->case_expression) {
			struct ts_range_set u = ts_rs_union(&out, &t->default_set);
			ts_rs_free(&out);
			out = u;
		} else {
			const struct ts_switch_case_entry *ce = find_switch_case_entry(t, cs);
			if (ce) {
				struct ts_range_set u = ts_rs_union(&out, &ce->set);
				ts_rs_free(&out);
				out = u;
			}
		}
	}
	if (!matched_any)
		return ts_rs_clone(&t->default_set);
	return out;
}

void ts_get_branch_edge_kinds(const struct ts_cfg_block *pred, const struct ts_cfg_block *succ,
			      bool *matches_true, bool *matches_false)
{
	*matches_true = (pred && pred->nr_succs > 0 && pred->succs[0] == succ);
	*matches_false = (pred && pred->nr_succs > 1 && pred->succs[1] == succ);
}

/* ========================================================================
 * Caller-Side Trylock Condition Evaluation (ThreadSafetyTrylockCond.cpp)
 * ======================================================================== */

static void free_cond_res(struct ts_trylock_cond_res *r)
{
	ts_rs_free(&r->true_set);
	ts_rs_free(&r->false_set);
	ts_rs_free(&r->short_circuit_true);
	ts_rs_free(&r->short_circuit_false);
	memset(r, 0, sizeof(*r));
}

static struct ts_trylock_cond_res clone_cond_res(const struct ts_trylock_cond_res *r)
{
	struct ts_trylock_cond_res out = *r;
	out.true_set = ts_rs_clone(&r->true_set);
	out.false_set = ts_rs_clone(&r->false_set);
	out.short_circuit_true = ts_rs_clone(&r->short_circuit_true);
	out.short_circuit_false = ts_rs_clone(&r->short_circuit_false);
	return out;
}

static void swap_range_sets(struct ts_range_set *a, struct ts_range_set *b)
{
	struct ts_range_set tmp = *a;
	*a = *b;
	*b = tmp;
}

static void ensure_logical_terms_index(struct ts_cfg *cfg)
{
	if (cfg->logical_terms_built)
		return;
	cfg->logical_terms_built = true;

	unsigned int count = 0;
	for (unsigned int i = 0; i < cfg->nr_rpo; i++) {
		struct ts_cfg_block *b = cfg->rpo[i];
		if ((b->term_kind == TS_TERM_LOGICAL_AND || b->term_kind == TS_TERM_LOGICAL_OR) &&
		    b->term_expr)
			count++;
	}
	if (count == 0)
		return;
	unsigned int cap = 16;
	while (cap < count * 2)
		cap *= 2;
	cfg->logical_terms = ts_xcalloc(cap, sizeof(*cfg->logical_terms));
	cfg->logical_terms_cap = cap;
	size_t mask = cap - 1;

	for (unsigned int i = 0; i < cfg->nr_rpo; i++) {
		struct ts_cfg_block *b = cfg->rpo[i];
		if ((b->term_kind != TS_TERM_LOGICAL_AND && b->term_kind != TS_TERM_LOGICAL_OR) ||
		    !b->term_expr)
			continue;
		size_t h = ts_ptr_hash(b->term_expr) & mask;
		while (cfg->logical_terms[h].term_expr) {
			if (cfg->logical_terms[h].term_expr == b->term_expr) {
				if (cfg->logical_terms[h].block_id != b->id)
					cfg->logical_terms[h].block_id = UINT_MAX - 1;
				goto next_blk;
			}
			h = (h + 1) & mask;
		}
		cfg->logical_terms[h].term_expr = b->term_expr;
		cfg->logical_terms[h].block_id = b->id;
next_blk:;
	}
}

static unsigned int get_logical_lhs_ctx(struct ts_analyzer *a, struct expression *bo,
					unsigned int ctx_id)
{
	if (!bo || ctx_id == 0)
		return ctx_id;
	if (a->inline_depth == 0 && a->cfg) {
		ensure_logical_terms_index(a->cfg);
		if (a->cfg->logical_terms_cap > 0) {
			size_t mask = a->cfg->logical_terms_cap - 1;
			size_t h = ts_ptr_hash(bo) & mask;
			while (a->cfg->logical_terms[h].term_expr) {
				if (a->cfg->logical_terms[h].term_expr == bo) {
					unsigned int bid = a->cfg->logical_terms[h].block_id;
					if (bid < a->cfg->nr_blocks)
						return a->vmap.block_exit_ctx[bid];
					break;
				}
				h = (h + 1) & mask;
			}
		}
	}
	struct symbol **rmod = NULL;
	unsigned int nrmod = 0;
	bool depth_exceeded = false;
	scan_trylock_vars_internal(NULL, bo->right, NULL, NULL, &rmod, &nrmod, &depth_exceeded);
	if (depth_exceeded) {
		free(rmod);
		return 0;
	}
	for (unsigned int i = 0; i < nrmod; i++)
		ctx_id = ts_vmap_clear_def_if_set(a, rmod[i], ctx_id);
	free(rmod);
	return ctx_id;
}

static bool eval_trylock_cmp_const(struct ts_analyzer *a, struct expression *side,
				   unsigned int ctx_id, struct ts_int *out)
{
	if (!side || !side->ctype)
		return false;
	if (is_int_or_enum_sym(side->ctype)) {
		if (ts_eval_runtime_const(side, out))
			return true;
		unsigned int sctx = ctx_id;
		struct expression *u = ts_skip_value_preserving_wrappers(a, side, &sctx, false);
		if (u && u != side && u->ctype && is_int_or_enum_sym(u->ctype) &&
		    ts_eval_runtime_const(u, out)) {
			struct ts_domain sdom;
			if (ts_domain_for_scalar(side->ctype, &sdom))
				*out = ts_int_trunc(*out, sdom.bits, sdom.is_unsigned);
			return true;
		}
		return false;
	}
	if (is_ptr_sym(side->ctype) || is_nullptr_sym(side->ctype)) {
		unsigned int sctx = ctx_id;
		struct expression *u = ts_skip_value_preserving_wrappers(a, side, &sctx, false);
		struct expression *target = (u && u->ctype &&
					     (is_ptr_sym(u->ctype) || is_nullptr_sym(u->ctype)))
						    ? u : side;
		struct ts_val_state empty;
		ts_val_state_init(&empty);
		struct ts_range_eval_ctx ec = {
			.escaped = a->vmap.escaped_vars,
			.nr_escaped = a->vmap.nr_escaped,
		};
		struct ts_range_set r;
		bool ok = ts_eval_pure_expr_range(a, target, &empty, &ec, 0, &r) &&
			  ts_rs_is_single(&r, out);
		ts_rs_free(&r);
		return ok;
	}
	return false;
}

static struct ts_trylock_cond_res
eval_inline_call_range_cond(struct ts_analyzer *a, struct expression *call,
			    unsigned int ctx_id, bool has_outer_cmp, int outer_op,
			    struct ts_int outer_k)
{
	struct ts_trylock_cond_res empty = { 0 };
	struct ts_domain ret_dom;

	if (!call || call->type != EXPR_CALL || !ts_domain_for_scalar(call->ctype, &ret_dom))
		return empty;

	struct expression *target_call = NULL;
	unsigned int target_ctx = ctx_id;
	unsigned int target_params[16];
	unsigned int nr_target_params = 0;
	unsigned int idx = 0;
	struct expression *arg;

	FOR_EACH_PTR(call->args, arg) {
		unsigned int actx = ctx_id;
		struct expression *at = unwrap_trylock_call(a, arg, &actx);
		if (at) {
			if (target_call && target_call != at)
				return empty;
			target_call = at;
			target_ctx = actx;
			if (nr_target_params >= 16)
				return empty;
			target_params[nr_target_params++] = idx;
		}
		idx++;
	} END_FOR_EACH_PTR(arg);

	if (!target_call || nr_target_params == 0)
		return empty;
	struct symbol *target_callee = ts_get_trylock_callee(target_call);
	if (!target_callee)
		return empty;

	struct ts_trivial_inline *info = ts_get_trivial_inline_body(a, call);
	if (!info)
		return empty;

	struct ts_domain tdom = ts_get_trylock_call_domain(target_call);
	struct ts_val_state base_state;
	ts_val_state_init(&base_state);

	idx = 0;
	FOR_EACH_PTR(call->args, arg) {
		struct symbol *pvd = inline_param_sym(info, idx);
		struct ts_domain pdom;
		bool is_target = false;
		for (unsigned int k = 0; k < nr_target_params; k++) {
			if (target_params[k] == idx) {
				is_target = true;
				break;
			}
		}
		if (is_target) {
			if (!pvd || !ts_domain_for_scalar(pvd, &pdom) ||
			    call_arg_clobbered_by_sibling(call->args, arg, idx)) {
				ts_val_state_free(&base_state);
				return empty;
			}
			struct ts_range_set full = ts_rs_full(&tdom);
			ts_val_state_set_var(&base_state, pvd,
					     convert_arg_range_to_param(&full, pvd, &pdom));
			ts_rs_free(&full);
		} else if (pvd && ts_domain_for_scalar(pvd, &pdom) &&
			   !call_arg_clobbered_by_sibling(call->args, arg, idx)) {
			unsigned int actx = ctx_id;
			struct expression *ae = ts_skip_value_preserving_wrappers(a, arg, &actx, false);
			struct ts_val_state est;
			ts_val_state_init(&est);
			struct ts_range_eval_ctx ec = {
				.escaped = a->vmap.escaped_vars,
				.nr_escaped = a->vmap.nr_escaped,
			};
			struct ts_range_set ar;
			if (ae && ts_eval_pure_expr_range(a, ae, &est, &ec, 0, &ar)) {
				ts_val_state_set_var(&base_state, pvd,
						     convert_arg_range_to_param(&ar, pvd, &pdom));
				ts_rs_free(&ar);
			}
		}
		idx++;
	} END_FOR_EACH_PTR(arg);

	struct ts_range_eval_ctx cec = {
		.escaped = info->callee_escaped,
		.nr_escaped = info->nr_callee_escaped,
	};

	struct ts_range_set true_set, false_set;
	ts_rs_init(&true_set);
	ts_rs_init(&false_set);
	struct ts_range_set full_dom = ts_rs_full(&tdom);

	if (nr_target_params == 1) {
		for (int arm = 0; arm < 2; arm++) {
			bool wt = (arm == 0);
			struct ts_val_state st = ts_val_state_clone(&base_state);
			if (a->inline_depth == 0)
				a->eval_step_count = 0;
			if (push_inline_scope(a, info)) {
				constrain_inline_returns(a, &st, info, &cec, 1, wt,
							 has_outer_cmp, outer_op, outer_k, &ret_dom);
				pop_inline_scope(a);
			}
			struct ts_range_set allowed;
			if (st.infeasible) {
				ts_rs_init(&allowed);
			} else {
				allowed = ts_rs_full(&tdom);
				struct symbol *pvd = inline_param_sym(info, target_params[0]);
				struct ts_domain pdom;
				struct ts_range_set *pr = pvd ? ts_val_state_find_var(&st, pvd) : NULL;
				if (pr && ts_domain_for_scalar(pvd, &pdom)) {
					struct ts_range_set proj;
					if (map_param_range_back(pr, pvd, &pdom,
								 target_call->ctype, &tdom,
								 &proj)) {
						struct ts_range_set inter = ts_rs_intersect(&allowed, &proj);
						ts_rs_free(&proj);
						ts_rs_free(&allowed);
						allowed = inter;
					}
				}
			}
			if (wt)
				true_set = allowed;
			else
				false_set = allowed;
			ts_val_state_free(&st);
		}
	} else {
		/* Multi-param partition induced by trylock success ranges */
		struct ts_range_set *pieces = ts_xmalloc(sizeof(*pieces));
		pieces[0] = ts_rs_clone(&full_dom);
		unsigned int nr_pieces = 1;

		for (struct ts_attr *at = ts_get_decl_attrs(target_callee); at; at = at->next) {
			if (!ts_is_trylock_attr(at) ||
			    !ts_trylock_attr_applies_to(at, target_call->ctype))
				continue;
			struct ts_range_set succ;
			if (!ts_get_trylock_success_set(at, &tdom, &succ))
				continue;
			struct ts_range_set fail = ts_rs_complement(&succ, &tdom);
			struct ts_range_set *next = NULL;
			unsigned int nr_next = 0;
			for (unsigned int pi = 0; pi < nr_pieces; pi++) {
				struct ts_range_set s1 = ts_rs_intersect(&pieces[pi], &succ);
				if (!ts_rs_empty(&s1)) {
					next = ts_pow2_grow_buf(next, nr_next, sizeof(*next));
					next[nr_next++] = s1;
				} else {
					ts_rs_free(&s1);
				}
				struct ts_range_set s2 = ts_rs_intersect(&pieces[pi], &fail);
				if (!ts_rs_empty(&s2)) {
					next = ts_pow2_grow_buf(next, nr_next, sizeof(*next));
					next[nr_next++] = s2;
				} else {
					ts_rs_free(&s2);
				}
				ts_rs_free(&pieces[pi]);
			}
			free(pieces);
			ts_rs_free(&succ);
			ts_rs_free(&fail);
			pieces = next;
			nr_pieces = nr_next;
			if (nr_pieces > 32) {
				for (unsigned int pi = 0; pi < nr_pieces; pi++)
					ts_rs_free(&pieces[pi]);
				free(pieces);
				ts_rs_free(&full_dom);
				ts_val_state_free(&base_state);
				a->inline_hit_cutoff = true;
				return empty;
			}
		}

		for (unsigned int pi = 0; pi < nr_pieces; pi++) {
			for (unsigned int ri = 0; ri < pieces[pi].nr; ri++) {
				struct ts_range_set iv = ts_rs_closed(&tdom, pieces[pi].ranges[ri].lo,
								      pieces[pi].ranges[ri].hi);
				struct ts_val_state init = ts_val_state_clone(&base_state);
				for (unsigned int k = 0; k < nr_target_params; k++) {
					struct symbol *pvd = inline_param_sym(info, target_params[k]);
					struct ts_domain pdom;
					if (pvd && ts_domain_for_scalar(pvd, &pdom))
						ts_val_state_set_var(&init, pvd,
								     convert_arg_range_to_param(&iv, pvd, &pdom));
				}
				ts_rs_free(&iv);

				for (int arm = 0; arm < 2; arm++) {
					bool wt = (arm == 0);
					struct ts_val_state st = ts_val_state_clone(&init);
					if (a->inline_depth == 0)
						a->eval_step_count = 0;
					if (push_inline_scope(a, info)) {
						constrain_inline_returns(a, &st, info, &cec, 1, wt,
									 has_outer_cmp, outer_op,
									 outer_k, &ret_dom);
						pop_inline_scope(a);
					}
					if (!st.infeasible) {
						struct ts_range_set allowed = ts_rs_full(&tdom);
						for (unsigned int k = 0; k < nr_target_params; k++) {
							struct symbol *pvd = inline_param_sym(info, target_params[k]);
							struct ts_domain pdom;
							struct ts_range_set *pr = pvd ? ts_val_state_find_var(&st, pvd) : NULL;
							if (pr && ts_domain_for_scalar(pvd, &pdom)) {
								struct ts_range_set proj;
								if (map_param_range_back(pr, pvd, &pdom,
											 target_call->ctype,
											 &tdom, &proj)) {
									struct ts_range_set inter = ts_rs_intersect(&allowed, &proj);
									ts_rs_free(&proj);
									ts_rs_free(&allowed);
									allowed = inter;
								}
							}
						}
						struct ts_range_set *dst = wt ? &true_set : &false_set;
						struct ts_range_set u = ts_rs_union(dst, &allowed);
						ts_rs_free(&allowed);
						ts_rs_free(dst);
						*dst = u;
					}
					ts_val_state_free(&st);
				}
				ts_val_state_free(&init);
			}
			ts_rs_free(&pieces[pi]);
		}
		free(pieces);
	}

	ts_val_state_free(&base_state);

	if (ts_rs_subset_of_set(&full_dom, &true_set) &&
	    ts_rs_subset_of_set(&full_dom, &false_set)) {
		ts_rs_free(&full_dom);
		ts_rs_free(&true_set);
		ts_rs_free(&false_set);
		return empty;
	}
	ts_rs_free(&full_dom);

	struct ts_trylock_cond_res res = {
		.call = target_call,
		.callee = target_callee,
		.call_ctx = target_ctx,
		.dom = tdom,
		.true_set = true_set,
		.false_set = false_set,
		.valid = true,
	};
	ts_rs_init(&res.short_circuit_true);
	ts_rs_init(&res.short_circuit_false);
	return res;
}

struct ts_cond_memo_slot {
	struct expression *cond;
	unsigned int ctx_id;
	struct ts_trylock_cond_res res;
};

struct ts_cond_memo {
	struct ts_cond_memo_slot *slots;
	unsigned int nr;
	unsigned int cap;
	unsigned int steps;
};

static size_t cond_memo_hash(struct expression *cond, unsigned int ctx_id)
{
	return ts_ptr_hash(cond) ^ ((size_t)ctx_id * 2654435761u);
}

static bool cond_memo_lookup(const struct ts_cond_memo *m, struct expression *cond,
			     unsigned int ctx_id, struct ts_trylock_cond_res *out)
{
	if (!m || !m->cap)
		return false;
	size_t mask = m->cap - 1;
	size_t h = cond_memo_hash(cond, ctx_id) & mask;
	while (m->slots[h].cond) {
		if (m->slots[h].cond == cond && m->slots[h].ctx_id == ctx_id) {
			*out = clone_cond_res(&m->slots[h].res);
			return true;
		}
		h = (h + 1) & mask;
	}
	return false;
}

static void cond_memo_insert(struct ts_cond_memo *m, struct expression *cond,
			     unsigned int ctx_id, const struct ts_trylock_cond_res *res)
{
	if (!m || !cond)
		return;
	if (m->nr * 2 >= m->cap) {
		unsigned int ncap = m->cap ? m->cap * 2 : 32;
		struct ts_cond_memo_slot *ns = ts_xcalloc(ncap, sizeof(*ns));
		size_t nmask = ncap - 1;
		for (unsigned int i = 0; i < m->cap; i++) {
			if (!m->slots[i].cond)
				continue;
			size_t nh = cond_memo_hash(m->slots[i].cond, m->slots[i].ctx_id) & nmask;
			while (ns[nh].cond)
				nh = (nh + 1) & nmask;
			ns[nh] = m->slots[i];
		}
		free(m->slots);
		m->slots = ns;
		m->cap = ncap;
	}
	size_t mask = m->cap - 1;
	size_t h = cond_memo_hash(cond, ctx_id) & mask;
	while (m->slots[h].cond) {
		if (m->slots[h].cond == cond && m->slots[h].ctx_id == ctx_id)
			return;
		h = (h + 1) & mask;
	}
	m->slots[h].cond = cond;
	m->slots[h].ctx_id = ctx_id;
	m->slots[h].res = clone_cond_res(res);
	m->nr++;
}

static void cond_memo_free(struct ts_cond_memo *m)
{
	if (!m)
		return;
	for (unsigned int i = 0; i < m->cap; i++) {
		if (m->slots[i].cond)
			free_cond_res(&m->slots[i].res);
	}
	free(m->slots);
	memset(m, 0, sizeof(*m));
}

static struct ts_trylock_cond_res
eval_trylock_range_cond(struct ts_analyzer *a, struct expression *cond,
			unsigned int ctx_id, unsigned int depth,
			struct ts_cond_memo *memo);

static struct ts_trylock_cond_res
eval_trylock_bco_cmp(struct ts_analyzer *a, struct expression *cond_side,
		     struct expression *const_side, int side_op, unsigned int ctx_id)
{
	struct ts_trylock_cond_res empty = { 0 };
	struct ts_int k, fv;
	if (ts_expr_refs_mod_vars(const_side, cond_side) ||
	    ts_expr_refs_mod_vars(cond_side, const_side))
		return empty;
	if (!eval_trylock_cmp_const(a, const_side, ctx_id, &k))
		return empty;
	unsigned int sub_ctx = ctx_id;
	struct expression *u = ts_skip_value_preserving_wrappers(a, cond_side, &sub_ctx, true);
	if (!u || (u->type != EXPR_CONDITIONAL && u->type != EXPR_SELECT) || u->cond_true)
		return empty;
	if (ts_expr_refs_mod_vars(u->cond_false, u->conditional) ||
	    ts_expr_refs_mod_vars(u->conditional, u->cond_false))
		return empty;
	if (!eval_trylock_cmp_const(a, u->cond_false, sub_ctx, &fv))
		return empty;
	struct ts_domain rdom;
	if (!ts_domain_for_scalar(u->ctype, &rdom))
		return empty;
	struct expression *sub_call = unwrap_trylock_call(a, u->conditional, &sub_ctx);
	struct symbol *callee = ts_get_trylock_callee(sub_call);
	if (!callee)
		return empty;

	struct ts_domain dom = ts_get_trylock_call_domain(sub_call);
	struct ts_range_set cmp_t = ts_rs_for_cmp(&dom, side_op, k);
	struct ts_range_set nz = ts_rs_truth(&dom, true);
	struct ts_range_set z = ts_rs_truth(&dom, false);
	struct ts_range_set tset = ts_rs_intersect(&nz, &cmp_t);
	ts_rs_free(&cmp_t);
	ts_rs_free(&nz);

	struct ts_range_set fs = ts_rs_single(&rdom, fv);
	struct ts_range_set rcmp = ts_rs_for_cmp(&rdom, side_op, k);
	struct ts_range_set finter = ts_rs_intersect(&fs, &rcmp);
	if (!ts_rs_empty(&finter)) {
		struct ts_range_set u2 = ts_rs_union(&tset, &z);
		ts_rs_free(&tset);
		tset = u2;
	}
	ts_rs_free(&fs);
	ts_rs_free(&rcmp);
	ts_rs_free(&finter);
	ts_rs_free(&z);

	struct ts_range_set fset = ts_rs_complement(&tset, &dom);
	struct ts_trylock_cond_res res = {
		.call = sub_call,
		.callee = callee,
		.call_ctx = sub_ctx,
		.dom = dom,
		.true_set = tset,
		.false_set = fset,
		.valid = true,
	};
	ts_rs_init(&res.short_circuit_true);
	ts_rs_init(&res.short_circuit_false);
	return res;
}

static struct ts_trylock_cond_res
eval_trylock_bool_cmp(struct ts_analyzer *a, struct expression *bool_side,
		      struct expression *const_side, int cmp_op, unsigned int ctx_id,
		      unsigned int depth, struct ts_cond_memo *memo)
{
	struct ts_trylock_cond_res empty = { 0 };
	struct ts_int k;
	if (ts_expr_refs_mod_vars(const_side, bool_side) ||
	    ts_expr_refs_mod_vars(bool_side, const_side))
		return empty;
	if (!eval_trylock_cmp_const(a, const_side, ctx_id, &k))
		return empty;
	struct ts_trylock_cond_res res = eval_trylock_range_cond(a, bool_side, ctx_id,
								 depth + 1, memo);
	if (!res.valid)
		return empty;
	bool is_eq = (cmp_op == SPECIAL_EQUAL || cmp_op == SPECIAL_NOTEQUAL);
	if (is_eq && ts_int_is_zero(k)) {
		if (cmp_op == SPECIAL_EQUAL)
			swap_range_sets(&res.true_set, &res.false_set);
		return res;
	}
	if (!is_guaranteed_zero_or_one(a, bool_side, ctx_id)) {
		free_cond_res(&res);
		return empty;
	}
	struct ts_domain sdom;
	if (!bool_side || !bool_side->ctype || !ts_domain_for_scalar(bool_side->ctype, &sdom)) {
		free_cond_res(&res);
		return empty;
	}
	struct ts_range_set allowed = ts_rs_for_cmp(&sdom, cmp_op, k);
	struct ts_int z = ts_int_from_u64(0), o = ts_int_from_u64(1);
	bool can0 = ts_rs_intersects(&allowed, z, z);
	bool can1 = ts_rs_intersects(&allowed, o, o);
	ts_rs_free(&allowed);
	if (can1 && !can0) {
		/* True iff bool_side is true */
	} else if (can0 && !can1) {
		swap_range_sets(&res.true_set, &res.false_set);
	} else {
		struct ts_range_set all = ts_rs_union(&res.true_set, &res.false_set);
		ts_rs_free(&res.true_set);
		ts_rs_free(&res.false_set);
		if (can1 && can0) {
			res.true_set = all;
			ts_rs_init(&res.false_set);
		} else {
			ts_rs_init(&res.true_set);
			res.false_set = all;
		}
	}
	return res;
}

static struct ts_trylock_cond_res
eval_trylock_cmp_cond(struct ts_analyzer *a, struct expression *bo,
		      unsigned int ctx_id, unsigned int depth,
		      struct ts_cond_memo *memo)
{
	struct ts_trylock_cond_res empty = { 0 };
	int op = bo->op;
	int rev_op = reverse_cmp_op(op);

	for (int allow_casts = 0; allow_casts < 2; allow_casts++) {
		for (int side = 0; side < 2; side++) {
			struct expression *call_side = side == 0 ? bo->left : bo->right;
			struct expression *const_side = side == 0 ? bo->right : bo->left;
			int cmp_op = side == 0 ? op : rev_op;

			unsigned int cctx = ctx_id;
			struct expression *casts[8];
			unsigned int ncasts = 0;
			struct expression *call = NULL;

			if (!allow_casts) {
				call = unwrap_value_to_call(a, call_side, &cctx);
			} else {
				struct expression *cur = call_side;
				while ((cur = ts_skip_value_preserving_wrappers(a, cur, &cctx, true))) {
					if (cur->type == EXPR_CALL) {
						call = cur;
						break;
					}
					if ((cur->type == EXPR_CAST || cur->type == EXPR_FORCE_CAST ||
					     cur->type == EXPR_IMPLIED_CAST) &&
					    ts_is_bijective_reinterpret_cast(cur) && ncasts < 8) {
						casts[ncasts++] = cur;
						cur = cur->cast_expression;
						continue;
					}
					break;
				}
				if (ncasts == 0)
					call = NULL;
			}
			if (!call)
				continue;

			struct ts_int kval;
			if (ts_expr_refs_mod_vars(const_side, call_side) ||
			    ts_expr_refs_mod_vars(call_side, const_side))
				continue;
			if (!eval_trylock_cmp_const(a, const_side, ctx_id, &kval))
				continue;

			struct symbol *callee = ts_get_trylock_callee(call);
			if (callee) {
				struct ts_domain dom = ts_get_trylock_call_domain(call);
				struct ts_domain cdom = dom;
				if (ncasts > 0 && !ts_domain_for_scalar(call_side->ctype, &cdom))
					continue;
				struct ts_range_set raw = ts_rs_for_cmp(&cdom, cmp_op, kval);
				struct ts_range_set tset = ncasts > 0
								   ? ts_map_backward_bijective(&raw, casts, ncasts, &dom)
								   : raw;
				if (ncasts > 0)
					ts_rs_free(&raw);
				struct ts_range_set fset = ts_rs_complement(&tset, &dom);
				struct ts_trylock_cond_res res = {
					.call = call,
					.callee = callee,
					.call_ctx = cctx,
					.dom = dom,
					.true_set = tset,
					.false_set = fset,
					.valid = true,
				};
				ts_rs_init(&res.short_circuit_true);
				ts_rs_init(&res.short_circuit_false);
				return res;
			}
			if (ncasts == 0) {
				struct ts_trylock_cond_res r =
					eval_inline_call_range_cond(a, call, cctx, true, cmp_op, kval);
				if (r.valid)
					return r;
			}
		}
	}

	struct ts_trylock_cond_res r = eval_trylock_bco_cmp(a, bo->left, bo->right, op, ctx_id);
	if (r.valid)
		return r;
	r = eval_trylock_bco_cmp(a, bo->right, bo->left, rev_op, ctx_id);
	if (r.valid)
		return r;

	r = eval_trylock_bool_cmp(a, bo->left, bo->right, op, ctx_id, depth, memo);
	if (r.valid)
		return r;
	r = eval_trylock_bool_cmp(a, bo->right, bo->left, rev_op, ctx_id, depth, memo);
	if (r.valid)
		return r;
	return empty;
}

static struct ts_trylock_cond_res
eval_trylock_logical_cond(struct ts_analyzer *a, struct expression *bo,
			  unsigned int ctx_id, unsigned int depth,
			  struct ts_cond_memo *memo)
{
	unsigned int lhs_ctx = get_logical_lhs_ctx(a, bo, ctx_id);
	struct ts_trylock_cond_res rres = eval_trylock_range_cond(a, bo->right, ctx_id,
								  depth + 1, memo);
	struct ts_trylock_cond_res lres = eval_trylock_range_cond(a, bo->left, lhs_ctx,
								  depth + 1, memo);
	bool is_and = (bo->op == SPECIAL_LOGICAL_AND);

	if (!rres.valid) {
		if (!lres.valid || ts_stmt_contains_expr(NULL, bo->right, lres.call, true)) {
			free_cond_res(&lres);
			return (struct ts_trylock_cond_res){ 0 };
		}
		struct ts_range_set full = ts_rs_full(&lres.dom);
		if (is_and) {
			ts_rs_free(&lres.false_set);
			lres.false_set = full;
		} else {
			ts_rs_free(&lres.true_set);
			lres.true_set = full;
		}
		return lres;
	}

	struct ts_range_set full = ts_rs_full(&rres.dom);
	const struct ts_range_set *lt = (lres.valid && lres.call == rres.call) ? &lres.true_set : &full;
	const struct ts_range_set *lf = (lres.valid && lres.call == rres.call) ? &lres.false_set : &full;

	if (is_and) {
		struct ts_range_set nt = ts_rs_intersect(lt, &rres.true_set);
		struct ts_range_set nf = ts_rs_union(lf, &rres.false_set);
		ts_rs_free(&rres.true_set);
		ts_rs_free(&rres.false_set);
		rres.true_set = nt;
		rres.false_set = nf;
	} else {
		struct ts_range_set nt = ts_rs_union(lt, &rres.true_set);
		struct ts_range_set nf = ts_rs_intersect(lf, &rres.false_set);
		ts_rs_free(&rres.true_set);
		ts_rs_free(&rres.false_set);
		rres.true_set = nt;
		rres.false_set = nf;
	}
	ts_rs_free(&full);
	free_cond_res(&lres);
	return rres;
}

static struct ts_trylock_cond_res
eval_trylock_range_cond(struct ts_analyzer *a, struct expression *cond,
			unsigned int ctx_id, unsigned int depth,
			struct ts_cond_memo *memo)
{
	struct ts_trylock_cond_res empty = { 0 };
	if (!cond || depth > TS_MAX_RANGE_COND_DEPTH ||
	    (memo && ++memo->steps > TS_MAX_EVAL_STEPS)) {
		if (cond)
			a->inline_hit_cutoff = true;
		return empty;
	}

	while (cond && cond->type == EXPR_PREOP && cond->op == '(')
		cond = cond->unop;
	if (!cond)
		return empty;

	struct ts_trylock_cond_res cached;
	if (cond_memo_lookup(memo, cond, ctx_id, &cached))
		return cached;

	bool saved_cutoff = a->inline_hit_cutoff;
	a->inline_hit_cutoff = false;
	struct ts_trylock_cond_res res = empty;

	if (cond->type == EXPR_CAST || cond->type == EXPR_FORCE_CAST ||
	    cond->type == EXPR_IMPLIED_CAST) {
		if (is_bool_sym(cond->ctype) || ts_is_value_preserving_cast(cond) ||
		    ts_is_bijective_reinterpret_cast(cond))
			res = eval_trylock_range_cond(a, cond->cast_expression, ctx_id,
						      depth + 1, memo);
		goto done;
	}

	struct symbol *sym = NULL;
	if (ts_unwrap_direct_lval_sym(cond, &sym)) {
		unsigned int c = ctx_id;
		struct expression *def = ts_vmap_lookup_value_expr(a, sym, &c);
		if (def)
			res = eval_trylock_range_cond(a, def, c, depth + 1, memo);
		goto done;
	}

	if (cond->type == EXPR_STATEMENT) {
		struct statement *cs = cond->statement;
		if (cs && cs->type == STMT_COMPOUND && cs->stmts) {
			struct statement *last =
				ts_unwrap_labeled_stmt(last_ptr_list((struct ptr_list *)cs->stmts));
			if (last && last->type == STMT_EXPRESSION && last->expression)
				res = eval_trylock_range_cond(a, last->expression, ctx_id,
							      depth + 1, memo);
		}
		goto done;
	}

	if (cond->type == EXPR_CALL) {
		if (ts_is_builtin_expect_call(cond) && cond->args) {
			struct expression *arg0 = first_expression(cond->args);
			if (!call_arg_clobbered_by_sibling(cond->args, arg0, 0))
				res = eval_trylock_range_cond(a, arg0, ctx_id,
							      depth + 1, memo);
			goto done;
		}
		struct symbol *callee = ts_get_trylock_callee(cond);
		if (callee) {
			struct ts_domain dom = ts_get_trylock_call_domain(cond);
			res = (struct ts_trylock_cond_res){
				.call = cond,
				.callee = callee,
				.call_ctx = ctx_id,
				.dom = dom,
				.true_set = ts_rs_truth(&dom, true),
				.false_set = ts_rs_truth(&dom, false),
				.valid = true,
			};
			ts_rs_init(&res.short_circuit_true);
			ts_rs_init(&res.short_circuit_false);
			goto done;
		}
		int pidx = get_identity_inline_param(a, cond);
		if (pidx >= 0) {
			res = eval_trylock_range_cond(a, ptr_list_nth(cond->args, pidx), ctx_id,
						      depth + 1, memo);
			goto done;
		}
		res = eval_inline_call_range_cond(a, cond, ctx_id, false, 0, ts_int_from_u64(0));
		goto done;
	}

	if (cond->type == EXPR_COMMA) {
		if (!ts_expr_refs_mod_vars(cond->right, cond->left))
			res = eval_trylock_range_cond(a, cond->right, ctx_id, depth + 1, memo);
		goto done;
	}

	if (cond->type == EXPR_PREOP && cond->op == '!') {
		res = eval_trylock_range_cond(a, cond->unop, ctx_id, depth + 1, memo);
		if (res.valid)
			swap_range_sets(&res.true_set, &res.false_set);
		goto done;
	}

	if (cond->type == EXPR_ASSIGNMENT && cond->op == '=') {
		unsigned int c = ctx_id;
		struct expression *rhs = unwrap_assign_rhs(a, cond, &c);
		if (rhs)
			res = eval_trylock_range_cond(a, rhs, c, depth + 1, memo);
		goto done;
	}

	if (is_cmp_op(cond)) {
		res = eval_trylock_cmp_cond(a, cond, ctx_id, depth, memo);
		if (res.valid) {
			ts_rs_widen(&res.true_set, TS_MAX_STATE_RANGE_INTERVALS);
			ts_rs_widen(&res.false_set, TS_MAX_STATE_RANGE_INTERVALS);
		}
		goto done;
	}

	if (is_logical_op(cond)) {
		res = eval_trylock_logical_cond(a, cond, ctx_id, depth, memo);
		if (res.valid) {
			ts_rs_widen(&res.true_set, TS_MAX_STATE_RANGE_INTERVALS);
			ts_rs_widen(&res.false_set, TS_MAX_STATE_RANGE_INTERVALS);
		}
		goto done;
	}

	if (cond->type == EXPR_CONDITIONAL || cond->type == EXPR_SELECT) {
		if (!cond->cond_true) {
			bool fv = false;
			if (ts_static_bool_value(cond->cond_false, &fv) && !fv)
				res = eval_trylock_range_cond(a, cond->conditional, ctx_id,
							      depth + 1, memo);
			goto done;
		}
		bool tv = false, fv = false;
		if (ts_static_bool_value(cond->cond_true, &tv) &&
		    ts_static_bool_value(cond->cond_false, &fv)) {
			if (tv && !fv) {
				res = eval_trylock_range_cond(a, cond->conditional, ctx_id,
							      depth + 1, memo);
			} else if (!tv && fv) {
				res = eval_trylock_range_cond(a, cond->conditional, ctx_id,
							      depth + 1, memo);
				if (res.valid)
					swap_range_sets(&res.true_set, &res.false_set);
			}
		}
		goto done;
	}

done:
	if (!a->inline_hit_cutoff)
		cond_memo_insert(memo, cond, ctx_id, &res);
	a->inline_hit_cutoff |= saved_cutoff;
	return res;
}

static struct ts_trylock_cond_res
eval_terminator_trylock_cond(struct ts_analyzer *a, struct expression *cond,
			     unsigned int ctx_id, unsigned int depth,
			     struct ts_cond_memo *memo)
{
	if (depth > TS_MAX_RANGE_COND_DEPTH ||
	    (memo && ++memo->steps > TS_MAX_EVAL_STEPS)) {
		if (cond)
			a->inline_hit_cutoff = true;
		return (struct ts_trylock_cond_res){ 0 };
	}
	struct expression *bo = ts_strip_noop_wrappers(cond);
	if (!is_logical_op(bo))
		return eval_trylock_range_cond(a, cond, ctx_id, depth, memo);

	struct ts_trylock_cond_res res =
		eval_terminator_trylock_cond(a, bo->right, ctx_id, depth + 1, memo);
	if (!res.valid)
		return res;

	unsigned int lhs_ctx = get_logical_lhs_ctx(a, bo, ctx_id);
	struct ts_trylock_cond_res lres = eval_trylock_range_cond(a, bo->left, lhs_ctx,
								  depth + 1, memo);
	bool is_and = (bo->op == SPECIAL_LOGICAL_AND);

	if (lres.valid && lres.call == res.call) {
		const struct ts_range_set *known = is_and ? &lres.true_set : &lres.false_set;
		struct ts_range_set nt = ts_rs_intersect(known, &res.true_set);
		ts_rs_free(&res.true_set);
		res.true_set = nt;
		struct ts_range_set nf = ts_rs_intersect(known, &res.false_set);
		ts_rs_free(&res.false_set);
		res.false_set = nf;
		ts_rs_widen(&res.true_set, TS_MAX_STATE_RANGE_INTERVALS);
		ts_rs_widen(&res.false_set, TS_MAX_STATE_RANGE_INTERVALS);
		if (!ts_rs_empty(&res.short_circuit_true)) {
			struct ts_range_set nst = ts_rs_intersect(known, &res.short_circuit_true);
			ts_rs_free(&res.short_circuit_true);
			res.short_circuit_true = nst;
			ts_rs_widen(&res.short_circuit_true, TS_MAX_STATE_RANGE_INTERVALS);
		}
		if (!ts_rs_empty(&res.short_circuit_false)) {
			struct ts_range_set nsf = ts_rs_intersect(known, &res.short_circuit_false);
			ts_rs_free(&res.short_circuit_false);
			res.short_circuit_false = nsf;
			ts_rs_widen(&res.short_circuit_false, TS_MAX_STATE_RANGE_INTERVALS);
		}
		struct ts_range_set *sc_dst = is_and ? &res.short_circuit_false : &res.short_circuit_true;
		struct ts_range_set u = ts_rs_union(sc_dst,
						    is_and ? &lres.false_set : &lres.true_set);
		ts_rs_free(sc_dst);
		*sc_dst = u;
	} else if (!ts_stmt_contains_expr(NULL, bo->right, res.call, false)) {
		struct ts_range_set full = ts_rs_full(&res.dom);
		if (is_and) {
			ts_rs_free(&res.false_set);
			res.false_set = full;
		} else {
			ts_rs_free(&res.true_set);
			res.true_set = full;
		}
	}
	free_cond_res(&lres);
	return res;
}

static struct expression *block_effective_term_cond(const struct ts_cfg_block *b)
{
	if (!b || !b->term_cond)
		return NULL;
	if (b->term_logical && is_logical_op(b->term_logical))
		return b->term_logical;
	return b->term_cond;
}

bool ts_get_terminator_trylock_cond(struct ts_analyzer *a, const struct ts_cfg_block *b,
				    struct ts_trylock_cond_res *cond_out,
				    const struct ts_switch_table **table_out,
				    struct expression **casts_out, unsigned int *nr_casts_out)
{
	memset(cond_out, 0, sizeof(*cond_out));
	*table_out = NULL;
	*nr_casts_out = 0;

	if (!a->cfg || !a->cfg->has_trylock_call || !b)
		return false;
	if (b->term_kind == TS_TERM_NONE || b->term_kind == TS_TERM_GOTO ||
	    b->term_kind == TS_TERM_CONTINUE || b->term_kind == TS_TERM_INDIRECT_GOTO)
		return false;
	if (b->term_stmt && ts_cfg_is_unevaluated(a->cfg, b->term_stmt))
		return false;
	if (b->term_expr && ts_cfg_is_unevaluated(a->cfg, b->term_expr))
		return false;

	/* Do not acquire try-locks on non-void ?: branches */
	if (b->term_kind == TS_TERM_COND && b->term_expr &&
	    b->term_expr->ctype && unwrap_node(b->term_expr->ctype) != &void_ctype)
		return false;

	unsigned int lctx = a->vmap.block_exit_ctx[b->id];

	if (b->term_kind == TS_TERM_SWITCH && b->term_stmt && b->term_cond) {
		struct ts_domain cdom;
		if (!ts_domain_for_scalar(b->term_cond->ctype, &cdom))
			return false;
		unsigned int sub_ctx = lctx;
		struct expression *e = b->term_cond;
		struct expression *call = NULL;
		while ((e = ts_skip_value_preserving_wrappers(a, e, &sub_ctx, true))) {
			if (e->type == EXPR_CALL) {
				call = e;
				break;
			}
			if ((e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
			     e->type == EXPR_IMPLIED_CAST) &&
			    ts_is_bijective_reinterpret_cast(e) && *nr_casts_out < 8) {
				casts_out[(*nr_casts_out)++] = e;
				e = e->cast_expression;
				continue;
			}
			break;
		}
		struct symbol *callee = ts_get_trylock_callee(call);
		if (!callee)
			return false;
		const struct ts_switch_table *tbl = ts_get_switch_table(a, b, &cdom);
		if (!tbl || !tbl->valid)
			return false;
		cond_out->call = call;
		cond_out->callee = callee;
		cond_out->call_ctx = sub_ctx;
		cond_out->dom = ts_get_trylock_call_domain(call);
		cond_out->valid = true;
		*table_out = tbl;
		return true;
	}

	/* Check per-function terminator hash cache */
	if (a->cap_term_cond_cache > 0) {
		unsigned int mask = a->cap_term_cond_cache - 1;
		uint64_t h = ((uint64_t)(uintptr_t)b >> 4) ^ ((uint64_t)lctx * 0x9e3779b97f4a7c15ULL);
		unsigned int idx = (unsigned int)(h ^ (h >> 32)) & mask;
		while (a->term_cond_cache[idx].bb) {
			if (a->term_cond_cache[idx].bb == b &&
			    a->term_cond_cache[idx].ctx_id == lctx) {
				if (!a->term_cond_cache[idx].res.valid)
					return false;
				*cond_out = clone_cond_res(&a->term_cond_cache[idx].res);
				return true;
			}
			idx = (idx + 1) & mask;
		}
	}

	struct expression *cond = block_effective_term_cond(b);
	if (!cond)
		return false;

	bool prev_cutoff = a->inline_hit_cutoff;
	a->inline_hit_cutoff = false;
	struct ts_cond_memo memo = { 0 };
	struct ts_trylock_cond_res res = eval_terminator_trylock_cond(a, cond, lctx, 0, &memo);
	cond_memo_free(&memo);
	bool hit_cutoff = a->inline_hit_cutoff;
	a->inline_hit_cutoff = prev_cutoff || hit_cutoff;

	if (!hit_cutoff) {
		if (a->nr_term_cond_cache * 2 >= a->cap_term_cond_cache) {
			unsigned int new_cap = a->cap_term_cond_cache
						       ? a->cap_term_cond_cache * 2
						       : 32;
			unsigned int new_mask = new_cap - 1;
			void *new_tab = ts_xcalloc(new_cap, sizeof(*a->term_cond_cache));
			for (unsigned int i = 0; i < a->cap_term_cond_cache; i++) {
				if (!a->term_cond_cache[i].bb)
					continue;
				uint64_t eh = ((uint64_t)(uintptr_t)a->term_cond_cache[i].bb >> 4) ^
					      ((uint64_t)a->term_cond_cache[i].ctx_id * 0x9e3779b97f4a7c15ULL);
				unsigned int eidx = (unsigned int)(eh ^ (eh >> 32)) & new_mask;
				while (((typeof(a->term_cond_cache))new_tab)[eidx].bb)
					eidx = (eidx + 1) & new_mask;
				((typeof(a->term_cond_cache))new_tab)[eidx] = a->term_cond_cache[i];
			}
			free(a->term_cond_cache);
			a->term_cond_cache = new_tab;
			a->cap_term_cond_cache = new_cap;
		}
		unsigned int mask = a->cap_term_cond_cache - 1;
		uint64_t h = ((uint64_t)(uintptr_t)b >> 4) ^ ((uint64_t)lctx * 0x9e3779b97f4a7c15ULL);
		unsigned int idx = (unsigned int)(h ^ (h >> 32)) & mask;
		while (a->term_cond_cache[idx].bb)
			idx = (idx + 1) & mask;
		a->term_cond_cache[idx].bb = b;
		a->term_cond_cache[idx].ctx_id = lctx;
		a->term_cond_cache[idx].res = clone_cond_res(&res);
		a->nr_term_cond_cache++;
	}

	*cond_out = res;
	return res.valid;
}

/* ========================================================================
 * Caller-Side Pending Trylock Range State & Edge Lockset
 * ======================================================================== */

static void free_pending_entry(struct ts_pending_trylock *p)
{
	ts_rs_free(&p->values);
	if (p->has_pre_logical)
		ts_rs_free(&p->pre_logical_values);
	for (unsigned int i = 0; i < p->nr_acquired; i++)
		ts_rs_free(&p->acquired[i].values);
	free(p->acquired);
	for (unsigned int i = 0; i < p->nr_held; i++)
		ts_rs_free(&p->held[i].values);
	free(p->held);
	for (unsigned int i = 0; i < p->nr_may_consumed; i++)
		ts_rs_free(&p->may_consumed[i].values);
	free(p->may_consumed);
	for (unsigned int i = 0; i < p->nr_must_consumed; i++)
		ts_rs_free(&p->must_consumed[i].values);
	free(p->must_consumed);
	for (unsigned int i = 0; i < p->nr_unreleased; i++)
		ts_rs_free(&p->unreleased[i].values);
	free(p->unreleased);
}

static struct ts_attr_range_entry *clone_attr_ranges(const struct ts_attr_range_entry *src,
						     unsigned int nr)
{
	if (!nr)
		return NULL;
	struct ts_attr_range_entry *out = ts_xmalloc(ts_pow2_cap(nr) * sizeof(*out));
	for (unsigned int i = 0; i < nr; i++) {
		out[i].attr = src[i].attr;
		out[i].cap_idx = src[i].cap_idx;
		out[i].values = ts_rs_clone(&src[i].values);
	}
	return out;
}

static struct ts_pending_trylock clone_pending_entry(const struct ts_pending_trylock *p)
{
	struct ts_pending_trylock out = *p;
	out.values = ts_rs_clone(&p->values);
	if (p->has_pre_logical)
		out.pre_logical_values = ts_rs_clone(&p->pre_logical_values);
	else
		ts_rs_init(&out.pre_logical_values);
	out.acquired = clone_attr_ranges(p->acquired, p->nr_acquired);
	out.held = clone_attr_ranges(p->held, p->nr_held);
	out.may_consumed = clone_attr_ranges(p->may_consumed, p->nr_may_consumed);
	out.must_consumed = clone_attr_ranges(p->must_consumed, p->nr_must_consumed);
	out.unreleased = clone_attr_ranges(p->unreleased, p->nr_unreleased);
	return out;
}

void ts_pending_list_free(struct ts_pending_list *pl)
{
	if (!pl)
		return;
	for (unsigned int i = 0; i < pl->nr; i++)
		free_pending_entry(&pl->items[i]);
	free(pl->items);
	pl->items = NULL;
	pl->nr = 0;
	pl->cap = 0;
}

struct ts_pending_list ts_pending_list_clone(const struct ts_pending_list *pl)
{
	struct ts_pending_list out = { 0 };
	if (pl && pl->nr > 0) {
		out.items = ts_xmalloc(pl->nr * sizeof(*out.items));
		out.nr = out.cap = pl->nr;
		for (unsigned int i = 0; i < pl->nr; i++)
			out.items[i] = clone_pending_entry(&pl->items[i]);
	}
	return out;
}

static void ts_rs_under_bound(struct ts_range_set *rs, unsigned int max_intervals)
{
	if (rs && rs->nr > max_intervals)
		rs->nr = max_intervals;
}

static void attr_range_set(struct ts_attr_range_entry **arr, unsigned int *nr,
			   const struct ts_attr *at, unsigned int cap_idx,
			   struct ts_range_set val, bool union_with)
{
	for (unsigned int i = 0; i < *nr; i++) {
		if ((*arr)[i].attr == at && (*arr)[i].cap_idx == cap_idx) {
			if (union_with) {
				struct ts_range_set u = ts_rs_union(&(*arr)[i].values, &val);
				ts_rs_widen(&u, TS_MAX_STATE_RANGE_INTERVALS);
				ts_rs_free(&val);
				ts_rs_free(&(*arr)[i].values);
				(*arr)[i].values = u;
			} else {
				ts_rs_free(&(*arr)[i].values);
				(*arr)[i].values = val;
			}
			return;
		}
	}
	*arr = ts_pow2_grow_buf(*arr, *nr, sizeof(**arr));
	(*arr)[*nr].attr = at;
	(*arr)[*nr].cap_idx = cap_idx;
	(*arr)[*nr].values = val;
	(*nr)++;
}

static void attr_range_set_under(struct ts_attr_range_entry **arr, unsigned int *nr,
				 const struct ts_attr *at, unsigned int cap_idx,
				 struct ts_range_set val, bool union_with)
{
	for (unsigned int i = 0; i < *nr; i++) {
		if ((*arr)[i].attr == at && (*arr)[i].cap_idx == cap_idx) {
			if (union_with) {
				struct ts_range_set u = ts_rs_union(&(*arr)[i].values, &val);
				ts_rs_under_bound(&u, TS_MAX_STATE_RANGE_INTERVALS);
				ts_rs_free(&val);
				ts_rs_free(&(*arr)[i].values);
				(*arr)[i].values = u;
			} else {
				ts_rs_under_bound(&val, TS_MAX_STATE_RANGE_INTERVALS);
				ts_rs_free(&(*arr)[i].values);
				(*arr)[i].values = val;
			}
			return;
		}
	}
	ts_rs_under_bound(&val, TS_MAX_STATE_RANGE_INTERVALS);
	*arr = ts_pow2_grow_buf(*arr, *nr, sizeof(**arr));
	(*arr)[*nr].attr = at;
	(*arr)[*nr].cap_idx = cap_idx;
	(*arr)[*nr].values = val;
	(*nr)++;
}

static void attr_range_erase(struct ts_attr_range_entry *arr, unsigned int *nr,
			     const struct ts_attr *at, unsigned int cap_idx)
{
	for (unsigned int i = 0; i < *nr; i++) {
		if (arr[i].attr == at && arr[i].cap_idx == cap_idx) {
			ts_rs_free(&arr[i].values);
			arr[i] = arr[--(*nr)];
			return;
		}
	}
}

static struct ts_attr_range_entry *attr_range_find(struct ts_attr_range_entry *arr,
						   unsigned int nr, const struct ts_attr *at,
						   unsigned int cap_idx)
{
	for (unsigned int i = 0; i < nr; i++) {
		if (arr[i].attr == at && arr[i].cap_idx == cap_idx)
			return &arr[i];
	}
	return NULL;
}

static struct ts_cfg_block *lookup_last_cond_block(const struct ts_analyzer *a,
						   struct expression *call)
{
	for (unsigned int i = 0; i < a->nr_last_conds; i++) {
		if (a->last_cond_calls[i] == call)
			return a->last_cond_blocks[i];
	}
	return NULL;
}

static bool is_loop_cond_call(const struct ts_analyzer *a, struct expression *call)
{
	for (unsigned int i = 0; i < a->nr_last_conds; i++) {
		if (a->last_cond_calls[i] == call)
			return a->last_cond_in_loop && a->last_cond_in_loop[i];
	}
	return false;
}

static bool cap_in_cap_vec(const struct ts_cap_expr *vec, unsigned int nr,
			   const struct ts_cap_expr *cap)
{
	for (unsigned int i = 0; i < nr; i++) {
		if (ts_cap_equals(&vec[i], cap))
			return true;
	}
	return false;
}

static struct ts_range_set
collect_pending_cap_ranges(struct ts_analyzer *a, struct expression *call,
			   struct symbol *callee, const struct ts_attr *at,
			   unsigned int cap_idx, const struct ts_cap_expr *cap,
			   const struct ts_attr_range_entry *entries,
			   unsigned int nr, bool match_shared);

static bool collect_cap_handled_ranges(struct ts_analyzer *a, struct expression *call,
				       struct symbol *callee, const struct ts_attr *at,
				       unsigned int cap_idx, const struct ts_cap_expr *cap,
				       const struct ts_val_state *verifier_state,
				       struct ts_attr_range_entry *pend_acq, unsigned int nr_pa,
				       struct ts_attr_range_entry *pend_cons, unsigned int nr_pc,
				       struct ts_range_set *acq_cov, struct ts_range_set *cons_cov)
{
	ts_rs_init(acq_cov);
	ts_rs_init(cons_cov);

	struct ts_attr_range_entry *pa = attr_range_find(pend_acq, nr_pa, at, cap_idx);
	if (pa)
		*acq_cov = ts_rs_clone(&pa->values);
	struct ts_attr_range_entry *pc = attr_range_find(pend_cons, nr_pc, at, cap_idx);
	if (pc)
		*cons_cov = ts_rs_clone(&pc->values);

	for (struct ts_attr *other = ts_get_decl_attrs(callee); other; other = other->next) {
		if (other == at || !ts_is_trylock_attr(other))
			continue;
		bool v_cons = verifier_state &&
			      ts_val_state_has_any_consumed(verifier_state, call, other);
		bool v_acq = verifier_state &&
			     ts_val_state_has_acquired(verifier_state, call, other) &&
			     other->is_shared == at->is_shared;
		bool has_pend = false;
		if (!v_cons && !v_acq) {
			for (unsigned int k = 0; k < nr_pc; k++) {
				if (pend_cons[k].attr == other) {
					has_pend = true;
					break;
				}
			}
			if (!has_pend && other->is_shared == at->is_shared) {
				for (unsigned int k = 0; k < nr_pa; k++) {
					if (pend_acq[k].attr == other) {
						has_pend = true;
						break;
					}
				}
			}
			if (!has_pend)
				continue;
		}
		struct ts_cap_expr *ocaps = NULL;
		unsigned int nocaps = 0;
		ts_get_attr_caps(a, other, call, callee, &ocaps, &nocaps);
		if (v_cons || v_acq) {
			for (unsigned int oi = 0; oi < nocaps; oi++) {
				if (ts_cap_equals(&ocaps[oi], cap) &&
				    (v_acq || ts_val_state_has_consumed_cap(verifier_state, call,
									    other, (int)oi))) {
					free(ocaps);
					return true;
				}
			}
		}
		for (unsigned int k = 0; k < nr_pc; k++) {
			if (pend_cons[k].attr == other && pend_cons[k].cap_idx < nocaps &&
			    ts_cap_equals(&ocaps[pend_cons[k].cap_idx], cap)) {
				struct ts_range_set u = ts_rs_union(cons_cov, &pend_cons[k].values);
				ts_rs_free(cons_cov);
				*cons_cov = u;
			}
		}
		if (other->is_shared == at->is_shared) {
			for (unsigned int k = 0; k < nr_pa; k++) {
				if (pend_acq[k].attr == other && pend_acq[k].cap_idx < nocaps &&
				    ts_cap_equals(&ocaps[pend_acq[k].cap_idx], cap)) {
					struct ts_range_set u =
						ts_rs_union(acq_cov, &pend_acq[k].values);
					ts_rs_free(acq_cov);
					*acq_cov = u;
				}
			}
		}
		free(ocaps);
	}
	return false;
}

static bool block_executes_expr(const struct ts_cfg_block *bb,
				const struct expression *expr)
{
	for (unsigned int i = 0; i < bb->nr_elems; i++) {
		if (bb->elems[i].kind == TS_ELEM_EXPR && bb->elems[i].expr == expr)
			return true;
	}
	return false;
}

static bool downstream_refines_trylock_call(struct ts_analyzer *a,
					    const struct ts_cfg_block *pred,
					    const struct ts_cfg_block *start,
					    const struct expression *call,
					    const struct ts_domain *dom,
					    const struct ts_range_set *edge_set,
					    const struct ts_range_set *check_sc,
					    const struct ts_range_set *succ_set)
{
	if (!a->cfg || !start || start->id >= a->cfg->nr_blocks ||
	    block_executes_expr(start, call) || ts_rs_empty(edge_set))
		return false;

	bool saved_use = a->use_var_lookup;
	unsigned int saved_ctx = a->lookup_ctx;
	unsigned int *saved_ptr = a->lookup_ctx_ptr;
	a->use_var_lookup = false;
	a->lookup_ctx_ptr = NULL;

	unsigned int n = a->cfg->nr_blocks;
	unsigned int qcap = n + 1;
	bool *bypass = ts_xcalloc(n, sizeof(bool));
	const struct ts_cfg_block **q = ts_xmalloc(qcap * sizeof(*q));
	unsigned int head = 0, tail = 0;

	if (a->cfg->entry && a->cfg->entry != start && a->cfg->entry->id < n) {
		bypass[a->cfg->entry->id] = true;
		q[tail++] = a->cfg->entry;
		while (head < tail) {
			const struct ts_cfg_block *u = q[head++];
			for (unsigned int si = 0; si < u->nr_succs; si++) {
				const struct ts_cfg_block *s = u->succs[si];
				if (!s || s == start || s->id >= n || bypass[s->id])
					continue;
				bypass[s->id] = true;
				q[tail++] = s;
			}
		}
	}

	struct ts_range_set full = ts_rs_full(dom);
	struct ts_range_set *rem = ts_xcalloc(n, sizeof(*rem));
	struct ts_range_set *known = ts_xcalloc(n, sizeof(*known));
	bool *in_q = ts_xcalloc(n, sizeof(bool));

	bool start_only_logical = true;
	for (unsigned int pi = 0; pi < start->nr_preds; pi++) {
		const struct ts_cfg_block *p = start->preds[pi];
		if (!p || p == pred)
			continue;
		if (p->id < n && a->cfg->rpo_idx && a->cfg->rpo_idx[p->id] == UINT_MAX)
			continue;
		if (!pred->term_logical ||
		    (p->term_logical != pred->term_logical &&
		     p->term_expr != pred->term_logical)) {
			start_only_logical = false;
			break;
		}
	}

	rem[start->id] = ts_rs_clone(edge_set);
	known[start->id] = (start_only_logical && check_sc)
				   ? ts_rs_union(edge_set, check_sc)
				   : ts_rs_clone(&full);
	ts_rs_widen(&known[start->id], TS_MAX_STATE_RANGE_INTERVALS);

	head = tail = 0;
	q[tail++] = start;
	in_q[start->id] = true;

	bool ok = true;
	bool refined_any = false;
	unsigned int steps = 0;
	unsigned int max_steps = n * 16 + 64;

	while (head != tail) {
		if (++steps > max_steps) {
			ok = false;
			break;
		}
		const struct ts_cfg_block *u = q[head];
		head = (head + 1) % qcap;
		in_q[u->id] = false;

		if (ts_rs_empty(&rem[u->id]))
			continue;
		if (u == a->cfg->exit || u->nr_succs == 0 ||
		    block_executes_expr(u, call)) {
			ok = false;
			break;
		}

		bool same_logical_lhs = pred->term_logical &&
					(u->term_kind == TS_TERM_LOGICAL_OR ||
					 u->term_kind == TS_TERM_LOGICAL_AND) &&
					u->term_expr == pred->term_logical;
		struct ts_trylock_cond_res ucond = { 0 };
		const struct ts_switch_table *utbl = NULL;
		struct expression *ucasts[8];
		unsigned int nucasts = 0;
		bool has_ucond = false;
		if (u != pred && !same_logical_lhs &&
		    ts_get_terminator_trylock_cond(a, u, &ucond, &utbl,
						   ucasts, &nucasts)) {
			if (ucond.call == call && ts_domain_eq(&ucond.dom, dom))
				has_ucond = true;
			else
				free_cond_res(&ucond);
		}

		for (unsigned int si = 0; si < u->nr_succs; si++) {
			const struct ts_cfg_block *s = u->succs[si];
			if (!s || s->id >= n) {
				ok = false;
				break;
			}
			bool dup = false;
			for (unsigned int sj = 0; sj < si; sj++) {
				if (u->succs[sj] == s) {
					dup = true;
					break;
				}
			}
			if (dup)
				continue;

			struct ts_range_set eff_edge;
			bool u_sc_mixed = false;
			if (has_ucond) {
				struct ts_range_set raw;
				ts_rs_init(&raw);
				const struct ts_range_set *u_sc = NULL;
				if (utbl) {
					struct ts_range_set sw = ts_get_switch_edge_set(utbl, u, s);
					raw = ts_map_backward_bijective(&sw, ucasts, nucasts, dom);
					ts_rs_free(&sw);
				} else {
					bool is_t = false, is_f = false;
					ts_get_branch_edge_kinds(u, s, &is_t, &is_f);
					if (is_t) {
						struct ts_range_set un = ts_rs_union(&raw, &ucond.true_set);
						ts_rs_free(&raw);
						raw = un;
					}
					if (is_f) {
						struct ts_range_set un = ts_rs_union(&raw, &ucond.false_set);
						ts_rs_free(&raw);
						raw = un;
					}
					if (is_t && !is_f && !ts_rs_empty(&ucond.short_circuit_true))
						u_sc = &ucond.short_circuit_true;
					else if (is_f && !is_t && !ts_rs_empty(&ucond.short_circuit_false))
						u_sc = &ucond.short_circuit_false;
				}
				eff_edge = ts_rs_intersect(&raw, &known[u->id]);
				ts_rs_free(&raw);
				if (u_sc) {
					struct ts_range_set eff_usc = ts_rs_intersect(u_sc, &known[u->id]);
					if (ts_rs_intersects_set(&eff_usc, succ_set) &&
					    !ts_rs_subset_of_set(&eff_usc, succ_set))
						u_sc_mixed = true;
					ts_rs_free(&eff_usc);
				}
			} else {
				eff_edge = ts_rs_clone(&known[u->id]);
			}

			if (ts_rs_empty(&eff_edge)) {
				ts_rs_free(&eff_edge);
				continue;
			}

			struct ts_range_set next_rem = ts_rs_intersect(&rem[u->id], &eff_edge);
			if (ts_rs_empty(&next_rem)) {
				ts_rs_free(&next_rem);
				ts_rs_free(&eff_edge);
				continue;
			}

			if (has_ucond && !u_sc_mixed &&
			    ts_rs_subset_of_set(&eff_edge, succ_set)) {
				refined_any = true;
				ts_rs_free(&next_rem);
				ts_rs_free(&eff_edge);
				continue;
			}

			struct ts_range_set next_known = bypass[s->id]
								 ? ts_rs_clone(&full)
								 : ts_rs_clone(&eff_edge);
			ts_rs_free(&eff_edge);

			struct ts_range_set u_rem = ts_rs_union(&rem[s->id], &next_rem);
			ts_rs_free(&next_rem);
			ts_rs_widen(&u_rem, TS_MAX_STATE_RANGE_INTERVALS);

			struct ts_range_set u_known = ts_rs_union(&known[s->id], &next_known);
			ts_rs_free(&next_known);
			ts_rs_widen(&u_known, TS_MAX_STATE_RANGE_INTERVALS);

			bool changed = !ts_rs_eq(&u_rem, &rem[s->id]) ||
				       !ts_rs_eq(&u_known, &known[s->id]);
			ts_rs_free(&rem[s->id]);
			ts_rs_free(&known[s->id]);
			rem[s->id] = u_rem;
			known[s->id] = u_known;

			if (changed && !in_q[s->id]) {
				q[tail] = s;
				tail = (tail + 1) % qcap;
				in_q[s->id] = true;
			}
		}

		if (has_ucond)
			free_cond_res(&ucond);
		if (!ok)
			break;
	}

	for (unsigned int i = 0; i < n; i++) {
		ts_rs_free(&rem[i]);
		ts_rs_free(&known[i]);
	}
	free(rem);
	free(known);
	free(in_q);
	ts_rs_free(&full);
	free(bypass);
	free(q);
	a->use_var_lookup = saved_use;
	a->lookup_ctx = saved_ctx;
	a->lookup_ctx_ptr = saved_ptr;
	return ok && refined_any;
}

bool ts_get_edge_lockset(struct ts_analyzer *a, struct ts_fact_set *out_set,
			 const struct ts_fact_set *pred_exit, const struct ts_cfg_block *pred,
			 const struct ts_cfg_block *curr, struct ts_val_state *verifier_state,
			 struct ts_overwritten_def **mixed_out, unsigned int *nr_mixed_out,
			 struct ts_pending_list *pending_inout)
{
	*out_set = ts_fset_clone(pred_exit);

	struct ts_trylock_cond_res cond;
	const struct ts_switch_table *tbl = NULL;
	struct expression *casts[8];
	unsigned int ncasts = 0;
	if (!ts_get_terminator_trylock_cond(a, pred, &cond, &tbl, casts, &ncasts))
		return true;

	struct ts_range_set edge_set;
	ts_rs_init(&edge_set);
	const struct ts_range_set *sc_set = NULL;

	if (tbl) {
		struct ts_range_set sw_edge = ts_get_switch_edge_set(tbl, pred, curr);
		edge_set = ts_map_backward_bijective(&sw_edge, casts, ncasts, &cond.dom);
		ts_rs_free(&sw_edge);
	} else {
		bool is_t = false, is_f = false;
		ts_get_branch_edge_kinds(pred, curr, &is_t, &is_f);
		if (!is_t && !is_f) {
			free_cond_res(&cond);
			return true;
		}
		if (is_t) {
			struct ts_range_set u = ts_rs_union(&edge_set, &cond.true_set);
			ts_rs_free(&edge_set);
			edge_set = u;
		}
		if (is_f) {
			struct ts_range_set u = ts_rs_union(&edge_set, &cond.false_set);
			ts_rs_free(&edge_set);
			edge_set = u;
		}
		if (is_t && !is_f && !ts_rs_empty(&cond.short_circuit_true))
			sc_set = &cond.short_circuit_true;
		else if (is_f && !is_t && !ts_rs_empty(&cond.short_circuit_false))
			sc_set = &cond.short_circuit_false;
	}

	struct ts_range_set narrowed = ts_rs_clone(&edge_set);
	struct ts_range_set pre_log_vals = { 0 };
	bool has_pre_log = false;
	bool pred_is_logical = (pred->term_kind == TS_TERM_LOGICAL_AND ||
				pred->term_kind == TS_TERM_LOGICAL_OR);
	struct ts_attr_range_entry *pend_acq = NULL, *pend_held = NULL;
	struct ts_attr_range_entry *pend_may_cons = NULL, *pend_must_cons = NULL;
	struct ts_attr_range_entry *pend_unrel = NULL;
	unsigned int nr_pa = 0, nr_ph = 0, nr_pmc = 0, nr_pmust = 0, nr_pu = 0;

	if (pending_inout) {
		for (unsigned int i = 0; i < pending_inout->nr; i++) {
			if (pending_inout->items[i].call != cond.call)
				continue;
			struct ts_pending_trylock *p = &pending_inout->items[i];
			if (ts_domain_eq(&p->dom, &cond.dom)) {
				if (p->has_pre_logical) {
					pre_log_vals = ts_rs_clone(&p->pre_logical_values);
					has_pre_log = true;
				} else if (pred_is_logical) {
					pre_log_vals = ts_rs_clone(&p->values);
					has_pre_log = true;
				}
				ts_rs_free(&narrowed);
				narrowed = ts_rs_intersect(&edge_set, &p->values);
				ts_rs_free(&edge_set);
				edge_set = ts_rs_clone(&narrowed);
				for (unsigned int k = 0; k < p->nr_acquired; k++) {
					struct ts_range_set s =
						ts_rs_intersect(&p->acquired[k].values, &edge_set);
					if (!ts_rs_empty(&s))
						attr_range_set(&pend_acq, &nr_pa,
							       p->acquired[k].attr,
							       p->acquired[k].cap_idx, s, false);
					else
						ts_rs_free(&s);
				}
				for (unsigned int k = 0; k < p->nr_held; k++) {
					struct ts_range_set s =
						ts_rs_intersect(&p->held[k].values, &edge_set);
					if (!ts_rs_empty(&s))
						attr_range_set(&pend_held, &nr_ph,
							       p->held[k].attr,
							       p->held[k].cap_idx, s, false);
					else
						ts_rs_free(&s);
				}
				for (unsigned int k = 0; k < p->nr_may_consumed; k++) {
					struct ts_range_set s =
						ts_rs_intersect(&p->may_consumed[k].values, &edge_set);
					if (!ts_rs_empty(&s))
						attr_range_set(&pend_may_cons, &nr_pmc,
							       p->may_consumed[k].attr,
							       p->may_consumed[k].cap_idx, s, false);
					else
						ts_rs_free(&s);
				}
				for (unsigned int k = 0; k < p->nr_must_consumed; k++) {
					struct ts_range_set s =
						ts_rs_intersect(&p->must_consumed[k].values, &edge_set);
					if (!ts_rs_empty(&s))
						attr_range_set_under(&pend_must_cons, &nr_pmust,
								     p->must_consumed[k].attr,
								     p->must_consumed[k].cap_idx,
								     s, false);
					else
						ts_rs_free(&s);
				}
				for (unsigned int k = 0; k < p->nr_unreleased; k++) {
					struct ts_range_set s =
						ts_rs_intersect(&p->unreleased[k].values, &edge_set);
					if (!ts_rs_empty(&s))
						attr_range_set(&pend_unrel, &nr_pu,
							       p->unreleased[k].attr,
							       p->unreleased[k].cap_idx, s, false);
					else
						ts_rs_free(&s);
				}
			} else if (!ts_rs_empty(&edge_set)) {
				for (unsigned int k = 0; k < p->nr_acquired; k++)
					attr_range_set(&pend_acq, &nr_pa, p->acquired[k].attr,
						       p->acquired[k].cap_idx,
						       ts_rs_clone(&edge_set), false);
				for (unsigned int k = 0; k < p->nr_held; k++)
					attr_range_set(&pend_held, &nr_ph, p->held[k].attr,
						       p->held[k].cap_idx,
						       ts_rs_clone(&edge_set), false);
				for (unsigned int k = 0; k < p->nr_may_consumed; k++)
					attr_range_set(&pend_may_cons, &nr_pmc,
						       p->may_consumed[k].attr,
						       p->may_consumed[k].cap_idx,
						       ts_rs_clone(&edge_set), false);
				for (unsigned int k = 0; k < p->nr_unreleased; k++)
					attr_range_set(&pend_unrel, &nr_pu,
						       p->unreleased[k].attr,
						       p->unreleased[k].cap_idx,
						       ts_rs_clone(&edge_set), false);
			}
			free_pending_entry(p);
			pending_inout->items[i] = pending_inout->items[--pending_inout->nr];
			break;
		}
	}

	bool feasible = !ts_rs_empty(&edge_set);
	if (!feasible) {
		ts_rs_free(&narrowed);
		ts_rs_free(&pre_log_vals);
		for (unsigned int i = 0; i < nr_pa; i++)
			ts_rs_free(&pend_acq[i].values);
		free(pend_acq);
		for (unsigned int i = 0; i < nr_ph; i++)
			ts_rs_free(&pend_held[i].values);
		free(pend_held);
		for (unsigned int i = 0; i < nr_pmc; i++)
			ts_rs_free(&pend_may_cons[i].values);
		free(pend_may_cons);
		for (unsigned int i = 0; i < nr_pmust; i++)
			ts_rs_free(&pend_must_cons[i].values);
		free(pend_must_cons);
		for (unsigned int i = 0; i < nr_pu; i++)
			ts_rs_free(&pend_unrel[i].values);
		free(pend_unrel);
		ts_rs_free(&edge_set);
		free_cond_res(&cond);
		return false;
	}

	bool keep_pending = pending_inout &&
			    (lookup_last_cond_block(a, cond.call) != pred ||
			     is_loop_cond_call(a, cond.call));
	bool mixed = false;

	struct ts_range_set eff_sc = { 0 };
	const struct ts_range_set *check_sc = sc_set;
	if (sc_set && has_pre_log) {
		eff_sc = ts_rs_intersect(sc_set, &pre_log_vals);
		check_sc = &eff_sc;
	}

	{
		bool saved_use = a->use_var_lookup;
		unsigned int saved_ctx = a->lookup_ctx;
		unsigned int *saved_ptr = a->lookup_ctx_ptr;
		a->use_var_lookup = true;
		a->lookup_ctx = cond.call_ctx;
		a->lookup_ctx_ptr = NULL;

		struct ts_cap_expr *excl = NULL, *sh = NULL;
		unsigned int n_ex = 0, n_sh = 0;

		for (struct ts_attr *at = ts_get_decl_attrs(cond.callee); at; at = at->next) {
			if (!ts_is_trylock_attr(at) ||
			    !ts_trylock_attr_applies_to(at, cond.call->ctype))
				continue;
			struct ts_range_set succ_set;
			if (!ts_get_combined_trylock_success_set(a, at, cond.call, cond.callee,
								 &cond.dom, true, &succ_set))
				continue;
			if (verifier_state &&
			    (ts_val_state_has_acquired(verifier_state, cond.call, at) ||
			     ts_val_state_has_consumed(verifier_state, cond.call, at))) {
				ts_rs_free(&succ_set);
				continue;
			}
			if (!ts_rs_subset_of_set(&edge_set, &succ_set)) {
				if (ts_rs_intersects_set(&edge_set, &succ_set))
					mixed = true;
				ts_rs_free(&succ_set);
				continue;
			}
			if (pending_inout && check_sc && keep_pending &&
			    ts_rs_intersects_set(check_sc, &succ_set) &&
			    !ts_rs_subset_of_set(check_sc, &succ_set)) {
				if (downstream_refines_trylock_call(a, pred, curr, cond.call,
								    &cond.dom, &edge_set,
								    check_sc, &succ_set)) {
					ts_rs_free(&succ_set);
					continue;
				}
			}
			struct ts_cap_expr *at_caps = NULL;
			unsigned int n_at = 0;
			ts_get_attr_caps(a, at, cond.call, cond.callee, &at_caps, &n_at);
			if (n_at > 0) {
				for (unsigned int ci = 0; ci < n_at; ci++) {
					if (verifier_state &&
					    ts_val_state_has_consumed_cap(verifier_state, cond.call,
									  at, (int)ci))
						continue;
					struct ts_range_set acq_cov, cons_cov;
					bool v_handled = collect_cap_handled_ranges(
						a, cond.call, cond.callee, at, ci, &at_caps[ci],
						verifier_state, pend_acq, nr_pa,
						pend_may_cons, nr_pmc,
						&acq_cov, &cons_cov);
					if (v_handled) {
						ts_rs_free(&acq_cov);
						ts_rs_free(&cons_cov);
						continue;
					}
					struct ts_range_set handled = ts_rs_union(&acq_cov, &cons_cov);
					bool all_handled = ts_rs_subset_of_set(&edge_set, &handled);
					bool part_cons = !all_handled &&
							 ts_rs_intersects_set(&edge_set, &cons_cov);
					ts_rs_free(&handled);
					if (all_handled || part_cons) {
						if (!verifier_state && pending_inout &&
						    !ts_cap_should_ignore(&at_caps[ci])) {
							struct ts_range_set must_cov =
								collect_pending_cap_ranges(
									a, cond.call, cond.callee,
									at, ci, &at_caps[ci],
									pend_must_cons, nr_pmust,
									false);
							struct ts_range_set hmust =
								ts_rs_union(&acq_cov, &must_cov);
							struct ts_range_set comp =
								ts_rs_complement(&hmust, &cond.dom);
							struct ts_range_set unrel =
								ts_rs_intersect(&edge_set, &comp);
							ts_rs_free(&must_cov);
							ts_rs_free(&hmust);
							ts_rs_free(&comp);
							if (!ts_rs_empty(&unrel))
								attr_range_set(&pend_unrel, &nr_pu,
									       at, ci, unrel, true);
							else
								ts_rs_free(&unrel);
						}
						ts_rs_free(&cons_cov);
						ts_rs_free(&acq_cov);
						if (part_cons)
							mixed = true;
						continue;
					}
					ts_rs_free(&cons_cov);
					ts_rs_free(&acq_cov);
					if (at->is_shared) {
						sh = ts_pow2_grow_buf(sh, n_sh, sizeof(*sh));
						sh[n_sh++] = at_caps[ci];
					} else {
						excl = ts_pow2_grow_buf(excl, n_ex, sizeof(*excl));
						excl[n_ex++] = at_caps[ci];
					}
					attr_range_set(&pend_acq, &nr_pa, at, ci,
						       ts_rs_clone(&edge_set), true);
					attr_range_set(&pend_held, &nr_ph, at, ci,
						       ts_rs_clone(&edge_set), true);
					struct ts_attr_range_entry *ue =
						attr_range_find(pend_unrel, nr_pu, at, ci);
					if (ue && !ts_rs_empty(&ue->values)) {
						struct ts_range_set ec =
							ts_rs_complement(&edge_set, &cond.dom);
						struct ts_range_set rem =
							ts_rs_intersect(&ue->values, &ec);
						ts_rs_free(&ec);
						ts_rs_free(&ue->values);
						ue->values = rem;
					}
				}
				if (verifier_state) {
					ts_val_state_add_acquired(verifier_state, cond.call, at);
					if (a->verifier)
						ts_verifier_record_call_ctx(a->verifier, cond.call, cond.call_ctx);
				}
			}
			free(at_caps);
			ts_rs_free(&succ_set);
		}

		ts_add_trylock_facts(a, out_set, excl, n_ex, sh, n_sh,
				     cond.call->pos, cond.call);
		free(excl);
		free(sh);

		a->use_var_lookup = saved_use;
		a->lookup_ctx = saved_ctx;
		a->lookup_ctx_ptr = saved_ptr;
	}
	ts_rs_free(&eff_sc);

	if (keep_pending || (pending_inout && nr_pu > 0)) {
		bool keep_pre_log = has_pre_log && pred_is_logical;
		if (!keep_pre_log)
			ts_rs_free(&pre_log_vals);
		ts_rs_widen(&narrowed, TS_MAX_STATE_RANGE_INTERVALS);
		for (unsigned int k = 0; k < nr_pa; k++)
			ts_rs_widen(&pend_acq[k].values, TS_MAX_STATE_RANGE_INTERVALS);
		for (unsigned int k = 0; k < nr_ph; k++)
			ts_rs_widen(&pend_held[k].values, TS_MAX_STATE_RANGE_INTERVALS);
		for (unsigned int k = 0; k < nr_pmc; k++)
			ts_rs_widen(&pend_may_cons[k].values, TS_MAX_STATE_RANGE_INTERVALS);
		for (unsigned int k = 0; k < nr_pmust; k++)
			ts_rs_under_bound(&pend_must_cons[k].values, TS_MAX_STATE_RANGE_INTERVALS);
		for (unsigned int k = 0; k < nr_pu; k++)
			ts_rs_widen(&pend_unrel[k].values, TS_MAX_STATE_RANGE_INTERVALS);
		if (pending_inout->nr == pending_inout->cap) {
			pending_inout->cap = pending_inout->cap ? pending_inout->cap * 2 : 4;
			pending_inout->items = ts_xrealloc(pending_inout->items,
						       pending_inout->cap * sizeof(*pending_inout->items));
		}
		pending_inout->items[pending_inout->nr++] = (struct ts_pending_trylock){
			.call = cond.call,
			.call_ctx = cond.call_ctx,
			.dom = cond.dom,
			.values = narrowed,
			.pre_logical_values = keep_pre_log ? pre_log_vals : (struct ts_range_set){ 0 },
			.has_pre_logical = keep_pre_log,
			.acquired = pend_acq,
			.nr_acquired = nr_pa,
			.held = pend_held,
			.nr_held = nr_ph,
			.may_consumed = pend_may_cons,
			.nr_may_consumed = nr_pmc,
			.must_consumed = pend_must_cons,
			.nr_must_consumed = nr_pmust,
			.unreleased = pend_unrel,
			.nr_unreleased = nr_pu,
		};
	} else {
		ts_rs_free(&narrowed);
		ts_rs_free(&pre_log_vals);
		for (unsigned int i = 0; i < nr_pa; i++)
			ts_rs_free(&pend_acq[i].values);
		free(pend_acq);
		for (unsigned int i = 0; i < nr_ph; i++)
			ts_rs_free(&pend_held[i].values);
		free(pend_held);
		for (unsigned int i = 0; i < nr_pmc; i++)
			ts_rs_free(&pend_may_cons[i].values);
		free(pend_may_cons);
		for (unsigned int i = 0; i < nr_pmust; i++)
			ts_rs_free(&pend_must_cons[i].values);
		free(pend_must_cons);
		for (unsigned int i = 0; i < nr_pu; i++)
			ts_rs_free(&pend_unrel[i].values);
		free(pend_unrel);
	}

	if (mixed && mixed_out && nr_mixed_out) {
		struct ts_overwritten_def od = {
			.def_expr = cond.call,
			.def_ctx = cond.call_ctx,
			.type = cond.call->ctype,
			.has_allowed = false,
			.from_earlier_iter = false,
		};
		struct ts_domain cdom;
		if (ts_domain_for_scalar(cond.call->ctype, &cdom) && ts_domain_eq(&cdom, &cond.dom)) {
			od.has_allowed = true;
			od.allowed = ts_rs_clone(&edge_set);
		}
		*mixed_out = ts_pow2_grow_buf(*mixed_out, *nr_mixed_out, sizeof(**mixed_out));
		(*mixed_out)[(*nr_mixed_out)++] = od;
	}

	ts_rs_free(&edge_set);
	free_cond_res(&cond);
	return true;
}

static struct ts_range_set
collect_pending_cap_ranges(struct ts_analyzer *a, struct expression *call,
			   struct symbol *callee, const struct ts_attr *at,
			   unsigned int cap_idx, const struct ts_cap_expr *cap,
			   const struct ts_attr_range_entry *entries,
			   unsigned int nr, bool match_shared)
{
	struct ts_range_set out;
	ts_rs_init(&out);
	for (unsigned int k = 0; k < nr; k++) {
		const struct ts_attr *other = entries[k].attr;
		if (match_shared && other->is_shared != at->is_shared)
			continue;
		bool hit;
		if (other == at && entries[k].cap_idx == cap_idx) {
			hit = true;
		} else {
			struct ts_cap_expr *ocaps = NULL;
			unsigned int nocaps = 0;
			ts_get_attr_caps(a, other, call, callee, &ocaps, &nocaps);
			hit = (entries[k].cap_idx < nocaps &&
			       ts_cap_equals(&ocaps[entries[k].cap_idx], cap));
			free(ocaps);
		}
		if (hit) {
			struct ts_range_set u = ts_rs_union(&out, &entries[k].values);
			ts_rs_free(&out);
			out = u;
		}
	}
	return out;
}

static bool pending_cap_has_nonempty(struct ts_analyzer *a, struct expression *call,
				     struct symbol *callee, const struct ts_attr *at,
				     unsigned int cap_idx, const struct ts_cap_expr *cap,
				     const struct ts_attr_range_entry *entries,
				     unsigned int nr, bool match_shared)
{
	for (unsigned int k = 0; k < nr; k++) {
		const struct ts_attr *other = entries[k].attr;
		if (ts_rs_empty(&entries[k].values))
			continue;
		if (match_shared && other->is_shared != at->is_shared)
			continue;
		if (other == at && entries[k].cap_idx == cap_idx)
			return true;
		struct ts_cap_expr *ocaps = NULL;
		unsigned int nocaps = 0;
		ts_get_attr_caps(a, other, call, callee, &ocaps, &nocaps);
		bool hit = (entries[k].cap_idx < nocaps &&
			    ts_cap_equals(&ocaps[entries[k].cap_idx], cap));
		free(ocaps);
		if (hit)
			return true;
	}
	return false;
}

void ts_get_terminator_trylock_caps(struct ts_analyzer *a, const struct ts_cfg_block *b,
				    struct ts_pending_list *pending,
				    const struct ts_fact_set *pred_lsets,
				    const struct ts_pending_list *pred_pendings,
				    unsigned int nr_preds,
				    struct ts_cap_expr **out_caps, unsigned int *out_nr)
{
	struct ts_trylock_cond_res cond;
	const struct ts_switch_table *tbl = NULL;
	struct expression *casts[8];
	unsigned int ncasts = 0;
	if (!ts_get_terminator_trylock_cond(a, b, &cond, &tbl, casts, &ncasts))
		return;

	struct ts_range_set *bsets = NULL;
	unsigned int nr_bsets = 0;
	if (tbl) {
		nr_bsets = tbl->nr_cases + 1;
		bsets = ts_xmalloc(nr_bsets * sizeof(*bsets));
		for (unsigned int i = 0; i < tbl->nr_cases; i++)
			bsets[i] = ts_map_backward_bijective(&tbl->cases[i].set, casts, ncasts, &cond.dom);
		bsets[tbl->nr_cases] = ts_map_backward_bijective(&tbl->default_set, casts, ncasts, &cond.dom);
	} else {
		nr_bsets = 2;
		bsets = ts_xmalloc(2 * sizeof(*bsets));
		bsets[0] = ts_rs_clone(&cond.true_set);
		bsets[1] = ts_rs_clone(&cond.false_set);
	}

	const struct ts_pending_trylock *pe = NULL;
	if (pending) {
		for (unsigned int i = 0; i < pending->nr; i++) {
			if (pending->items[i].call == cond.call &&
			    ts_domain_eq(&pending->items[i].dom, &cond.dom)) {
				pe = &pending->items[i];
				for (unsigned int k = 0; k < nr_bsets; k++) {
					struct ts_range_set inter = ts_rs_intersect(&bsets[k], &pe->values);
					ts_rs_free(&bsets[k]);
					bsets[k] = inter;
				}
				break;
			}
		}
	}

	bool saved_use = a->use_var_lookup;
	unsigned int saved_ctx = a->lookup_ctx;
	unsigned int *saved_ptr = a->lookup_ctx_ptr;
	a->use_var_lookup = true;
	a->lookup_ctx = cond.call_ctx;
	a->lookup_ctx_ptr = NULL;

	for (struct ts_attr *at = ts_get_decl_attrs(cond.callee); at; at = at->next) {
		if (!ts_is_trylock_attr(at) ||
		    !ts_trylock_attr_applies_to(at, cond.call->ctype))
			continue;
		struct ts_range_set succ;
		if (!ts_get_combined_trylock_success_set(a, at, cond.call, cond.callee,
							 &cond.dom, true, &succ))
			continue;
		struct ts_cap_expr *at_caps = NULL;
		unsigned int nr_at_caps = 0;
		ts_get_attr_caps(a, at, cond.call, cond.callee, &at_caps, &nr_at_caps);

		for (unsigned int ci = 0; ci < nr_at_caps; ci++) {
			struct ts_range_set acq_set = ts_rs_clone(&succ);
			struct ts_range_set held_set;
			ts_rs_init(&held_set);
			bool has_held = false;
			bool held_other_dom = false;
			if (pe) {
				struct ts_range_set cons_cov = collect_pending_cap_ranges(
					a, cond.call, cond.callee, at, ci, &at_caps[ci],
					pe->must_consumed, pe->nr_must_consumed, false);
				if (!ts_rs_empty(&cons_cov)) {
					struct ts_range_set comp =
						ts_rs_complement(&cons_cov, &cond.dom);
					struct ts_range_set inter = ts_rs_intersect(&acq_set, &comp);
					ts_rs_free(&comp);
					ts_rs_free(&acq_set);
					acq_set = inter;
				}
				ts_rs_free(&cons_cov);

				struct ts_range_set h = collect_pending_cap_ranges(
					a, cond.call, cond.callee, at, ci, &at_caps[ci],
					pe->held, pe->nr_held, true);
				struct ts_range_set acq = collect_pending_cap_ranges(
					a, cond.call, cond.callee, at, ci, &at_caps[ci],
					pe->acquired, pe->nr_acquired, true);
				held_set = ts_rs_union(&h, &acq);
				ts_rs_free(&h);
				ts_rs_free(&acq);
				has_held = !ts_rs_empty(&held_set);
			} else if (pending) {
				for (unsigned int i = 0; i < pending->nr; i++) {
					if (pending->items[i].call == cond.call) {
						if (pending_cap_has_nonempty(
							    a, cond.call, cond.callee, at, ci,
							    &at_caps[ci],
							    pending->items[i].held,
							    pending->items[i].nr_held, true) ||
						    pending_cap_has_nonempty(
							    a, cond.call, cond.callee, at, ci,
							    &at_caps[ci],
							    pending->items[i].acquired,
							    pending->items[i].nr_acquired, true))
							held_other_dom = true;
						break;
					}
				}
			}
			if (!a->verifier && pending && !has_held && !held_other_dom) {
				ts_rs_free(&acq_set);
				ts_rs_free(&held_set);
				continue;
			}
			bool clean = true;
			for (unsigned int k = 0; k < nr_bsets; k++) {
				if (ts_rs_empty(&bsets[k]))
					continue;
				if (ts_rs_subset_of_set(&bsets[k], &acq_set))
					continue;
				if (ts_rs_intersects_set(&bsets[k], &acq_set) ||
				    (has_held && ts_rs_intersects_set(&bsets[k], &held_set))) {
					clean = false;
					break;
				}
			}
			ts_rs_free(&acq_set);
			ts_rs_free(&held_set);
			if (!clean)
				continue;

			if (pred_lsets && (pred_pendings || a->verifier) && nr_preds > 0) {
				enum ts_lock_kind want_kind =
					at->is_shared ? TS_LK_SHARED : TS_LK_EXCLUSIVE;
				bool all_accounted = true;
				for (unsigned int pk = 0; pk < nr_preds; pk++) {
					int fi = ts_fset_find(a, &pred_lsets[pk], &at_caps[ci]);
					if (fi < 0 || a->facts[pred_lsets[pk].ids[fi]].cap.neg)
						continue;
					const struct ts_fact *pf =
						&a->facts[pred_lsets[pk].ids[fi]];
					if (pf->kind != want_kind || pf->depth != 0) {
						all_accounted = false;
						break;
					}
					bool pred_has_at = false;
					if (a->verifier) {
						pred_has_at = ts_verifier_pred_acquired_attr(
							a->verifier, pk, cond.call, at, (int)ci);
					} else {
						for (unsigned int qi = 0; qi < pred_pendings[pk].nr; qi++) {
							const struct ts_pending_trylock *pq =
								&pred_pendings[pk].items[qi];
							if (pq->call != cond.call)
								continue;
							if (pending_cap_has_nonempty(
								    a, cond.call, cond.callee, at, ci,
								    &at_caps[ci], pq->acquired,
								    pq->nr_acquired, true))
								pred_has_at = true;
							break;
						}
					}
					if (!pred_has_at) {
						all_accounted = false;
						break;
					}
				}
				if (all_accounted &&
				    !cap_in_cap_vec(*out_caps, *out_nr, &at_caps[ci])) {
					*out_caps = ts_pow2_grow_buf(*out_caps, *out_nr,
								     sizeof(**out_caps));
					(*out_caps)[(*out_nr)++] = at_caps[ci];
				}
			} else if (!cap_in_cap_vec(*out_caps, *out_nr, &at_caps[ci])) {
				*out_caps = ts_pow2_grow_buf(*out_caps, *out_nr,
							     sizeof(**out_caps));
				(*out_caps)[(*out_nr)++] = at_caps[ci];
			}
		}
		free(at_caps);
		ts_rs_free(&succ);
	}

	a->use_var_lookup = saved_use;
	a->lookup_ctx = saved_ctx;
	a->lookup_ctx_ptr = saved_ptr;

	for (unsigned int k = 0; k < nr_bsets; k++)
		ts_rs_free(&bsets[k]);
	free(bsets);
	free_cond_res(&cond);
}

void ts_join_pending_trylocks(struct ts_pending_list *edges, unsigned int nr_edges,
			      bool has_unvisited_pred, struct ts_pending_list *entry_out)
{
	for (unsigned int ei = 0; ei < nr_edges; ei++) {
		for (unsigned int qi = 0; qi < edges[ei].nr; qi++) {
			const struct ts_pending_trylock *q = &edges[ei].items[qi];
			bool seen = false;
			for (unsigned int k = 0; k < entry_out->nr; k++) {
				if (entry_out->items[k].call == q->call) {
					seen = true;
					break;
				}
			}
			if (seen)
				continue;

			struct ts_range_set full = ts_rs_full(&q->dom);
			struct ts_range_set jvals = has_unvisited_pred ? ts_rs_clone(&full)
								       : (struct ts_range_set){ 0 };
			struct ts_range_set jpre_log = { 0 };
			bool all_pre_log = !has_unvisited_pred;
			bool all_same_dom = !has_unvisited_pred;
			struct ts_attr_range_entry *jacq = NULL, *jheld = NULL;
			struct ts_attr_range_entry *jmay_cons = NULL, *jmust_cons = NULL;
			struct ts_attr_range_entry *junrel = NULL;
			unsigned int n_ja = 0, n_jh = 0, n_jmc = 0, n_jmust = 0, n_ju = 0;

			for (unsigned int oi = 0; oi < nr_edges; oi++) {
				const struct ts_pending_trylock *oq = NULL;
				for (unsigned int k = 0; k < edges[oi].nr; k++) {
					if (edges[oi].items[k].call == q->call) {
						oq = &edges[oi].items[k];
						break;
					}
				}
				if (!oq) {
					ts_rs_free(&jvals);
					jvals = ts_rs_clone(&full);
					all_pre_log = false;
					all_same_dom = false;
					continue;
				}
				bool same_dom = ts_domain_eq(&oq->dom, &q->dom);
				if (same_dom) {
					struct ts_range_set u = ts_rs_union(&jvals, &oq->values);
					ts_rs_free(&jvals);
					jvals = u;
					if (all_pre_log) {
						if (oq->has_pre_logical) {
							struct ts_range_set pu =
								ts_rs_union(&jpre_log, &oq->pre_logical_values);
							ts_rs_free(&jpre_log);
							jpre_log = pu;
						} else {
							all_pre_log = false;
						}
					}
				} else {
					ts_rs_free(&jvals);
					jvals = ts_rs_clone(&full);
					all_pre_log = false;
					all_same_dom = false;
				}
				for (unsigned int k = 0; k < oq->nr_acquired; k++) {
					if (!same_dom)
						attr_range_set(&jacq, &n_ja, oq->acquired[k].attr,
							       oq->acquired[k].cap_idx,
							       ts_rs_clone(&full), false);
					else
						attr_range_set(&jacq, &n_ja, oq->acquired[k].attr,
							       oq->acquired[k].cap_idx,
							       ts_rs_clone(&oq->acquired[k].values),
							       true);
				}
				for (unsigned int k = 0; k < oq->nr_held; k++) {
					if (!same_dom)
						attr_range_set(&jheld, &n_jh, oq->held[k].attr,
							       oq->held[k].cap_idx,
							       ts_rs_clone(&full), false);
					else
						attr_range_set(&jheld, &n_jh, oq->held[k].attr,
							       oq->held[k].cap_idx,
							       ts_rs_clone(&oq->held[k].values),
							       true);
				}
				for (unsigned int k = 0; k < oq->nr_may_consumed; k++) {
					if (!same_dom)
						attr_range_set(&jmay_cons, &n_jmc,
							       oq->may_consumed[k].attr,
							       oq->may_consumed[k].cap_idx,
							       ts_rs_clone(&full), false);
					else
						attr_range_set(&jmay_cons, &n_jmc,
							       oq->may_consumed[k].attr,
							       oq->may_consumed[k].cap_idx,
							       ts_rs_clone(&oq->may_consumed[k].values),
							       true);
				}
				for (unsigned int k = 0; k < oq->nr_unreleased; k++) {
					if (!same_dom)
						attr_range_set(&junrel, &n_ju,
							       oq->unreleased[k].attr,
							       oq->unreleased[k].cap_idx,
							       ts_rs_clone(&full), false);
					else
						attr_range_set(&junrel, &n_ju,
							       oq->unreleased[k].attr,
							       oq->unreleased[k].cap_idx,
							       ts_rs_clone(&oq->unreleased[k].values),
							       true);
				}
			}

			ts_rs_widen(&jvals, TS_MAX_STATE_RANGE_INTERVALS);
			if (all_pre_log)
				ts_rs_widen(&jpre_log, TS_MAX_STATE_RANGE_INTERVALS);
			else
				ts_rs_free(&jpre_log);
			for (unsigned int k = 0; k < n_ja; k++)
				ts_rs_widen(&jacq[k].values, TS_MAX_STATE_RANGE_INTERVALS);
			for (unsigned int k = 0; k < n_jh; k++)
				ts_rs_widen(&jheld[k].values, TS_MAX_STATE_RANGE_INTERVALS);
			for (unsigned int k = 0; k < n_jmc; k++)
				ts_rs_widen(&jmay_cons[k].values, TS_MAX_STATE_RANGE_INTERVALS);
			for (unsigned int k = 0; k < n_ju; k++)
				ts_rs_widen(&junrel[k].values, TS_MAX_STATE_RANGE_INTERVALS);

			if (all_same_dom && n_jmc > 0) {
				for (unsigned int k = 0; k < n_jmc; k++) {
					const struct ts_attr *at = jmay_cons[k].attr;
					unsigned int ci = jmay_cons[k].cap_idx;
					struct ts_range_set acc = ts_rs_clone(&jvals);
					for (unsigned int oi = 0; oi < nr_edges; oi++) {
						const struct ts_pending_trylock *oq = NULL;
						for (unsigned int m = 0; m < edges[oi].nr; m++) {
							if (edges[oi].items[m].call == q->call) {
								oq = &edges[oi].items[m];
								break;
							}
						}
						struct ts_attr_range_entry *me =
							oq ? attr_range_find(oq->must_consumed,
									     oq->nr_must_consumed,
									     at, ci)
							   : NULL;
						struct ts_range_set comp_v =
							oq ? ts_rs_complement(&oq->values, &q->dom)
							   : (struct ts_range_set){ 0 };
						struct ts_range_set eff =
							me ? ts_rs_union(&me->values, &comp_v)
							   : ts_rs_clone(&comp_v);
						ts_rs_free(&comp_v);
						struct ts_range_set next = ts_rs_intersect(&acc, &eff);
						ts_rs_free(&eff);
						ts_rs_free(&acc);
						acc = next;
						if (ts_rs_empty(&acc))
							break;
					}
					if (!ts_rs_empty(&acc))
						attr_range_set_under(&jmust_cons, &n_jmust,
								     at, ci, acc, false);
					else
						ts_rs_free(&acc);
				}
			}

			ts_rs_free(&full);

			if (entry_out->nr == entry_out->cap) {
				entry_out->cap = entry_out->cap ? entry_out->cap * 2 : 4;
				entry_out->items = ts_xrealloc(entry_out->items,
							   entry_out->cap * sizeof(*entry_out->items));
			}
			entry_out->items[entry_out->nr++] = (struct ts_pending_trylock){
				.call = q->call,
				.call_ctx = q->call_ctx,
				.dom = q->dom,
				.values = jvals,
				.pre_logical_values = all_pre_log ? jpre_log : (struct ts_range_set){ 0 },
				.has_pre_logical = all_pre_log,
				.acquired = jacq,
				.nr_acquired = n_ja,
				.held = jheld,
				.nr_held = n_jh,
				.may_consumed = jmay_cons,
				.nr_may_consumed = n_jmc,
				.must_consumed = jmust_cons,
				.nr_must_consumed = n_jmust,
				.unreleased = junrel,
				.nr_unreleased = n_ju,
			};
		}
	}
}

static bool cap_in_pending_consumed(struct ts_analyzer *a, struct ts_pending_trylock *p,
				    struct symbol *callee, const struct ts_cap_expr *cap,
				    const struct ts_range_set *req_vals)
{
	struct ts_range_set covered;
	ts_rs_init(&covered);
	for (unsigned int ci = 0; ci < p->nr_must_consumed; ci++) {
		struct ts_cap_expr *ccaps = NULL;
		unsigned int nccaps = 0;
		ts_get_attr_caps(a, p->must_consumed[ci].attr, p->call, callee, &ccaps, &nccaps);
		unsigned int cidx = p->must_consumed[ci].cap_idx;
		bool hit = (cidx < nccaps && ts_cap_equals(&ccaps[cidx], cap));
		free(ccaps);
		if (hit) {
			struct ts_range_set u = ts_rs_union(&covered, &p->must_consumed[ci].values);
			ts_rs_free(&covered);
			covered = u;
		}
	}
	bool res = !ts_rs_empty(&covered) &&
		   (!req_vals || ts_rs_subset_of_set(req_vals, &covered));
	ts_rs_free(&covered);
	return res;
}

void ts_drop_unheld_pending_acquires(struct ts_analyzer *a, struct ts_pending_list *entry_pending,
				     const struct ts_block_info *binfo)
{
	for (unsigned int i = 0; i < entry_pending->nr; i++) {
		struct ts_pending_trylock *p = &entry_pending->items[i];
		struct symbol *callee = ts_get_call_decl(p->call);
		if (!callee) {
			for (unsigned int k = 0; k < p->nr_acquired; k++)
				ts_rs_free(&p->acquired[k].values);
			free(p->acquired);
			p->acquired = NULL;
			p->nr_acquired = 0;
			for (unsigned int k = 0; k < p->nr_held; k++)
				ts_rs_free(&p->held[k].values);
			free(p->held);
			p->held = NULL;
			p->nr_held = 0;
			continue;
		}
		bool saved_use = a->use_var_lookup;
		unsigned int saved_ctx = a->lookup_ctx;
		unsigned int *saved_ptr = a->lookup_ctx_ptr;
		a->use_var_lookup = true;
		a->lookup_ctx = p->call_ctx;
		a->lookup_ctx_ptr = NULL;

		for (unsigned int k = 0; k < p->nr_acquired; ) {
			const struct ts_attr *at = p->acquired[k].attr;
			unsigned int ci = p->acquired[k].cap_idx;
			enum ts_lock_kind want_kind = at->is_shared ? TS_LK_SHARED : TS_LK_EXCLUSIVE;
			struct ts_cap_expr *caps = NULL;
			unsigned int ncaps = 0;
			ts_get_attr_caps(a, at, p->call, callee, &caps, &ncaps);
			bool held = true;
			if (ci < ncaps && !ts_cap_should_ignore(&caps[ci]) &&
			    !cap_in_pending_consumed(a, p, callee, &caps[ci], &p->acquired[k].values)) {
				int fidx = ts_fset_find(a, &binfo->entry_set, &caps[ci]);
				if (fidx < 0 || a->facts[binfo->entry_set.ids[fidx]].cap.neg ||
				    a->facts[binfo->entry_set.ids[fidx]].kind != want_kind)
					held = false;
			}
			free(caps);
			if (!held) {
				attr_range_erase(p->held, &p->nr_held, at, ci);
				ts_rs_free(&p->acquired[k].values);
				p->acquired[k] = p->acquired[--p->nr_acquired];
				continue;
			}
			attr_range_set(&p->held, &p->nr_held, at, ci, ts_rs_clone(&p->values), true);
			k++;
		}

		for (unsigned int k = 0; k < p->nr_held; ) {
			const struct ts_attr *at = p->held[k].attr;
			unsigned int ci = p->held[k].cap_idx;
			enum ts_lock_kind want_kind = at->is_shared ? TS_LK_SHARED : TS_LK_EXCLUSIVE;
			struct ts_cap_expr *caps = NULL;
			unsigned int ncaps = 0;
			ts_get_attr_caps(a, at, p->call, callee, &caps, &ncaps);
			bool held = true;
			if (ci < ncaps && !ts_cap_should_ignore(&caps[ci]) &&
			    !cap_in_pending_consumed(a, p, callee, &caps[ci], &p->held[k].values)) {
				int fidx = ts_fset_find(a, &binfo->entry_set, &caps[ci]);
				if (fidx < 0 || a->facts[binfo->entry_set.ids[fidx]].cap.neg ||
				    a->facts[binfo->entry_set.ids[fidx]].kind != want_kind)
					held = false;
			}
			free(caps);
			if (!held) {
				ts_rs_free(&p->held[k].values);
				p->held[k] = p->held[--p->nr_held];
				continue;
			}
			k++;
		}

		a->use_var_lookup = saved_use;
		a->lookup_ctx = saved_ctx;
		a->lookup_ctx_ptr = saved_ptr;
	}
}

static const void *pending_elem_ctx_key(const struct ts_cfg_elem *el)
{
	if (el->kind == TS_ELEM_DECL)
		return el->decl;
	if (el->kind == TS_ELEM_STMT)
		return el->stmt;
	if (el->kind == TS_ELEM_CLEANUP)
		return el;
	return el->expr;
}

static bool pending_elem_is_unevaluated(const struct ts_cfg *cfg,
					const struct ts_cfg_elem *el,
					const void *key)
{
	if (el->kind == TS_ELEM_CLEANUP)
		return el->decl && ts_cfg_is_unevaluated(cfg, el->decl);
	return key && ts_cfg_is_unevaluated(cfg, key);
}

static struct symbol *pending_cleanup_callee(struct expression *cl_expr,
					     struct expression **call_out)
{
	*call_out = NULL;
	if (!cl_expr)
		return NULL;
	if (cl_expr->type == EXPR_CALL) {
		*call_out = cl_expr;
		return ts_get_call_decl(cl_expr);
	}
	struct expression *fn = ts_unwrap_callee_expr(cl_expr);
	if (fn && fn->type == EXPR_SYMBOL)
		return fn->symbol;
	if (fn && fn->type == EXPR_PREOP && fn->op == '*' &&
	    fn->ts_is_lval_deref && fn->unop &&
	    fn->unop->type == EXPR_SYMBOL)
		return fn->unop->symbol;
	return NULL;
}

static bool callee_has_release_attr(struct symbol *callee)
{
	for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
		if (at->kind == TS_ATTR_RELEASE_CAPABILITY ||
		    at->kind == TS_ATTR_RELEASE_SHARED_CAPABILITY ||
		    at->kind == TS_ATTR_RELEASE_GENERIC_CAPABILITY)
			return true;
	}
	return false;
}

static void sim_fset_add(struct ts_analyzer *a, struct ts_fact_set *fset,
			 struct ts_cap_expr cap, enum ts_lock_kind lk,
			 struct position loc, bool assert_only)
{
	if (ts_cap_should_ignore(&cap))
		return;
	if (assert_only) {
		int idx = ts_fset_find(a, fset, &cap);
		if (idx >= 0 && !a->facts[fset->ids[idx]].cap.neg)
			return;
		struct ts_cap_expr neg_c = ts_cap_negate(cap);
		ts_fset_remove(a, fset, &neg_c);
		unsigned int fid = ts_fact_create(a, cap, lk, loc, TS_FS_ASSERTED, 0);
		ts_fset_add_id(fset, fid);
		return;
	}
	struct ts_cap_expr neg_c = ts_cap_negate(cap);
	ts_fset_remove(a, fset, &neg_c);
	int idx = ts_fset_find(a, fset, &cap);
	if (idx >= 0) {
		struct ts_fact ef = a->facts[fset->ids[idx]];
		if (ef.cap.reentrant && ef.kind == lk) {
			unsigned int nfid = ts_fact_create(a, ef.cap, lk, loc,
							   TS_FS_ACQUIRED, ef.depth + 1);
			ts_fset_replace(fset, idx, nfid);
		} else if (ef.kind == TS_LK_SHARED && lk == TS_LK_EXCLUSIVE) {
			unsigned int nfid = ts_fact_create(a, ef.cap, lk, loc,
							   TS_FS_ACQUIRED, ef.depth);
			ts_fset_replace(fset, idx, nfid);
		}
		return;
	}
	unsigned int fid = ts_fact_create(a, cap, lk, loc, TS_FS_ACQUIRED, 0);
	ts_fset_add_id(fset, fid);
}

static void sim_fset_remove(struct ts_analyzer *a, struct ts_fact_set *fset,
			    const struct ts_cap_expr *cap)
{
	if (ts_cap_should_ignore(cap))
		return;
	int idx = ts_fset_find(a, fset, cap);
	if (idx < 0)
		return;
	struct ts_fact ldat = a->facts[fset->ids[idx]];
	ts_fset_remove(a, fset, cap);
	if (ldat.depth > 0) {
		unsigned int nid = ts_fact_create(a, ldat.cap, ldat.kind, ldat.loc,
						  ldat.source, ldat.depth - 1);
		ts_fset_add_id(fset, nid);
	}
}

static void consume_unacquired_pending_cap(struct ts_analyzer *a,
					   struct ts_pending_list *pending,
					   const struct ts_cap_expr *rcap)
{
	for (unsigned int i = 0; i < pending->nr; i++) {
		struct ts_pending_trylock *p = &pending->items[i];
		struct symbol *callee = ts_get_call_decl(p->call);
		if (!callee)
			continue;

		bool saved_use = a->use_var_lookup;
		unsigned int saved_ctx = a->lookup_ctx;
		unsigned int *saved_ptr = a->lookup_ctx_ptr;
		a->use_var_lookup = true;
		a->lookup_ctx = p->call_ctx;
		a->lookup_ctx_ptr = NULL;

		for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
			if (!ts_is_trylock_attr(at) ||
			    !ts_trylock_attr_applies_to(at, p->call->ctype))
				continue;
			struct ts_range_set succ_set;
			if (!ts_get_combined_trylock_success_set(a, at, p->call, callee,
								 &p->dom, true, &succ_set))
				continue;
			struct ts_range_set cand = ts_rs_intersect(&p->values, &succ_set);
			ts_rs_free(&succ_set);
			if (ts_rs_empty(&cand)) {
				ts_rs_free(&cand);
				continue;
			}
			struct ts_cap_expr *caps = NULL;
			unsigned int ncaps = 0;
			ts_get_attr_caps(a, at, p->call, callee, &caps, &ncaps);
			for (unsigned int ci = 0; ci < ncaps; ci++) {
				if (ts_cap_should_ignore(&caps[ci]) ||
				    !ts_cap_matches(&caps[ci], rcap))
					continue;
				struct ts_range_set acq_cov = collect_pending_cap_ranges(
					a, p->call, callee, at, ci, &caps[ci],
					p->acquired, p->nr_acquired, true);
				struct ts_range_set unacq;
				if (!ts_rs_empty(&acq_cov)) {
					struct ts_range_set comp = ts_rs_complement(&acq_cov, &p->dom);
					unacq = ts_rs_intersect(&cand, &comp);
					ts_rs_free(&comp);
				} else {
					unacq = ts_rs_clone(&cand);
				}
				ts_rs_free(&acq_cov);
				if (!ts_rs_empty(&unacq)) {
					attr_range_set(&p->may_consumed, &p->nr_may_consumed,
						       at, ci, ts_rs_clone(&unacq), true);
					struct ts_attr_range_entry *ce =
						attr_range_find(p->may_consumed,
								p->nr_may_consumed, at, ci);
					if (ce)
						ts_rs_widen(&ce->values,
							    TS_MAX_STATE_RANGE_INTERVALS);
					attr_range_set_under(&p->must_consumed,
							     &p->nr_must_consumed,
							     at, ci, ts_rs_clone(&unacq), true);
					struct ts_attr_range_entry *ue =
						attr_range_find(p->unreleased,
								p->nr_unreleased, at, ci);
					if (ue) {
						struct ts_range_set comp =
							ts_rs_complement(&unacq, &p->dom);
						struct ts_range_set rem =
							ts_rs_intersect(&ue->values, &comp);
						ts_rs_free(&comp);
						ts_rs_free(&ue->values);
						if (ts_rs_empty(&rem)) {
							ts_rs_free(&rem);
							*ue = p->unreleased[--p->nr_unreleased];
						} else {
							ue->values = rem;
						}
					}
					ts_rs_free(&unacq);
				} else {
					ts_rs_free(&unacq);
				}
			}
			free(caps);
			ts_rs_free(&cand);
		}

		a->use_var_lookup = saved_use;
		a->lookup_ctx = saved_ctx;
		a->lookup_ctx_ptr = saved_ptr;
	}
}

static void seed_pending_trylock(struct ts_pending_list *pending,
				 struct expression *call, unsigned int call_ctx)
{
	struct ts_domain dom;
	if (!ts_domain_for_scalar(call->ctype, &dom))
		return;
	if (pending->nr == pending->cap) {
		pending->cap = pending->cap ? pending->cap * 2 : 4;
		pending->items = ts_xrealloc(pending->items,
					     pending->cap * sizeof(*pending->items));
	}
	pending->items[pending->nr++] = (struct ts_pending_trylock){
		.call = call,
		.call_ctx = call_ctx,
		.dom = dom,
		.values = ts_rs_full(&dom),
	};
}

void ts_update_pending_trylocks(struct ts_analyzer *a, struct ts_pending_list *entry_pending,
				const struct ts_cfg_block *bb, const struct ts_block_info *binfo)
{
	bool has_trylock = false;
	bool has_release = false;

	for (unsigned int ei = 0; ei < bb->nr_elems; ei++) {
		const struct ts_cfg_elem *el = &bb->elems[ei];
		const void *key = pending_elem_ctx_key(el);
		if (pending_elem_is_unevaluated(a->cfg, el, key))
			continue;
		if (el->kind == TS_ELEM_CLEANUP) {
			struct expression *call_exp = NULL;
			struct symbol *callee = pending_cleanup_callee(el->expr, &call_exp);
			if (callee && el->decl && callee_has_release_attr(callee))
				has_release = true;
			continue;
		}
		if (el->kind != TS_ELEM_EXPR || !el->expr)
			continue;
		struct expression *e = el->expr;
		if (e->ts_is_addrof || e->ts_is_array_decay || e->ts_is_fn_decay)
			continue;
		if (e->type == EXPR_CALL) {
			if (lookup_last_cond_block(a, e))
				has_trylock = true;
			struct symbol *callee = ts_get_call_decl(e);
			if (callee && callee_has_release_attr(callee))
				has_release = true;
		}
	}

	if (entry_pending->nr == 0 && !has_trylock)
		return;

	if (has_trylock || has_release) {
		unsigned int upd = a->vmap.block_entry_upd[bb->id];
		unsigned int cur_ctx = a->vmap.block_entry_ctx[bb->id];
		struct ts_fact_set sim_set = { 0 };
		if (has_release)
			sim_set = ts_fset_clone(&binfo->entry_set);

		bool saved_use = a->use_var_lookup;
		unsigned int saved_ctx = a->lookup_ctx;
		unsigned int *saved_ptr = a->lookup_ctx_ptr;

		for (unsigned int ei = 0; ei < bb->nr_elems; ei++) {
			const struct ts_cfg_elem *el = &bb->elems[ei];
			const void *key = pending_elem_ctx_key(el);
			if (pending_elem_is_unevaluated(a->cfg, el, key))
				continue;
			if (el->kind == TS_ELEM_EXPR && el->expr &&
			    (el->expr->ts_is_addrof || el->expr->ts_is_array_decay ||
			     el->expr->ts_is_fn_decay))
				continue;

			unsigned int pre_ctx = cur_ctx;
			unsigned int post_ctx = ts_vmap_next_ctx(a, bb->id, &upd, key, cur_ctx);
			cur_ctx = post_ctx;

			if (has_release) {
				struct symbol *callee = NULL;
				struct expression *call_exp = NULL;
				struct ts_sexpr *self_se = NULL;
				struct position loc = { 0 };

				if (el->kind == TS_ELEM_CLEANUP) {
					callee = pending_cleanup_callee(el->expr, &call_exp);
					if (callee && el->decl) {
						a->use_var_lookup = true;
						a->lookup_ctx = pre_ctx;
						a->lookup_ctx_ptr = NULL;
						self_se = call_exp ? NULL
								   : ts_translate_var_sexpr(a, el->decl);
						loc = el->decl->pos;
					} else {
						callee = NULL;
					}
				} else if (el->kind == TS_ELEM_EXPR && el->expr &&
					   el->expr->type == EXPR_CALL) {
					callee = ts_get_call_decl(el->expr);
					call_exp = el->expr;
					loc = el->expr->pos;
				}

				if (callee && ts_get_decl_attrs(callee)) {
					struct ts_cap_expr *excl_rem = NULL, *sh_rem = NULL, *gen_rem = NULL;
					struct ts_cap_expr *excl_add = NULL, *sh_add = NULL;
					struct ts_cap_expr *assert_ex = NULL, *assert_sh = NULL;
					unsigned int n_er = 0, n_sr = 0, n_gr = 0;
					unsigned int n_ea = 0, n_sa = 0, n_aex = 0, n_ash = 0;

					a->use_var_lookup = true;
					a->lookup_ctx_ptr = NULL;
					for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
						switch (at->kind) {
						case TS_ATTR_RELEASE_CAPABILITY:
							a->lookup_ctx = pre_ctx;
							ts_get_attr_caps_self(a, at, call_exp, callee,
									      self_se, &excl_rem, &n_er);
							break;
						case TS_ATTR_RELEASE_SHARED_CAPABILITY:
							a->lookup_ctx = pre_ctx;
							ts_get_attr_caps_self(a, at, call_exp, callee,
									      self_se, &sh_rem, &n_sr);
							break;
						case TS_ATTR_RELEASE_GENERIC_CAPABILITY:
							a->lookup_ctx = pre_ctx;
							ts_get_attr_caps_self(a, at, call_exp, callee,
									      self_se, &gen_rem, &n_gr);
							break;
						case TS_ATTR_ACQUIRE_CAPABILITY:
						case TS_ATTR_ACQUIRE_SHARED_CAPABILITY:
							a->lookup_ctx = post_ctx;
							if (at->is_shared)
								ts_get_attr_caps_self(a, at, call_exp, callee,
										      self_se, &sh_add, &n_sa);
							else
								ts_get_attr_caps_self(a, at, call_exp, callee,
										      self_se, &excl_add, &n_ea);
							break;
						case TS_ATTR_ASSERT_CAPABILITY:
						case TS_ATTR_ASSERT_SHARED_CAPABILITY:
							a->lookup_ctx = post_ctx;
							if (at->is_shared)
								ts_get_attr_caps_self(a, at, call_exp, callee,
										      self_se, &assert_sh, &n_ash);
							else
								ts_get_attr_caps_self(a, at, call_exp, callee,
										      self_se, &assert_ex, &n_aex);
							break;
						default:
							break;
						}
					}

					struct ts_cap_expr *rem_arrs[3] = { excl_rem, sh_rem, gen_rem };
					unsigned int rem_cnts[3] = { n_er, n_sr, n_gr };
					enum ts_lock_kind rem_kinds[3] = {
						TS_LK_EXCLUSIVE, TS_LK_SHARED, TS_LK_GENERIC
					};
					for (int rk_i = 0; rk_i < 3; rk_i++) {
						enum ts_lock_kind rk = rem_kinds[rk_i];
						for (unsigned int ri = 0; ri < rem_cnts[rk_i]; ri++) {
							const struct ts_cap_expr *rcap = &rem_arrs[rk_i][ri];
							if (ts_cap_should_ignore(rcap))
								continue;
							int sidx = ts_fset_find(a, &sim_set, rcap);
							bool held_reent_outer = false;
							if (sidx >= 0) {
								const struct ts_fact *sf =
									&a->facts[sim_set.ids[sidx]];
								if (!sf->cap.neg && sf->cap.reentrant &&
								    (rk == TS_LK_GENERIC || sf->kind == rk))
									held_reent_outer = true;
							}
							if (!held_reent_outer && entry_pending->nr > 0)
								consume_unacquired_pending_cap(
									a, entry_pending, rcap);
							sim_fset_remove(a, &sim_set, rcap);
						}
					}

					for (unsigned int ai = 0; ai < n_aex; ai++)
						sim_fset_add(a, &sim_set, assert_ex[ai],
							     TS_LK_EXCLUSIVE, loc, true);
					for (unsigned int ai = 0; ai < n_ash; ai++)
						sim_fset_add(a, &sim_set, assert_sh[ai],
							     TS_LK_SHARED, loc, true);
					for (unsigned int ai = 0; ai < n_ea; ai++)
						sim_fset_add(a, &sim_set, excl_add[ai],
							     TS_LK_EXCLUSIVE, loc, false);
					for (unsigned int ai = 0; ai < n_sa; ai++)
						sim_fset_add(a, &sim_set, sh_add[ai],
							     TS_LK_SHARED, loc, false);

					free(excl_rem);
					free(sh_rem);
					free(gen_rem);
					free(excl_add);
					free(sh_add);
					free(assert_ex);
					free(assert_sh);
				}
			}

			if (el->kind == TS_ELEM_EXPR && el->expr) {
				/* A call executed again in this block returns a new value */
				for (unsigned int i = 0; i < entry_pending->nr; ) {
					if (entry_pending->items[i].call == el->expr) {
						free_pending_entry(&entry_pending->items[i]);
						entry_pending->items[i] =
							entry_pending->items[--entry_pending->nr];
						continue;
					}
					i++;
				}
				if (el->expr->type == EXPR_CALL) {
					struct ts_cfg_block *last_bb =
						lookup_last_cond_block(a, el->expr);
					if (last_bb &&
					    (has_release || last_bb != bb ||
					     is_loop_cond_call(a, el->expr)))
						seed_pending_trylock(entry_pending, el->expr, pre_ctx);
				}
			}
		}

		a->use_var_lookup = saved_use;
		a->lookup_ctx = saved_ctx;
		a->lookup_ctx_ptr = saved_ptr;
		if (has_release)
			ts_fset_free(&sim_set);
	}

	if (entry_pending->nr == 0)
		return;

	bool any_changed = false;
	for (unsigned int i = 0; i < binfo->entry_set.nr; i++) {
		const struct ts_fact *fe = &a->facts[binfo->entry_set.ids[i]];
		if (fe->cap.neg)
			continue;
		int xidx = ts_fset_find(a, &binfo->exit_set, &fe->cap);
		if (xidx < 0) {
			any_changed = true;
			break;
		}
		const struct ts_fact *fx = &a->facts[binfo->exit_set.ids[xidx]];
		if (fx->cap.neg || fx->kind != fe->kind || fx->depth < fe->depth) {
			any_changed = true;
			break;
		}
	}
	if (!any_changed)
		return;

	for (unsigned int i = 0; i < entry_pending->nr; i++) {
		struct ts_pending_trylock *p = &entry_pending->items[i];
		struct symbol *callee = ts_get_call_decl(p->call);
		if (!callee)
			continue;

		bool saved_use = a->use_var_lookup;
		unsigned int saved_ctx = a->lookup_ctx;
		unsigned int *saved_ptr = a->lookup_ctx_ptr;
		a->use_var_lookup = true;
		a->lookup_ctx = p->call_ctx;
		a->lookup_ctx_ptr = NULL;

		for (unsigned int k = 0; k < p->nr_acquired; ) {
			const struct ts_attr *at = p->acquired[k].attr;
			unsigned int ci = p->acquired[k].cap_idx;
			enum ts_lock_kind want_kind = at->is_shared ? TS_LK_SHARED : TS_LK_EXCLUSIVE;
			struct ts_cap_expr *caps = NULL;
			unsigned int ncaps = 0;
			ts_get_attr_caps(a, at, p->call, callee, &caps, &ncaps);
			bool released = false;
			if (ci < ncaps && !ts_cap_should_ignore(&caps[ci])) {
				int eidx = ts_fset_find(a, &binfo->entry_set, &caps[ci]);
				if (eidx >= 0) {
					const struct ts_fact *fe =
						&a->facts[binfo->entry_set.ids[eidx]];
					if (!fe->cap.neg) {
						int xidx = ts_fset_find(a, &binfo->exit_set,
									&caps[ci]);
						if (xidx < 0) {
							released = true;
						} else {
							const struct ts_fact *fx =
								&a->facts[binfo->exit_set.ids[xidx]];
							if (fx->cap.neg || fx->kind != want_kind ||
							    fx->kind != fe->kind ||
							    fx->depth < fe->depth)
								released = true;
						}
					}
				}
			}
			free(caps);
			if (released) {
				attr_range_erase(p->held, &p->nr_held, at, ci);
				attr_range_set_under(&p->must_consumed, &p->nr_must_consumed,
						     at, ci,
						     ts_rs_clone(&p->acquired[k].values), true);
				attr_range_set(&p->may_consumed, &p->nr_may_consumed, at, ci,
					       p->acquired[k].values, true);
				p->acquired[k] = p->acquired[--p->nr_acquired];
				continue;
			}
			k++;
		}

		for (unsigned int k = 0; k < p->nr_held; ) {
			const struct ts_attr *at = p->held[k].attr;
			unsigned int ci = p->held[k].cap_idx;
			enum ts_lock_kind want_kind = at->is_shared ? TS_LK_SHARED : TS_LK_EXCLUSIVE;
			struct ts_cap_expr *caps = NULL;
			unsigned int ncaps = 0;
			ts_get_attr_caps(a, at, p->call, callee, &caps, &ncaps);
			bool released = false;
			if (ci < ncaps && !ts_cap_should_ignore(&caps[ci])) {
				int eidx = ts_fset_find(a, &binfo->entry_set, &caps[ci]);
				if (eidx >= 0) {
					const struct ts_fact *fe =
						&a->facts[binfo->entry_set.ids[eidx]];
					if (!fe->cap.neg) {
						int xidx = ts_fset_find(a, &binfo->exit_set,
									&caps[ci]);
						if (xidx < 0) {
							released = true;
						} else {
							const struct ts_fact *fx =
								&a->facts[binfo->exit_set.ids[xidx]];
							if (fx->cap.neg || fx->kind != want_kind ||
							    fx->kind != fe->kind ||
							    fx->depth < fe->depth)
								released = true;
						}
					}
				}
			}
			free(caps);
			if (released) {
				ts_rs_free(&p->held[k].values);
				p->held[k] = p->held[--p->nr_held];
				continue;
			}
			k++;
		}

		a->use_var_lookup = saved_use;
		a->lookup_ctx = saved_ctx;
		a->lookup_ctx_ptr = saved_ptr;
	}
}

void ts_warn_unreleased_pending(struct ts_analyzer *a,
				const struct ts_pending_list *exit_pending,
				const struct ts_fact_set *expected_exit,
				const struct ts_fact_set *exit_set,
				struct position exit_pos,
				enum ts_lek lek)
{
	if (!exit_pending || exit_pending->nr == 0)
		return;

	struct ts_fact_set empty_exp = { 0 };
	struct ts_fact_set leak_set = { 0 };
	bool saved_use = a->use_var_lookup;
	unsigned int saved_ctx = a->lookup_ctx;
	unsigned int *saved_ptr = a->lookup_ctx_ptr;

	for (unsigned int i = 0; i < exit_pending->nr; i++) {
		const struct ts_pending_trylock *p = &exit_pending->items[i];
		if (p->nr_unreleased == 0)
			continue;
		struct symbol *callee = ts_get_call_decl(p->call);
		if (!callee)
			continue;
		a->use_var_lookup = true;
		a->lookup_ctx = p->call_ctx;
		a->lookup_ctx_ptr = NULL;

		for (unsigned int k = 0; k < p->nr_unreleased; k++) {
			if (ts_rs_empty(&p->unreleased[k].values))
				continue;
			const struct ts_attr *at = p->unreleased[k].attr;
			unsigned int ci = p->unreleased[k].cap_idx;
			struct ts_cap_expr *caps = NULL;
			unsigned int ncaps = 0;
			ts_get_attr_caps(a, at, p->call, callee, &caps, &ncaps);
			if (ci < ncaps && !ts_cap_should_ignore(&caps[ci])) {
				int eidx = ts_fset_find(a, expected_exit, &caps[ci]);
				int xidx = ts_fset_find(a, exit_set, &caps[ci]);
				bool in_exp = (eidx >= 0 && !a->facts[expected_exit->ids[eidx]].cap.neg);
				bool in_exit = (xidx >= 0 && !a->facts[exit_set->ids[xidx]].cap.neg);
				if (!in_exp && !in_exit &&
				    ts_fset_find(a, &leak_set, &caps[ci]) < 0) {
					unsigned int fid = ts_fact_create(
						a, caps[ci],
						at->is_shared ? TS_LK_SHARED : TS_LK_EXCLUSIVE,
						p->call->pos, TS_FS_ACQUIRED, 0);
					ts_fset_add_id(&leak_set, fid);
				}
			}
			free(caps);
		}
	}

	a->use_var_lookup = saved_use;
	a->lookup_ctx = saved_ctx;
	a->lookup_ctx_ptr = saved_ptr;

	if (leak_set.nr > 0)
		ts_intersect_and_warn(a, &empty_exp, &leak_set, exit_pos,
				      lek,
				      TS_LEK_NOT_LOCKED_AT_END_OF_FUNCTION,
				      NULL, 0, false, true, NULL);
	ts_fset_free(&empty_exp);
	ts_fset_free(&leak_set);
}
