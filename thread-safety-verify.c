// SPDX-License-Identifier: MIT
/*
 * Callee-side try-acquire function body verifier for C thread-safety analysis.
 * Ported from LLVM's ThreadSafetyTrylockVerify.cpp (C subset).
 */

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "expression.h"
#include "lib.h"
#include "options.h"
#include "parse.h"
#include "symbol.h"
#include "target.h"
#include "thread-safety-internal.h"

#define TS_MAX_BUNDLES_PER_BLOCK  64
#define TS_MAX_RETURN_OUTCOMES    64
#define TS_MAX_RETURN_EVAL_STEPS  4096
#define TS_MAX_TRYLOCK_SCAN_STEPS 65536

/* ========================================================================
 * Internal Types
 * ======================================================================== */

struct ts_pending_acq {
	struct ts_cap_expr cap;
	enum ts_lock_kind lk;
	struct position loc;
	unsigned int depth;
	bool may_only;
	bool incremental;
};

struct ts_ret_outcome {
	struct ts_range_set values;
	struct ts_fact_set lockset;
	struct ts_pending_acq *pending;
	unsigned int nr_pending;
};

struct ts_edge_bundle {
	struct ts_fact_set lockset;
	struct ts_val_state val_state;
};

struct ts_bundle_list {
	struct ts_edge_bundle *items;
	unsigned int nr;
	unsigned int cap;
};

struct ts_call_ctx_entry {
	struct expression *call;
	unsigned int ctx_id;
};

struct ts_acq_caps_entry {
	struct expression *call;
	const struct ts_attr *attr;
	unsigned int ctx;
	struct ts_cap_expr *caps;
	unsigned int ncaps;
};

struct ts_pt_ret_entry {
	struct statement *ret_stmt;
	bool has_expected;
	struct ts_fact_set expected;
	unsigned int ctx_id;
};

struct ts_injected_cleanup_cap {
	unsigned int bid;
	struct symbol *cleanup_var;
	struct ts_cap_expr cap;
	enum ts_lock_kind lk;
};

struct ts_pred_edge_attrs {
	struct ts_acquired_key *acquired;
	unsigned int nr_acquired;
	struct ts_consumed_key *consumed;
	unsigned int nr_consumed;
};

struct ts_verifier {
	struct ts_analyzer *a;
	struct ts_cfg *cfg;
	unsigned int nr_blocks;

	struct ts_trylock_exit_spec *exit_specs;
	unsigned int nr_exit_specs;
	struct ts_cap_expr *exit_caps;
	unsigned int nr_exit_caps;
	struct ts_domain ret_dom;

	struct symbol **escaped;
	unsigned int nr_escaped;

	/* Discarded calls & value-position logical ops */
	struct expression **discarded_calls;
	unsigned int nr_discarded_calls;
	struct expression **value_logical_ops;
	unsigned int nr_value_logical_ops;

	/* Call -> LocalVarContext map */
	struct ts_call_ctx_entry *call_ctxs;
	unsigned int nr_call_ctxs;
	unsigned int cap_call_ctxs;

	/* (call, attr, ctx) -> capabilities, for ts_verifier_exit_block() (hash) */
	struct ts_acq_caps_entry *acq_caps;
	unsigned int nr_acq_caps;
	unsigned int cap_acq_caps;

	/* Pure exit path tracking */
	bool *pure_blocks;
	bool *keep_state_for_exit;
	bool *collapsed_bundles;
	bool *bundle_overflow;
	struct ts_bundle_list *pure_bundles;

	/* Per-block exit & pre-return states */
	struct ts_val_state *block_exit_state;
	struct ts_fact_set *pre_ret_lockset;
	struct ts_val_state *pre_ret_state;
	unsigned int *pre_ret_ctx;

	/* Current block transient state */
	const struct ts_cfg_block *cur_bb;
	unsigned int cur_bid;
	bool cur_is_pure;
	bool cur_seen_ret;
	struct ts_val_state cur_state;
	unsigned int val_upd_idx;
	unsigned int val_stmt_ctx;
	const struct ts_cfg_block **back_preds;
	unsigned int nr_back_preds;
	struct ts_fact_set *pure_pred_lsets;
	unsigned int nr_pure_pred_lsets;
	struct ts_pred_edge_attrs *joined_preds;
	unsigned int nr_joined_preds;
	struct expression **cur_block_trylocks;
	unsigned int nr_cur_block_trylocks;

	/* Capabilities injected into lb->fset for post-return cleanups */
	struct ts_injected_cleanup_cap *injected_cleanups;
	unsigned int nr_injected_cleanups;

	/* Return evaluation budget */
	bool in_ret_eval;
	bool ret_eval_exhausted;
	unsigned int cur_ret_ctx;
	unsigned int ret_eval_steps;
	unsigned int ret_scan_steps;
};

/* ========================================================================
 * Small Helpers
 * ======================================================================== */

static size_t work_item_hash(const struct expression *e, unsigned int ctx, bool use_state)
{
	uint64_t x = (uint64_t)(uintptr_t)e;
	x ^= ((uint64_t)ctx << 1) | (uint64_t)(use_state ? 1 : 0);
	x ^= x >> 33;
	x *= 0xff51afd7ed558ccdULL;
	x ^= x >> 33;
	x *= 0xc4ceb9fe1a85ec53ULL;
	x ^= x >> 33;
	return (size_t)x;
}

struct ts_work_item {
	struct expression *e;
	unsigned int ctx;
	bool use_state;
};

struct ts_work_vis_set {
	struct ts_work_item *slots;
	unsigned int cap;
	unsigned int nr;
};

static void work_vis_init(struct ts_work_vis_set *vs)
{
	vs->cap = 32;
	vs->nr = 0;
	vs->slots = ts_xcalloc(vs->cap, sizeof(*vs->slots));
}

static void work_vis_free(struct ts_work_vis_set *vs)
{
	free(vs->slots);
	vs->slots = NULL;
	vs->cap = 0;
	vs->nr = 0;
}

static bool work_vis_insert(struct ts_work_vis_set *vs, struct expression *e,
			    unsigned int ctx, bool use_state)
{
	if (!vs->slots)
		work_vis_init(vs);
	size_t mask = vs->cap - 1;
	size_t h = work_item_hash(e, ctx, use_state) & mask;
	while (vs->slots[h].e) {
		if (vs->slots[h].e == e && vs->slots[h].ctx == ctx &&
		    vs->slots[h].use_state == use_state)
			return false;
		h = (h + 1) & mask;
	}
	if (vs->nr * 2 >= vs->cap) {
		unsigned int ncap = vs->cap * 2;
		struct ts_work_item *nt = ts_xcalloc(ncap, sizeof(*nt));
		size_t nmask = ncap - 1;
		for (unsigned int i = 0; i < vs->cap; i++) {
			if (!vs->slots[i].e)
				continue;
			size_t nh = work_item_hash(vs->slots[i].e, vs->slots[i].ctx,
						   vs->slots[i].use_state) & nmask;
			while (nt[nh].e)
				nh = (nh + 1) & nmask;
			nt[nh] = vs->slots[i];
		}
		free(vs->slots);
		vs->slots = nt;
		vs->cap = ncap;
		mask = nmask;
		h = work_item_hash(e, ctx, use_state) & mask;
		while (vs->slots[h].e)
			h = (h + 1) & mask;
	}
	vs->slots[h] = (struct ts_work_item){ e, ctx, use_state };
	vs->nr++;
	return true;
}

static struct expression *get_compound_literal_init(struct expression *e)
{
	if (e && e->type == EXPR_PREOP && e->op == '*' && e->ts_is_lval_deref &&
	    e->unop && e->unop->type == EXPR_SYMBOL && e->unop->symbol &&
	    !e->unop->symbol->ident && !e->unop->symbol->string &&
	    e->unop->symbol->initializer)
		return e->unop->symbol->initializer;
	return NULL;
}

static bool is_logical_op(struct expression *e)
{
	return e && e->type == EXPR_LOGICAL &&
	       (e->op == SPECIAL_LOGICAL_AND || e->op == SPECIAL_LOGICAL_OR);
}

static bool expr_in_vec(struct expression **vec, unsigned int nr, struct expression *e)
{
	for (unsigned int i = 0; i < nr; i++) {
		if (vec[i] == e)
			return true;
	}
	return false;
}

static void expr_vec_add_uniq(struct expression ***vec, unsigned int *nr, struct expression *e)
{
	if (!e || expr_in_vec(*vec, *nr, e))
		return;
	*vec = ts_pow2_grow_buf(*vec, *nr, sizeof(**vec));
	(*vec)[(*nr)++] = e;
}

static unsigned int lookup_call_ctx(const struct ts_verifier *v, struct expression *call,
				    unsigned int fallback);

static struct expression *get_stmt_expr_last(struct expression *se)
{
	if (!se || se->type != EXPR_STATEMENT || !se->statement ||
	    se->statement->type != STMT_COMPOUND || !se->statement->stmts)
		return NULL;
	struct statement *last =
		ts_unwrap_labeled_stmt(last_ptr_list((struct ptr_list *)se->statement->stmts));
	if (last && last->type == STMT_EXPRESSION)
		return last->expression;
	return NULL;
}

static bool is_stmt_expr_last_stmt(const struct ts_cfg *cfg, struct statement *ps,
				   struct expression **se_out, struct statement **cs_out)
{
	struct statement *cur = ps;
	for (int lg = 0; lg < 16; lg++) {
		bool gp_is_stmt = false;
		void *gp = ts_cfg_get_parent(cfg, cur, &gp_is_stmt);
		if (!gp_is_stmt || !gp)
			return false;
		struct statement *gps = gp;
		if (gps->type == STMT_LABEL && gps->label_statement == cur) {
			cur = gps;
			continue;
		}
		if (gps->type == STMT_CASE && gps->case_statement == cur) {
			cur = gps;
			continue;
		}
		if (gps->type == STMT_COMPOUND && gps->stmts &&
		    last_ptr_list((struct ptr_list *)gps->stmts) == cur) {
			bool ggp_is_stmt = false;
			void *ggp = ts_cfg_get_parent(cfg, gps, &ggp_is_stmt);
			if (!ggp_is_stmt && ggp &&
			    ((struct expression *)ggp)->type == EXPR_STATEMENT) {
				if (se_out)
					*se_out = ggp;
				if (cs_out)
					*cs_out = gps;
				return true;
			}
		}
		return false;
	}
	return false;
}

static const struct ts_unmat_def_entry *find_unmat_def_const(const struct ts_val_state *s,
							     struct symbol *var)
{
	var = ts_canonical_sym(var);
	for (unsigned int i = 0; i < s->nr_unmat_defs; i++) {
		if (s->unmat_defs[i].var == var)
			return &s->unmat_defs[i];
	}
	return NULL;
}

static struct ts_unmat_def_entry *find_unmat_def(struct ts_val_state *s, struct symbol *var)
{
	var = ts_canonical_sym(var);
	for (unsigned int i = 0; i < s->nr_unmat_defs; i++) {
		if (s->unmat_defs[i].var == var)
			return &s->unmat_defs[i];
	}
	return NULL;
}

static void set_unmat_def(struct ts_val_state *s, struct symbol *var,
			  struct expression *def_expr, unsigned int def_ctx)
{
	var = ts_canonical_sym(var);
	struct ts_unmat_def_entry *ex = find_unmat_def(s, var);
	if (ex) {
		ex->def_expr = def_expr;
		ex->def_ctx = def_ctx;
		return;
	}
	s->unmat_defs = ts_pow2_grow_buf(s->unmat_defs, s->nr_unmat_defs, sizeof(*s->unmat_defs));
	s->unmat_defs[s->nr_unmat_defs].var = var;
	s->unmat_defs[s->nr_unmat_defs].def_expr = def_expr;
	s->unmat_defs[s->nr_unmat_defs].def_ctx = def_ctx;
	s->nr_unmat_defs++;
}

static void erase_unmat_def(struct ts_val_state *s, struct symbol *var)
{
	var = ts_canonical_sym(var);
	for (unsigned int i = 0; i < s->nr_unmat_defs; i++) {
		if (s->unmat_defs[i].var == var) {
			s->unmat_defs[i] = s->unmat_defs[--s->nr_unmat_defs];
			return;
		}
	}
}

static void set_sc_op(struct ts_val_state *s, struct expression *e, bool val)
{
	for (unsigned int i = 0; i < s->nr_sc_ops; i++) {
		if (s->sc_ops[i].expr == e) {
			s->sc_ops[i].val = val;
			return;
		}
	}
	s->sc_ops = ts_pow2_grow_buf(s->sc_ops, s->nr_sc_ops, sizeof(*s->sc_ops));
	s->sc_ops[s->nr_sc_ops].expr = e;
	s->sc_ops[s->nr_sc_ops].val = val;
	s->nr_sc_ops++;
}

static int find_sc_op(const struct ts_val_state *s, struct expression *e)
{
	for (unsigned int i = 0; i < s->nr_sc_ops; i++) {
		if (s->sc_ops[i].expr == e)
			return s->sc_ops[i].val ? 1 : 0;
	}
	return -1;
}

static const void *elem_key(const struct ts_cfg_elem *el)
{
	if (el->kind == TS_ELEM_DECL)
		return el->decl;
	if (el->kind == TS_ELEM_STMT)
		return el->stmt;
	if (el->kind == TS_ELEM_CLEANUP)
		return el;
	return el->expr;
}

static bool elem_is_unevaluated(const struct ts_cfg *cfg, const struct ts_cfg_elem *el)
{
	if (el->kind == TS_ELEM_CLEANUP)
		return el->decl && ts_cfg_is_unevaluated(cfg, el->decl);
	const void *k = elem_key(el);
	return k && ts_cfg_is_unevaluated(cfg, k);
}

/* ========================================================================
 * Exit Spec Collection (ts_add_trylock_exit_specs)
 * ======================================================================== */

bool ts_add_trylock_exit_specs(struct ts_analyzer *a, const struct ts_attr *attr,
			       struct symbol *fn_sym,
			       struct ts_trylock_exit_spec **specs_out, unsigned int *nr_specs_out,
			       struct ts_domain *ret_dom_out)
{
	struct symbol *fn_t = ts_get_callable_fn(fn_sym);
	struct symbol *ret_t = fn_t ? fn_t->ctype.base_type : NULL;
	struct ts_domain rdom;
	struct ts_range_set succ;

	if (!ret_t || !ts_trylock_attr_applies_to(attr, ret_t))
		return false;
	if (!ts_domain_for_scalar(ret_t, &rdom))
		return false;
	if (!ts_get_trylock_success_set(attr, &rdom, &succ))
		return false;

	*ret_dom_out = rdom;

	struct ts_cap_expr *caps = NULL;
	unsigned int ncaps = 0;
	ts_get_attr_caps(a, attr, NULL, fn_sym, &caps, &ncaps);

	enum ts_lock_kind lk = attr->is_shared ? TS_LK_SHARED : TS_LK_EXCLUSIVE;
	unsigned int before = *nr_specs_out;
	bool any_non_ignored = false;

	for (unsigned int i = 0; i < ncaps; i++) {
		if (ts_cap_should_ignore(&caps[i]))
			continue;
		any_non_ignored = true;
		bool merged = false;
		for (unsigned int j = 0; j < *nr_specs_out; j++) {
			if (ts_cap_equals(&(*specs_out)[j].cap, &caps[i]) &&
			    (*specs_out)[j].kind == lk) {
				struct ts_range_set u = ts_rs_union(&(*specs_out)[j].success_set, &succ);
				ts_rs_free(&(*specs_out)[j].success_set);
				(*specs_out)[j].success_set = u;
				merged = true;
				break;
			}
		}
		if (!merged) {
			*specs_out = ts_pow2_grow_buf(*specs_out, *nr_specs_out,
						      sizeof(**specs_out));
			(*specs_out)[*nr_specs_out].cap = caps[i];
			(*specs_out)[*nr_specs_out].kind = lk;
			(*specs_out)[*nr_specs_out].success_set = ts_rs_clone(&succ);
			(*specs_out)[*nr_specs_out].loc = attr->pos;
			(*nr_specs_out)++;
		}
	}

	ts_rs_free(&succ);
	free(caps);
	return (*nr_specs_out > before) || any_non_ignored;
}

/* ========================================================================
 * isDiscardedValue & Pure Exit Block Detection
 * ======================================================================== */

static bool is_discarded_value(struct ts_verifier *v, struct expression *e,
			       bool *reached_branch_cond)
{
	bool branch_modeled = true, switch_modeled = true, cmp_modeled = true;
	bool saw_logical_lhs_modeled = false;
	if (reached_branch_cond)
		*reached_branch_cond = false;

	const void *child = e;
	for (int guard = 0; guard < 128; guard++) {
		bool p_is_stmt = false;
		void *p = ts_cfg_get_parent(v->cfg, child, &p_is_stmt);
		if (!p)
			goto discarded;

		if (p_is_stmt) {
			struct statement *ps = p;
			switch (ps->type) {
			case STMT_RETURN:
				return false;
			case STMT_DECLARATION: {
				struct symbol *d;
				FOR_EACH_PTR(ps->declaration, d) {
					if (d && d->initializer == child) {
						if (ts_is_trackable_local_var(d, v->escaped,
									      v->nr_escaped))
							return false;
						goto discarded;
					}
				} END_FOR_EACH_PTR(d);
				goto discarded;
			}
			case STMT_IF:
				if (child != ps->if_conditional)
					goto discarded;
				if (reached_branch_cond && branch_modeled)
					*reached_branch_cond = true;
				if (!branch_modeled && saw_logical_lhs_modeled)
					goto discarded;
				return !branch_modeled;
			case STMT_ITERATOR: {
				struct symbol *d;
				FOR_EACH_PTR(ps->iterator_syms, d) {
					if (d && d->initializer == child) {
						if (ts_is_trackable_local_var(d, v->escaped,
									      v->nr_escaped))
							return false;
						goto discarded;
					}
				} END_FOR_EACH_PTR(d);
				if (child == ps->iterator_pre_condition ||
				    child == ps->iterator_post_condition) {
					if (reached_branch_cond && branch_modeled)
						*reached_branch_cond = true;
					if (!branch_modeled && saw_logical_lhs_modeled)
						goto discarded;
					return !branch_modeled;
				}
				goto discarded;
			}
			case STMT_SWITCH:
				if (child != ps->switch_expression)
					goto discarded;
				if (reached_branch_cond && switch_modeled)
					*reached_branch_cond = true;
				if (!switch_modeled && saw_logical_lhs_modeled)
					goto discarded;
				return !switch_modeled;
			case STMT_EXPRESSION: {
				struct expression *se = NULL;
				struct statement *cs = NULL;
				if (is_stmt_expr_last_stmt(v->cfg, ps, &se, &cs)) {
					if ((ptr_list_size((struct ptr_list *)cs->stmts) > 1 ||
					     last_ptr_list((struct ptr_list *)cs->stmts) != ps) &&
					    !ts_extract_pure_stmt_expr(se)) {
						switch_modeled = false;
						cmp_modeled = false;
					}
					child = se;
					continue;
				}
				goto discarded;
			}
			default:
				goto discarded;
			}
		}

		struct expression *pe = p;
		if (pe->type == EXPR_PREOP && pe->op == '(') {
			child = pe;
			continue;
		}
		if (pe->type == EXPR_CAST || pe->type == EXPR_FORCE_CAST ||
		    pe->type == EXPR_IMPLIED_CAST) {
			if (child != pe->cast_expression)
				goto discarded;
			if (unwrap_node(pe->ctype) == &void_ctype)
				goto discarded;
			if (ts_is_value_preserving_cast(pe)) {
				/* preserves all */
			} else if (ts_is_bijective_reinterpret_cast(pe)) {
				cmp_modeled = false;
			} else if (is_bool_sym(pe->ctype)) {
				switch_modeled = false;
				cmp_modeled = false;
			} else {
				branch_modeled = switch_modeled = cmp_modeled = false;
			}
		} else if (pe->type == EXPR_COMMA) {
			if (child == pe->left)
				goto discarded;
			branch_modeled = switch_modeled = cmp_modeled = false;
		} else if (pe->type == EXPR_ASSIGNMENT) {
			if (pe->op != '=' || child != pe->right)
				goto discarded;
			struct symbol *lhs_sym = NULL;
			if (ts_unwrap_direct_lval_sym(pe->left, &lhs_sym) &&
			    ts_is_trackable_local_var(lhs_sym, v->escaped, v->nr_escaped))
				return false;
			if (ts_refers_to_bitfield(pe->left, NULL))
				branch_modeled = switch_modeled = cmp_modeled = false;
			else
				switch_modeled = false;
		} else if (pe->type == EXPR_COMPARE) {
			struct expression *other = (child == pe->left) ? pe->right : pe->left;
			struct ts_int iv;
			bool other_const = ts_eval_runtime_const(other, &iv) ||
					   ts_is_null_pointer_const_expr(other);
			bool is_rel = (pe->op != SPECIAL_EQUAL && pe->op != SPECIAL_NOTEQUAL);
			if (!other_const || (is_rel && !cmp_modeled)) {
				branch_modeled = switch_modeled = cmp_modeled = false;
			} else {
				switch_modeled = false;
				cmp_modeled = false;
			}
		} else if (is_logical_op(pe)) {
			if (child == pe->left && branch_modeled)
				saw_logical_lhs_modeled = true;
			switch_modeled = false;
			cmp_modeled = false;
		} else if (pe->type == EXPR_PREOP && pe->op == '!') {
			switch_modeled = false;
			cmp_modeled = false;
		} else if (pe->type == EXPR_CONDITIONAL || pe->type == EXPR_SELECT) {
			if (child == pe->conditional && unwrap_node(pe->ctype) == &void_ctype) {
				if (reached_branch_cond && branch_modeled)
					*reached_branch_cond = true;
				if (!branch_modeled && saw_logical_lhs_modeled)
					goto discarded;
				return !branch_modeled;
			}
			bool cond_modeled = false;
			if (!pe->cond_true) {
				bool fv = false;
				cond_modeled = (child == pe->conditional) &&
					       ts_static_bool_value(pe->cond_false, &fv) && !fv;
			} else {
				bool tv = false, fv = false;
				cond_modeled = (child == pe->conditional) &&
					       ts_static_bool_value(pe->cond_true, &tv) &&
					       ts_static_bool_value(pe->cond_false, &fv) &&
					       tv != fv;
			}
			if (!cond_modeled) {
				branch_modeled = switch_modeled = cmp_modeled = false;
			} else {
				switch_modeled = false;
				cmp_modeled = false;
			}
		} else if (pe->type == EXPR_CALL) {
			if (ts_is_builtin_expect_call(pe)) {
				if (!pe->args || first_expression(pe->args) != child)
					goto discarded;
			} else if (!(child != pe->fn && ts_lookup_trivial_inline_body(pe) != NULL)) {
				branch_modeled = switch_modeled = cmp_modeled = false;
			}
		} else {
			branch_modeled = switch_modeled = cmp_modeled = false;
		}
		child = pe;
	}
discarded:
	if (saw_logical_lhs_modeled) {
		if (reached_branch_cond)
			*reached_branch_cond = true;
		return false;
	}
	return true;
}

static bool check_callee_disjoint(struct ts_verifier *v, struct symbol *callee,
				  struct expression *exp, struct ts_sexpr *self_se,
				  unsigned int lookup_ctx)
{
	struct ts_analyzer *a = v->a;
	if (!callee)
		return false;

	bool saved_use = a->use_var_lookup;
	unsigned int saved_ctx = a->lookup_ctx;
	unsigned int *saved_ptr = a->lookup_ctx_ptr;
	a->use_var_lookup = true;
	a->lookup_ctx = lookup_ctx;
	a->lookup_ctx_ptr = NULL;

	bool ok = true;
	for (struct ts_attr *at = ts_get_decl_attrs(callee); at && ok; at = at->next) {
		switch (at->kind) {
		case TS_ATTR_ACQUIRE_CAPABILITY:
		case TS_ATTR_ACQUIRE_SHARED_CAPABILITY:
		case TS_ATTR_TRY_ACQUIRE_CAPABILITY:
		case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY:
		case TS_ATTR_TRY_ACQUIRE_CAPABILITY_RANGE:
		case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE:
		case TS_ATTR_ASSERT_CAPABILITY:
		case TS_ATTR_ASSERT_SHARED_CAPABILITY:
		case TS_ATTR_LOCKS_EXCLUDED:
			ok = false;
			break;
		case TS_ATTR_RELEASE_CAPABILITY:
		case TS_ATTR_RELEASE_SHARED_CAPABILITY:
		case TS_ATTR_RELEASE_GENERIC_CAPABILITY:
		case TS_ATTR_REQUIRES_CAPABILITY:
		case TS_ATTR_REQUIRES_SHARED_CAPABILITY: {
			if (!at->args) {
				ok = false;
				break;
			}
			struct expression *arg;
			FOR_EACH_PTR(at->args, arg) {
				struct ts_cap_expr cp =
					ts_translate_attr_expr_self(a, arg, callee, exp, self_se);
				if (ts_cap_is_invalid(&cp)) {
					ok = false;
					break;
				}
				if (ts_cap_should_ignore(&cp))
					continue;
				if (ts_cap_is_universal(&cp) || cp.neg) {
					ok = false;
					break;
				}
				for (unsigned int i = 0; i < v->nr_exit_caps; i++) {
					struct ts_cap_expr ec_pos = v->exit_caps[i];
					ec_pos.neg = false;
					if (ts_cap_is_universal(&v->exit_caps[i]) ||
					    ts_cap_matches(&ec_pos, &cp)) {
						ok = false;
						break;
					}
				}
				if (!ok)
					break;
			} END_FOR_EACH_PTR(arg);
			break;
		}
		default:
			break;
		}
	}

	a->use_var_lookup = saved_use;
	a->lookup_ctx = saved_ctx;
	a->lookup_ctx_ptr = saved_ptr;
	return ok;
}

static struct symbol *cleanup_callee_of(struct expression *cl_expr)
{
	if (!cl_expr)
		return NULL;
	if (cl_expr->type == EXPR_CALL)
		return ts_get_call_decl(cl_expr);
	while (cl_expr) {
		if (cl_expr->type == EXPR_PREOP && cl_expr->op == '(') {
			cl_expr = cl_expr->unop;
			continue;
		}
		if ((cl_expr->ts_is_fn_decay || cl_expr->ts_is_addrof) && expr_ts_orig_base(cl_expr)) {
			cl_expr = expr_ts_orig_base(cl_expr);
			continue;
		}
		break;
	}
	if (!cl_expr)
		return NULL;
	if (cl_expr->type == EXPR_SYMBOL)
		return cl_expr->symbol;
	if (cl_expr->type == EXPR_PREOP && cl_expr->op == '*' && cl_expr->ts_is_lval_deref &&
	    cl_expr->unop && cl_expr->unop->type == EXPR_SYMBOL)
		return cl_expr->unop->symbol;
	return NULL;
}

static bool is_pure_exit_block(struct ts_verifier *v, const struct ts_cfg_block *b)
{
	struct ts_analyzer *a = v->a;
	unsigned int upd_idx = a->vmap.block_entry_upd[b->id];
	unsigned int stmt_ctx = a->vmap.block_entry_ctx[b->id];

	for (unsigned int ei = 0; ei < b->nr_elems; ei++) {
		const struct ts_cfg_elem *el = &b->elems[ei];
		const void *k = elem_key(el);
		if (elem_is_unevaluated(v->cfg, el))
			continue;

		if (el->kind == TS_ELEM_CLEANUP) {
			struct symbol *callee = cleanup_callee_of(el->expr);
			if (callee && ts_has_call_effects(callee)) {
				struct expression *ce = (el->expr && el->expr->type == EXPR_CALL)
								? el->expr : NULL;
				struct ts_sexpr *self_se = ce ? NULL : ts_translate_var_sexpr(a, el->decl);
				if (!check_callee_disjoint(v, callee, ce, self_se, stmt_ctx))
					return false;
			}
			stmt_ctx = ts_vmap_next_ctx(a, b->id, &upd_idx, k, stmt_ctx);
			continue;
		}

		if (el->kind == TS_ELEM_EXPR && el->expr && el->expr->type == EXPR_CALL) {
			if (!ts_is_builtin_expect_call(el->expr)) {
				struct symbol *callee = ts_get_call_decl(el->expr);
				if (callee && ts_has_call_effects(callee)) {
					if (!check_callee_disjoint(v, callee, el->expr, NULL, stmt_ctx))
						return false;
				}
			}
		}
		stmt_ctx = ts_vmap_next_ctx(a, b->id, &upd_idx, k, stmt_ctx);
	}
	return true;
}

static void mark_value_logical_ops_rec(struct ts_verifier *v, struct expression *e, int depth)
{
	if (!e || depth > 128)
		return;
	struct expression *u = ts_strip_noop_wrappers(e);
	if (is_logical_op(u))
		expr_vec_add_uniq(&v->value_logical_ops, &v->nr_value_logical_ops, u);
	struct expression *cl_init = get_compound_literal_init(e);
	if (cl_init) {
		mark_value_logical_ops_rec(v, cl_init, depth + 1);
		return;
	}
	if (e->type == EXPR_VALUE) {
		if (expr_ts_orig_base(e))
			mark_value_logical_ops_rec(v, expr_ts_orig_base(e), depth + 1);
		if (expr_ts_orig_index(e))
			mark_value_logical_ops_rec(v, expr_ts_orig_index(e), depth + 1);
		return;
	}
	if ((e->ts_is_member_deref || e->ts_is_addrof ||
	     e->ts_is_array_decay || e->ts_is_fn_decay) &&
	    expr_ts_orig_base(e)) {
		mark_value_logical_ops_rec(v, expr_ts_orig_base(e), depth + 1);
		return;
	}
	switch (e->type) {
	case EXPR_PREOP:
	case EXPR_POSTOP:
		mark_value_logical_ops_rec(v, e->unop, depth + 1);
		break;
	case EXPR_BINOP:
	case EXPR_ASSIGNMENT:
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
	case EXPR_COMMA:
		mark_value_logical_ops_rec(v, e->left, depth + 1);
		mark_value_logical_ops_rec(v, e->right, depth + 1);
		break;
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		mark_value_logical_ops_rec(v, e->cast_expression, depth + 1);
		break;
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		mark_value_logical_ops_rec(v, e->conditional, depth + 1);
		if (e->cond_true)
			mark_value_logical_ops_rec(v, e->cond_true, depth + 1);
		mark_value_logical_ops_rec(v, e->cond_false, depth + 1);
		break;
	case EXPR_CALL: {
		mark_value_logical_ops_rec(v, e->fn, depth + 1);
		struct expression *arg;
		FOR_EACH_PTR(e->args, arg) {
			mark_value_logical_ops_rec(v, arg, depth + 1);
		} END_FOR_EACH_PTR(arg);
		break;
	}
	case EXPR_STATEMENT: {
		struct expression *last = get_stmt_expr_last(e);
		if (last)
			mark_value_logical_ops_rec(v, last, depth + 1);
		break;
	}
	case EXPR_SLICE:
		mark_value_logical_ops_rec(v, e->base, depth + 1);
		break;
	case EXPR_INITIALIZER: {
		struct expression *sub;
		FOR_EACH_PTR(e->expr_list, sub) {
			mark_value_logical_ops_rec(v, sub, depth + 1);
		} END_FOR_EACH_PTR(sub);
		break;
	}
	case EXPR_POS:
		mark_value_logical_ops_rec(v, e->init_expr, depth + 1);
		break;
	case EXPR_IDENTIFIER:
		mark_value_logical_ops_rec(v, e->ident_expression, depth + 1);
		break;
	case EXPR_INDEX:
		mark_value_logical_ops_rec(v, e->idx_expression, depth + 1);
		break;
	default:
		break;
	}
}

/* ========================================================================
 * FactSet Equivalence & Quiet Intersection
 * ======================================================================== */

static bool fact_sets_equiv(const struct ts_analyzer *a,
			    const struct ts_fact_set *fs1, const struct ts_fact_set *fs2)
{
	if (fs1->nr != fs2->nr)
		return false;
	for (unsigned int i = 0; i < fs1->nr; i++) {
		const struct ts_fact *fa = &a->facts[fs1->ids[i]];
		int j = ts_fset_find(a, fs2, &fa->cap);
		if (j < 0)
			return false;
		const struct ts_fact *fb = &a->facts[fs2->ids[j]];
		if (fa->kind != fb->kind || fa->cap.neg != fb->cap.neg ||
		    fa->asserted != fb->asserted || fa->depth != fb->depth)
			return false;
	}
	return true;
}

static void intersect_fsets_quietly(struct ts_analyzer *a, struct ts_fact_set *acc,
				    const struct ts_fact_set *other)
{
	struct ts_fact_set orig = ts_fset_clone(acc);
	for (unsigned int i = 0; i < orig.nr; i++) {
		const struct ts_fact *fa = &a->facts[orig.ids[i]];
		int j = ts_fset_find(a, other, &fa->cap);
		if (j < 0 || fa->cap.neg != a->facts[other->ids[j]].cap.neg) {
			ts_fset_remove(a, acc, &fa->cap);
			continue;
		}
		int ai = ts_fset_find(a, acc, &fa->cap);
		if (ai < 0)
			continue;
		const struct ts_fact *fb = &a->facts[other->ids[j]];
		bool take_b = (fa->depth != fb->depth)
				      ? (fb->depth < fa->depth)
				      : ((fa->kind != fb->kind) ? (fb->kind == TS_LK_SHARED)
								: (fa->asserted && !fb->asserted));
		if (take_b)
			acc->ids[ai] = other->ids[j];
	}
	ts_fset_free(&orig);
}

static void intersect_expected_sets(struct ts_analyzer *a, struct ts_fact_set *acc,
				    const struct ts_fact_set *other)
{
	struct ts_fact_set orig = ts_fset_clone(acc);
	for (unsigned int i = 0; i < orig.nr; i++) {
		const struct ts_fact *fa = &a->facts[orig.ids[i]];
		int j = ts_fset_find(a, other, &fa->cap);
		if (j < 0 || fa->cap.neg != a->facts[other->ids[j]].cap.neg) {
			ts_fset_remove(a, acc, &fa->cap);
			continue;
		}
		const struct ts_fact *fb = &a->facts[other->ids[j]];
		if (fa->kind == TS_LK_EXCLUSIVE && fb->kind == TS_LK_SHARED) {
			int ai = ts_fset_find(a, acc, &fa->cap);
			if (ai >= 0)
				acc->ids[ai] = other->ids[j];
		}
	}
	ts_fset_free(&orig);
}

static void add_lock_to_expected(struct ts_analyzer *a, struct ts_fact_set *set,
				 struct ts_cap_expr cap, enum ts_lock_kind lk,
				 struct position loc)
{
	if (ts_cap_should_ignore(&cap))
		return;
	int idx = ts_fset_find(a, set, &cap);
	if (idx >= 0) {
		const struct ts_fact *ex = &a->facts[set->ids[idx]];
		if (ex->cap.reentrant && ex->kind == lk) {
			unsigned int nid = ts_fact_create(a, ex->cap, ex->kind, ex->loc,
							  ex->source, ex->depth + 1);
			ts_fset_replace(set, idx, nid);
			return;
		}
		if (ex->kind == TS_LK_SHARED && lk == TS_LK_EXCLUSIVE) {
			unsigned int nid = ts_fact_create(a, cap, TS_LK_EXCLUSIVE, loc,
							  TS_FS_ACQUIRED, 0);
			ts_fset_replace(set, idx, nid);
		}
		return;
	}
	struct ts_cap_expr neg_c = ts_cap_negate(cap);
	ts_fset_remove(a, set, &neg_c);
	unsigned int fid = ts_fact_create(a, cap, lk, loc, TS_FS_ACQUIRED, 0);
	ts_fset_add_id(set, fid);
}

/* ========================================================================
 * Bundle Management (MaxBundlesPerBlock = 64, collapse & overflow)
 * ======================================================================== */

static void bundle_free(struct ts_edge_bundle *b)
{
	ts_fset_free(&b->lockset);
	ts_val_state_free(&b->val_state);
}

static void bundle_list_free(struct ts_bundle_list *bl)
{
	for (unsigned int i = 0; i < bl->nr; i++)
		bundle_free(&bl->items[i]);
	free(bl->items);
	bl->items = NULL;
	bl->nr = 0;
	bl->cap = 0;
}

static bool same_unmat_defs(const struct ts_val_state *a, const struct ts_val_state *b)
{
	if (a->nr_unmat_defs != b->nr_unmat_defs)
		return false;
	for (unsigned int i = 0; i < a->nr_unmat_defs; i++) {
		bool found = false;
		for (unsigned int j = 0; j < b->nr_unmat_defs; j++) {
			if (b->unmat_defs[j].var == a->unmat_defs[i].var &&
			    b->unmat_defs[j].def_expr == a->unmat_defs[i].def_expr) {
				found = true;
				break;
			}
		}
		if (!found)
			return false;
	}
	return true;
}

static bool same_overwritten_defs(const struct ts_val_state *a, const struct ts_val_state *b)
{
	if (a->nr_overwritten_defs != b->nr_overwritten_defs)
		return false;
	for (unsigned int i = 0; i < a->nr_overwritten_defs; i++) {
		bool found = false;
		for (unsigned int j = 0; j < b->nr_overwritten_defs; j++) {
			if (b->overwritten_defs[j].def_expr == a->overwritten_defs[i].def_expr &&
			    b->overwritten_defs[j].from_earlier_iter ==
				    a->overwritten_defs[i].from_earlier_iter) {
				found = true;
				break;
			}
		}
		if (!found)
			return false;
	}
	return true;
}

static bool same_discarded(const struct ts_val_state *a, const struct ts_val_state *b)
{
	if (a->nr_discarded_calls != b->nr_discarded_calls)
		return false;
	for (unsigned int i = 0; i < a->nr_discarded_calls; i++) {
		if (!expr_in_vec(b->discarded_calls, b->nr_discarded_calls, a->discarded_calls[i]))
			return false;
	}
	return true;
}

static bool same_acq_keys(const struct ts_acquired_key *a, unsigned int na,
			  const struct ts_acquired_key *b, unsigned int nb)
{
	if (na != nb)
		return false;
	for (unsigned int i = 0; i < na; i++) {
		bool found = false;
		for (unsigned int j = 0; j < nb; j++) {
			if (b[j].call == a[i].call && b[j].attr == a[i].attr) {
				found = true;
				break;
			}
		}
		if (!found)
			return false;
	}
	return true;
}

static bool same_cons_keys(const struct ts_consumed_key *a, unsigned int na,
			   const struct ts_consumed_key *b, unsigned int nb)
{
	if (na != nb)
		return false;
	for (unsigned int i = 0; i < na; i++) {
		bool found = false;
		for (unsigned int j = 0; j < nb; j++) {
			if (b[j].call == a[i].call && b[j].attr == a[i].attr &&
			    b[j].cap_idx == a[i].cap_idx) {
				found = true;
				break;
			}
		}
		if (!found)
			return false;
	}
	return true;
}

static bool same_sc_ops(const struct ts_val_state *a, const struct ts_val_state *b)
{
	if (a->nr_sc_ops != b->nr_sc_ops)
		return false;
	for (unsigned int i = 0; i < a->nr_sc_ops; i++) {
		if (find_sc_op(b, a->sc_ops[i].expr) != (a->sc_ops[i].val ? 1 : 0))
			return false;
	}
	return true;
}

struct ts_unmat_cap_spec {
	struct ts_cap_expr cap;
	enum ts_lock_kind kind;
	struct ts_range_set succ;
};

static bool expr_has_nested_trylock_or_unmat(const struct ts_cfg *cfg,
					     const struct ts_val_state *st,
					     struct expression *e, int depth)
{
	if (!e || ts_cfg_is_unevaluated(cfg, e))
		return false;
	if (depth > 64)
		return true;
	e = ts_strip_noop_wrappers(e);
	if (!e || ts_cfg_is_unevaluated(cfg, e))
		return false;
	struct expression *cl_init = get_compound_literal_init(e);
	if (cl_init)
		return expr_has_nested_trylock_or_unmat(cfg, st, cl_init, depth + 1);
	struct symbol *sym = NULL;
	if (ts_unwrap_direct_lval_sym(e, &sym)) {
		struct symbol *canon = ts_canonical_sym(sym);
		if (canon && find_unmat_def_const(st, canon))
			return true;
		return false;
	}
	if (e->type == EXPR_CALL) {
		if (ts_is_unevaluated_builtin_call(e))
			return false;
		if (ts_get_trylock_callee(e))
			return true;
		if (expr_has_nested_trylock_or_unmat(cfg, st, e->fn, depth + 1))
			return true;
		struct expression *arg;
		FOR_EACH_PTR(e->args, arg) {
			if (expr_has_nested_trylock_or_unmat(cfg, st, arg, depth + 1))
				return true;
		} END_FOR_EACH_PTR(arg);
		return false;
	}
	if (e->type == EXPR_STATEMENT)
		return expr_has_nested_trylock_or_unmat(cfg, st, get_stmt_expr_last(e), depth + 1);
	if (e->type == EXPR_VALUE)
		return (expr_ts_orig_base(e) &&
			expr_has_nested_trylock_or_unmat(cfg, st, expr_ts_orig_base(e),
							 depth + 1)) ||
		       (expr_ts_orig_index(e) &&
			expr_has_nested_trylock_or_unmat(cfg, st, expr_ts_orig_index(e),
							 depth + 1));
	if ((e->ts_is_member_deref || e->ts_is_addrof ||
	     e->ts_is_array_decay || e->ts_is_fn_decay) &&
	    expr_ts_orig_base(e))
		return expr_has_nested_trylock_or_unmat(cfg, st, expr_ts_orig_base(e),
							depth + 1);
	switch (e->type) {
	case EXPR_PREOP:
	case EXPR_POSTOP:
		return expr_has_nested_trylock_or_unmat(cfg, st, e->unop, depth + 1);
	case EXPR_BINOP:
	case EXPR_ASSIGNMENT:
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
	case EXPR_COMMA:
		return expr_has_nested_trylock_or_unmat(cfg, st, e->left, depth + 1) ||
		       expr_has_nested_trylock_or_unmat(cfg, st, e->right, depth + 1);
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		return expr_has_nested_trylock_or_unmat(cfg, st, e->cast_expression, depth + 1);
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		return expr_has_nested_trylock_or_unmat(cfg, st, e->conditional, depth + 1) ||
		       (e->cond_true &&
			expr_has_nested_trylock_or_unmat(cfg, st, e->cond_true, depth + 1)) ||
		       expr_has_nested_trylock_or_unmat(cfg, st, e->cond_false, depth + 1);
	case EXPR_SLICE:
		return expr_has_nested_trylock_or_unmat(cfg, st, e->base, depth + 1);
	case EXPR_INITIALIZER: {
		struct expression *sub;
		FOR_EACH_PTR(e->expr_list, sub) {
			if (expr_has_nested_trylock_or_unmat(cfg, st, sub, depth + 1))
				return true;
		} END_FOR_EACH_PTR(sub);
		return false;
	}
	case EXPR_POS:
		return expr_has_nested_trylock_or_unmat(cfg, st, e->init_expr, depth + 1);
	case EXPR_IDENTIFIER:
		return expr_has_nested_trylock_or_unmat(cfg, st, e->ident_expression, depth + 1);
	case EXPR_INDEX:
		return expr_has_nested_trylock_or_unmat(cfg, st, e->idx_expression, depth + 1);
	default:
		return false;
	}
}

static struct expression *unwrap_simple_trylock_call(struct expression *e)
{
	for (int guard = 0; guard < 32 && e; guard++) {
		e = ts_strip_noop_wrappers(e);
		if (!e)
			return NULL;
		if (e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
		    e->type == EXPR_IMPLIED_CAST) {
			if (!ts_is_value_preserving_cast(e))
				return NULL;
			e = e->cast_expression;
			continue;
		}
		if (e->type == EXPR_CALL && ts_get_trylock_callee(e))
			return e;
		return NULL;
	}
	return NULL;
}

static bool call_expr_range_disjoint_all_attrs(const struct ts_val_state *st,
					       struct expression *call,
					       struct expression *dkey)
{
	struct symbol *callee = ts_get_trylock_callee(call);
	if (!callee)
		return false;
	const struct ts_range_set *er = ts_val_state_find_expr_const(st, call);
	bool from_dkey = false;
	if (!er && dkey && dkey != call) {
		er = ts_val_state_find_expr_const(st, dkey);
		from_dkey = true;
	}
	if (!er)
		return false;
	struct ts_domain cdom;
	if (!ts_domain_for_scalar(call->ctype, &cdom))
		return false;
	if (from_dkey) {
		struct ts_domain ddom;
		if (!dkey->ctype || !ts_domain_for_scalar(dkey->ctype, &ddom) ||
		    ts_int_cmp(ddom.lo, cdom.lo) > 0 ||
		    ts_int_cmp(ddom.hi, cdom.hi) < 0)
			return false;
	}
	struct ts_range_set proj = ts_rs_reproject(er, &cdom);
	bool any = false, disjoint = true;
	for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
		if (!ts_is_trylock_attr(at) || !ts_trylock_attr_applies_to(at, call->ctype))
			continue;
		any = true;
		struct ts_range_set succ;
		if (!ts_get_trylock_success_set(at, &cdom, &succ)) {
			disjoint = false;
			break;
		}
		if (ts_rs_intersects_set(&proj, &succ)) {
			ts_rs_free(&succ);
			disjoint = false;
			break;
		}
		ts_rs_free(&succ);
	}
	ts_rs_free(&proj);
	return any && disjoint;
}

static bool call_is_failed_trylock(const struct ts_val_state *st, struct expression *call,
				   struct expression *def_expr)
{
	for (unsigned int i = 0; i < st->nr_acquired_attrs; i++) {
		if (st->acquired_attrs[i].call == call)
			return false;
	}
	return call_expr_range_disjoint_all_attrs(st, call, ts_strip_noop_wrappers(def_expr));
}

static bool val_state_has_call_state(const struct ts_val_state *st, struct expression *call,
				     struct expression *def_expr)
{
	struct expression *dkey = ts_strip_noop_wrappers(def_expr);
	for (unsigned int i = 0; i < st->nr_acquired_attrs; i++) {
		if (st->acquired_attrs[i].call == call)
			return true;
	}
	for (unsigned int i = 0; i < st->nr_consumed_attrs; i++) {
		if (st->consumed_attrs[i].call == call)
			return true;
	}
	bool has_er = false;
	for (unsigned int i = 0; i < st->nr_expr_ranges; i++) {
		if (st->expr_ranges[i].expr == call || st->expr_ranges[i].expr == dkey) {
			has_er = true;
			break;
		}
	}
	if (has_er && !call_expr_range_disjoint_all_attrs(st, call, dkey))
		return true;
	return false;
}

static bool collect_trylock_call_specs(struct ts_analyzer *a, struct expression *call,
				       unsigned int ctx, const struct ts_domain *dom,
				       struct ts_unmat_cap_spec **out, unsigned int *nr_out)
{
	struct symbol *callee = ts_get_trylock_callee(call);
	if (!callee)
		return false;

	bool su = a->use_var_lookup;
	unsigned int sc = a->lookup_ctx;
	unsigned int *sp = a->lookup_ctx_ptr;
	a->use_var_lookup = true;
	a->lookup_ctx = ctx;
	a->lookup_ctx_ptr = NULL;

	bool ok = true;
	for (struct ts_attr *at = ts_get_decl_attrs(callee); at && ok; at = at->next) {
		if (!ts_is_trylock_attr(at) || !ts_trylock_attr_applies_to(at, call->ctype))
			continue;
		struct ts_range_set succ;
		if (!ts_get_combined_trylock_success_set(a, at, call, callee, dom, true, &succ)) {
			ok = false;
			break;
		}
		struct ts_cap_expr *caps = NULL;
		unsigned int ncaps = 0;
		ts_get_attr_caps(a, at, call, callee, &caps, &ncaps);
		enum ts_lock_kind lk = at->is_shared ? TS_LK_SHARED : TS_LK_EXCLUSIVE;
		for (unsigned int k = 0; k < ncaps; k++) {
			if (ts_cap_is_invalid(&caps[k])) {
				ok = false;
				break;
			}
			if (ts_cap_should_ignore(&caps[k]))
				continue;
			bool merged = false;
			for (unsigned int j = 0; j < *nr_out; j++) {
				if (ts_cap_equals(&(*out)[j].cap, &caps[k]) &&
				    (*out)[j].kind == lk) {
					struct ts_range_set u = ts_rs_union(&(*out)[j].succ, &succ);
					ts_rs_free(&(*out)[j].succ);
					(*out)[j].succ = u;
					merged = true;
					break;
				}
			}
			if (!merged) {
				*out = ts_pow2_grow_buf(*out, *nr_out, sizeof(**out));
				(*out)[*nr_out].cap = caps[k];
				(*out)[*nr_out].kind = lk;
				(*out)[*nr_out].succ = ts_rs_clone(&succ);
				(*nr_out)++;
			}
		}
		free(caps);
		ts_rs_free(&succ);
	}

	a->use_var_lookup = su;
	a->lookup_ctx = sc;
	a->lookup_ctx_ptr = sp;

	if (!ok || *nr_out == 0) {
		for (unsigned int i = 0; i < *nr_out; i++)
			ts_rs_free(&(*out)[i].succ);
		free(*out);
		*out = NULL;
		*nr_out = 0;
		return false;
	}
	return true;
}

static bool call_all_trylock_attrs_materialized(const struct ts_val_state *st,
						struct expression *call)
{
	struct symbol *callee = ts_get_trylock_callee(call);
	bool any = false;
	if (!callee)
		return false;
	for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
		if (!ts_is_trylock_attr(at) || !ts_trylock_attr_applies_to(at, call->ctype))
			continue;
		any = true;
		if (!ts_val_state_has_acquired(st, call, at) &&
		    !ts_val_state_has_consumed(st, call, at))
			return false;
	}
	return any;
}

static bool call_all_trylock_attrs_consumed(const struct ts_val_state *st,
					    struct expression *call)
{
	struct symbol *callee = ts_get_trylock_callee(call);
	bool any = false;
	if (!callee)
		return false;
	for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
		if (!ts_is_trylock_attr(at) || !ts_trylock_attr_applies_to(at, call->ctype))
			continue;
		any = true;
		if (ts_val_state_has_acquired(st, call, at) ||
		    !ts_val_state_has_consumed(st, call, at))
			return false;
	}
	return any;
}

static bool call_is_failed_or_consumed(const struct ts_val_state *st, struct expression *call,
				       struct expression *def_expr)
{
	return call_is_failed_trylock(st, call, def_expr) ||
	       call_all_trylock_attrs_consumed(st, call);
}

static bool compatible_unmat_def_entry(struct ts_verifier *v,
				       const struct ts_val_state *sa,
				       const struct ts_unmat_def_entry *da,
				       const struct ts_val_state *sb,
				       const struct ts_unmat_def_entry *db)
{
	if (da->var != db->var)
		return false;
	if (da->def_expr == db->def_expr)
		return true;

	struct expression *ca = unwrap_simple_trylock_call(da->def_expr);
	struct expression *cb = unwrap_simple_trylock_call(db->def_expr);
	if (!ca || !cb)
		return false;

	struct ts_domain dom_a, dom_b;
	if (!ts_domain_for_scalar(ca->ctype, &dom_a) ||
	    !ts_domain_for_scalar(cb->ctype, &dom_b) ||
	    !ts_domain_eq(&dom_a, &dom_b))
		return false;

	if (expr_has_nested_trylock_or_unmat(v->cfg, sa, ca->fn, 0) ||
	    expr_has_nested_trylock_or_unmat(v->cfg, sb, cb->fn, 0))
		return false;
	struct expression *arg;
	FOR_EACH_PTR(ca->args, arg) {
		if (expr_has_nested_trylock_or_unmat(v->cfg, sa, arg, 0))
			return false;
	} END_FOR_EACH_PTR(arg);
	FOR_EACH_PTR(cb->args, arg) {
		if (expr_has_nested_trylock_or_unmat(v->cfg, sb, arg, 0))
			return false;
	} END_FOR_EACH_PTR(arg);

	if ((call_all_trylock_attrs_materialized(sa, ca) &&
	     call_all_trylock_attrs_materialized(sb, cb)) ||
	    (call_is_failed_or_consumed(sa, ca, da->def_expr) &&
	     call_is_failed_or_consumed(sb, cb, db->def_expr)))
		return true;

	if (val_state_has_call_state(sa, ca, da->def_expr) ||
	    val_state_has_call_state(sb, cb, db->def_expr))
		return false;

	struct ts_unmat_cap_spec *specs_a = NULL, *specs_b = NULL;
	unsigned int na = 0, nb = 0;
	bool ok = collect_trylock_call_specs(v->a, ca, lookup_call_ctx(v, ca, da->def_ctx),
					     &dom_a, &specs_a, &na) &&
		  collect_trylock_call_specs(v->a, cb, lookup_call_ctx(v, cb, db->def_ctx),
					     &dom_b, &specs_b, &nb) &&
		  na == nb;
	if (ok) {
		for (unsigned int i = 0; i < na; i++) {
			bool matched = false;
			for (unsigned int j = 0; j < nb; j++) {
				if (specs_a[i].kind == specs_b[j].kind &&
				    ts_cap_equals(&specs_a[i].cap, &specs_b[j].cap) &&
				    ts_rs_eq(&specs_a[i].succ, &specs_b[j].succ)) {
					matched = true;
					break;
				}
			}
			if (!matched) {
				ok = false;
				break;
			}
		}
	}
	for (unsigned int i = 0; i < na; i++)
		ts_rs_free(&specs_a[i].succ);
	for (unsigned int i = 0; i < nb; i++)
		ts_rs_free(&specs_b[i].succ);
	free(specs_a);
	free(specs_b);
	return ok;
}

static bool compatible_unmat_defs(struct ts_verifier *v,
				  const struct ts_val_state *a,
				  const struct ts_val_state *b)
{
	if (a->nr_unmat_defs != b->nr_unmat_defs)
		return false;
	unsigned int nr = a->nr_unmat_defs;
	if (nr == 0)
		return true;

	unsigned int stack_map[16];
	unsigned int *map = nr <= 16 ? stack_map : ts_xmalloc(nr * sizeof(*map));
	bool ok = true;

	for (unsigned int i = 0; i < nr; i++) {
		bool found = false;
		for (unsigned int j = 0; j < nr; j++) {
			if (b->unmat_defs[j].var == a->unmat_defs[i].var) {
				map[i] = j;
				found = true;
				break;
			}
		}
		if (!found) {
			ok = false;
			break;
		}
	}
	for (unsigned int i = 0; i < nr && ok; i++) {
		for (unsigned int k = i + 1; k < nr; k++) {
			bool same_a = (a->unmat_defs[i].def_expr == a->unmat_defs[k].def_expr);
			bool same_b = (b->unmat_defs[map[i]].def_expr ==
				       b->unmat_defs[map[k]].def_expr);
			if (same_a != same_b) {
				ok = false;
				break;
			}
		}
	}
	for (unsigned int i = 0; i < nr && ok; i++) {
		if (!compatible_unmat_def_entry(v, a, &a->unmat_defs[i],
						b, &b->unmat_defs[map[i]]))
			ok = false;
	}
	if (map != stack_map)
		free(map);
	return ok;
}

static bool same_bundle_state(struct ts_verifier *v,
			      const struct ts_edge_bundle *a, const struct ts_edge_bundle *b,
			      bool collapsed)
{
	if (!fact_sets_equiv(v->a, &a->lockset, &b->lockset))
		return false;
	if (!same_discarded(&a->val_state, &b->val_state) ||
	    !same_overwritten_defs(&a->val_state, &b->val_state))
		return false;
	if (collapsed)
		return compatible_unmat_defs(v, &a->val_state, &b->val_state);
	return same_unmat_defs(&a->val_state, &b->val_state) &&
	       same_sc_ops(&a->val_state, &b->val_state) &&
	       same_acq_keys(a->val_state.acquired_attrs, a->val_state.nr_acquired_attrs,
			     b->val_state.acquired_attrs, b->val_state.nr_acquired_attrs) &&
	       same_cons_keys(a->val_state.consumed_attrs, a->val_state.nr_consumed_attrs,
			      b->val_state.consumed_attrs, b->val_state.nr_consumed_attrs);
}

static void erase_call_attr_keys(struct ts_acquired_key *keys, unsigned int *nr,
				 struct expression *call)
{
	for (unsigned int i = 0; i < *nr; ) {
		if (keys[i].call == call) {
			keys[i] = keys[--(*nr)];
			continue;
		}
		i++;
	}
}

static void erase_call_cons_keys(struct ts_consumed_key *keys, unsigned int *nr,
				 struct expression *call)
{
	for (unsigned int i = 0; i < *nr; ) {
		if (keys[i].call == call) {
			keys[i] = keys[--(*nr)];
			continue;
		}
		i++;
	}
}

static void erase_call_mat_attr_cov(struct ts_val_state *st, struct expression *call)
{
	for (unsigned int i = 0; i < st->nr_mat_attr_cov; ) {
		if (st->mat_attr_cov[i].call == call) {
			ts_rs_free(&st->mat_attr_cov[i].covered);
			st->mat_attr_cov[i] = st->mat_attr_cov[--st->nr_mat_attr_cov];
			continue;
		}
		i++;
	}
}

static void record_mat_attr_cov(struct ts_val_state *state, struct expression *call,
				const struct ts_attr *attr, const struct ts_range_set *cov);

static void remap_collapsed_unmat_defs(struct ts_val_state *dst,
				       struct ts_val_state *cand)
{
	unsigned int nr = cand->nr_unmat_defs;
	if (nr == 0)
		return;

	struct collapsed_remap {
		bool active;
		bool both_mat;
		bool both_failed;
		bool has_call_r;
		bool has_def_r;
		struct expression *dst_def;
		unsigned int dst_ctx;
		struct expression *ca;
		struct expression *cb;
		struct expression *dkey_a;
		struct expression *dkey_b;
		struct ts_range_set call_r;
		struct ts_range_set def_r;
		struct ts_mat_attr_cov *covs;
		unsigned int nr_covs;
	};
	struct collapsed_remap *rm = ts_xcalloc(nr, sizeof(*rm));

	for (unsigned int j = 0; j < nr; j++) {
		const struct ts_unmat_def_entry *dst_ud =
			find_unmat_def_const(dst, cand->unmat_defs[j].var);
		if (!dst_ud || dst_ud->def_expr == cand->unmat_defs[j].def_expr)
			continue;
		struct expression *dst_def = dst_ud->def_expr;
		struct expression *src_def = cand->unmat_defs[j].def_expr;
		struct expression *ca = unwrap_simple_trylock_call(dst_def);
		struct expression *cb = unwrap_simple_trylock_call(src_def);
		struct expression *dkey_a = ts_strip_noop_wrappers(dst_def);
		struct expression *dkey_b = ts_strip_noop_wrappers(src_def);
		bool both_mat = ca && cb &&
				call_all_trylock_attrs_materialized(dst, ca) &&
				call_all_trylock_attrs_materialized(cand, cb);
		bool both_failed = !both_mat && ca && cb &&
				   call_is_failed_or_consumed(dst, ca, dst_def) &&
				   call_is_failed_or_consumed(cand, cb, src_def);
		rm[j].active = true;
		rm[j].both_mat = both_mat;
		rm[j].both_failed = both_failed;
		rm[j].dst_def = dst_def;
		rm[j].dst_ctx = dst_ud->def_ctx;
		rm[j].ca = ca;
		rm[j].cb = cb;
		rm[j].dkey_a = dkey_a;
		rm[j].dkey_b = dkey_b;
		if (both_mat && ca != cb &&
		    ts_get_trylock_callee(ca) == ts_get_trylock_callee(cb)) {
			struct ts_domain dom_a;
			if (ts_domain_for_scalar(ca->ctype, &dom_a)) {
				for (unsigned int k = 0; k < cand->nr_mat_attr_cov; k++) {
					if (cand->mat_attr_cov[k].call != cb)
						continue;
					rm[j].covs = ts_pow2_grow_buf(rm[j].covs, rm[j].nr_covs,
								      sizeof(*rm[j].covs));
					rm[j].covs[rm[j].nr_covs].call = ca;
					rm[j].covs[rm[j].nr_covs].attr =
						cand->mat_attr_cov[k].attr;
					rm[j].covs[rm[j].nr_covs].covered =
						ts_rs_reproject(&cand->mat_attr_cov[k].covered,
								&dom_a);
					rm[j].nr_covs++;
				}
			}
		}
		if (both_mat || both_failed) {
			const struct ts_range_set *er = ts_val_state_find_expr_const(cand, cb);
			if (!er && dkey_b && dkey_b != cb)
				er = ts_val_state_find_expr_const(cand, dkey_b);
			struct ts_domain dom_a;
			if (er && ts_domain_for_scalar(ca->ctype, &dom_a)) {
				rm[j].call_r = ts_rs_reproject(er, &dom_a);
				rm[j].has_call_r = true;
			}
			if (dkey_a && dkey_a != ca) {
				const struct ts_range_set *der =
					dkey_b ? ts_val_state_find_expr_const(cand, dkey_b) : NULL;
				if (!der)
					der = ts_val_state_find_expr_const(cand, cb);
				struct ts_domain ddom_a;
				if (der && dkey_a->ctype &&
				    ts_domain_for_scalar(dkey_a->ctype, &ddom_a)) {
					rm[j].def_r = ts_rs_reproject(der, &ddom_a);
					rm[j].has_def_r = true;
				}
			}
		}
	}

	for (unsigned int j = 0; j < nr; j++) {
		if (!rm[j].active)
			continue;
		if (rm[j].ca && rm[j].ca != rm[j].cb) {
			erase_call_attr_keys(cand->acquired_attrs, &cand->nr_acquired_attrs,
					     rm[j].ca);
			erase_call_cons_keys(cand->consumed_attrs, &cand->nr_consumed_attrs,
					     rm[j].ca);
			erase_call_mat_attr_cov(cand, rm[j].ca);
			ts_val_state_erase_expr(cand, rm[j].ca);
		}
		if (rm[j].dkey_a && rm[j].dkey_a != rm[j].ca && rm[j].dkey_a != rm[j].dkey_b)
			ts_val_state_erase_expr(cand, rm[j].dkey_a);
	}

	for (unsigned int j = 0; j < nr; j++) {
		if (!rm[j].active)
			continue;
		if (rm[j].both_mat && rm[j].ca && rm[j].ca != rm[j].cb) {
			for (unsigned int k = 0; k < dst->nr_acquired_attrs; k++) {
				if (dst->acquired_attrs[k].call == rm[j].ca)
					ts_val_state_add_acquired(cand, rm[j].ca,
								  dst->acquired_attrs[k].attr);
			}
			for (unsigned int k = 0; k < dst->nr_consumed_attrs; k++) {
				if (dst->consumed_attrs[k].call == rm[j].ca)
					ts_val_state_add_consumed_cap(
						cand, rm[j].ca, dst->consumed_attrs[k].attr,
						dst->consumed_attrs[k].cap_idx);
			}
			for (unsigned int k = 0; k < rm[j].nr_covs; k++)
				record_mat_attr_cov(cand, rm[j].covs[k].call, rm[j].covs[k].attr,
						    &rm[j].covs[k].covered);
		} else if (rm[j].both_failed && rm[j].ca) {
			struct symbol *callee = ts_get_trylock_callee(rm[j].ca);
			if (callee) {
				for (struct ts_attr *at = ts_get_decl_attrs(callee); at;
				     at = at->next) {
					if (!ts_is_trylock_attr(at) ||
					    !ts_trylock_attr_applies_to(at, rm[j].ca->ctype))
						continue;
					ts_val_state_add_consumed(dst, rm[j].ca, at);
					ts_val_state_add_consumed(cand, rm[j].ca, at);
				}
			}
		}
		if ((rm[j].both_mat || rm[j].both_failed) && rm[j].ca &&
		    rm[j].ca != rm[j].cb && rm[j].has_call_r) {
			ts_val_state_set_expr(cand, rm[j].ca, rm[j].call_r);
			rm[j].has_call_r = false;
		}
		if ((rm[j].both_mat || rm[j].both_failed) && rm[j].dkey_a &&
		    rm[j].dkey_a != rm[j].ca && rm[j].dkey_a != rm[j].dkey_b && rm[j].has_def_r) {
			ts_val_state_set_expr(cand, rm[j].dkey_a, rm[j].def_r);
			rm[j].has_def_r = false;
		}
		for (unsigned int k = 0; k < rm[j].nr_covs; k++)
			ts_rs_free(&rm[j].covs[k].covered);
		free(rm[j].covs);
		if (rm[j].has_call_r)
			ts_rs_free(&rm[j].call_r);
		if (rm[j].has_def_r)
			ts_rs_free(&rm[j].def_r);
		cand->unmat_defs[j].def_expr = rm[j].dst_def;
		cand->unmat_defs[j].def_ctx = rm[j].dst_ctx;
	}
	free(rm);
}

static void merge_or_append_bundle(struct ts_verifier *v, struct ts_bundle_list *bl,
				   struct ts_edge_bundle cand, bool collapsed)
{
	if (collapsed) {
		free(cand.val_state.sc_ops);
		cand.val_state.sc_ops = NULL;
		cand.val_state.nr_sc_ops = 0;
	}
	for (unsigned int i = 0; i < bl->nr; i++) {
		if (same_bundle_state(v, &bl->items[i], &cand, collapsed)) {
			if (collapsed)
				remap_collapsed_unmat_defs(&bl->items[i].val_state, &cand.val_state);
			ts_val_state_union(&bl->items[i].val_state, &cand.val_state);
			bundle_free(&cand);
			return;
		}
	}
	if (bl->nr == bl->cap) {
		bl->cap = bl->cap ? bl->cap * 2 : 4;
		bl->items = ts_xrealloc(bl->items, bl->cap * sizeof(*bl->items));
	}
	bl->items[bl->nr++] = cand;
}

static void add_or_merge_bundle(struct ts_verifier *v, unsigned int bid,
				struct ts_edge_bundle cand)
{
	if (v->bundle_overflow[bid] || cand.val_state.infeasible) {
		bundle_free(&cand);
		return;
	}
	struct ts_bundle_list *bl = &v->pure_bundles[bid];
	if (v->collapsed_bundles[bid]) {
		merge_or_append_bundle(v, bl, cand, true);
	} else {
		merge_or_append_bundle(v, bl, cand, false);
		if (bl->nr <= TS_MAX_BUNDLES_PER_BLOCK)
			return;
		v->collapsed_bundles[bid] = true;
		struct ts_bundle_list old = *bl;
		memset(bl, 0, sizeof(*bl));
		for (unsigned int i = 0; i < old.nr; i++)
			merge_or_append_bundle(v, bl, old.items[i], true);
		free(old.items);
	}
	if (bl->nr <= TS_MAX_BUNDLES_PER_BLOCK)
		return;
	v->bundle_overflow[bid] = true;
	bundle_list_free(bl);
}

/* ========================================================================
 * Edge State Constraining, Materialization, Deref Tracking, Pruning
 * ======================================================================== */

static void constrain_val_state_on_edge(struct ts_verifier *v, struct ts_val_state *state,
					const struct ts_cfg_block *pred,
					const struct ts_cfg_block *curr)
{
	struct ts_analyzer *a = v->a;
	if (state->infeasible || !pred)
		return;
	if (pred->term_kind == TS_TERM_NONE || pred->term_kind == TS_TERM_GOTO ||
	    pred->term_kind == TS_TERM_CONTINUE || pred->term_kind == TS_TERM_INDIRECT_GOTO)
		return;
	if (pred->term_stmt && ts_cfg_is_unevaluated(v->cfg, pred->term_stmt))
		return;

	struct ts_range_eval_ctx ec = {
		.escaped = v->escaped,
		.nr_escaped = v->nr_escaped,
	};

	if (pred->term_kind == TS_TERM_SWITCH && pred->term_stmt && pred->term_cond) {
		struct ts_domain cdom;
		if (!ts_domain_for_scalar(pred->term_cond->ctype, &cdom))
			return;
		const struct ts_switch_table *tbl = ts_get_switch_table(a, pred, &cdom);
		if (!tbl || !tbl->valid)
			return;
		struct ts_range_set edge_set = ts_get_switch_edge_set(tbl, pred, curr);

		struct expression *casts[8];
		unsigned int ncasts = 0;
		struct expression *sub_e = pred->term_cond;
		struct symbol *vd = NULL;
		while (sub_e) {
			vd = ts_extract_trackable_var(sub_e, v->escaped, v->nr_escaped);
			if (vd)
				break;
			sub_e = ts_skip_value_preserving_wrappers(a, sub_e, NULL, false);
			if (!sub_e || (sub_e->type != EXPR_CAST && sub_e->type != EXPR_FORCE_CAST &&
				       sub_e->type != EXPR_IMPLIED_CAST) ||
			    !ts_is_bijective_reinterpret_cast(sub_e) || ncasts >= 8)
				break;
			casts[ncasts++] = sub_e;
			sub_e = sub_e->cast_expression;
		}
		if (vd) {
			struct ts_domain vdom;
			if (ts_domain_for_scalar(vd, &vdom)) {
				struct ts_range_set mapped =
					ts_map_backward_bijective(&edge_set, casts, ncasts, &vdom);
				ts_restrict_var_range(state, vd, &vdom, &mapped);
				ts_rs_free(&mapped);
				if (state->infeasible) {
					ts_rs_free(&edge_set);
					return;
				}
			}
		}
		struct expression *stripped = ts_strip_noop_wrappers(pred->term_cond);
		struct ts_range_set cur;
		if (ts_eval_pure_expr_range(a, stripped, state, &ec, 0, &cur)) {
			struct ts_range_set inter = ts_rs_intersect(&edge_set, &cur);
			ts_rs_free(&edge_set);
			ts_rs_free(&cur);
			edge_set = inter;
		}
		if (ts_rs_empty(&edge_set)) {
			ts_rs_free(&edge_set);
			state->infeasible = true;
			return;
		}
		ts_rs_free(&edge_set);
		ts_val_state_erase_expr(state, stripped);
		return;
	}

	if (!pred->term_cond)
		return;
	bool mt = false, mf = false;
	ts_get_branch_edge_kinds(pred, curr, &mt, &mf);
	if (mt == mf)
		return;
	bool take_true = mt;

	/* Short-circuit tracking for logical ops in value position */
	if (pred->term_expr && is_logical_op(pred->term_expr) &&
	    (pred->term_kind == TS_TERM_LOGICAL_AND || pred->term_kind == TS_TERM_LOGICAL_OR)) {
		struct expression *target_bo = NULL;
		if (curr) {
			for (unsigned int ei = 0; ei < curr->nr_elems; ei++) {
				if (curr->elems[ei].kind == TS_ELEM_EXPR && curr->elems[ei].expr) {
					if (is_logical_op(curr->elems[ei].expr) &&
					    curr->elems[ei].expr->op == pred->term_expr->op)
						target_bo = curr->elems[ei].expr;
					break;
				}
			}
		}
		if (!target_bo && expr_in_vec(v->value_logical_ops, v->nr_value_logical_ops,
					      pred->term_expr))
			target_bo = pred->term_expr;
		if (target_bo) {
			bool sc_val = (pred->term_expr->op == SPECIAL_LOGICAL_OR);
			if ((pred->term_expr->op == SPECIAL_LOGICAL_AND && !take_true) ||
			    (pred->term_expr->op == SPECIAL_LOGICAL_OR && take_true)) {
				const void *cur_n = pred->term_expr;
				set_sc_op(state, pred->term_expr, sc_val);
				set_sc_op(state, target_bo, sc_val);
				for (int guard = 0; guard < 64 && cur_n && cur_n != target_bo; guard++) {
					bool p_is_stmt = false;
					void *p = ts_cfg_get_parent(v->cfg, cur_n, &p_is_stmt);
					if (!p || p_is_stmt)
						break;
					struct expression *pe = (struct expression *)p;
					if (is_logical_op(pe) && pe->op == pred->term_expr->op)
						set_sc_op(state, pe, sc_val);
					cur_n = pe;
				}
			}
		}
		if (is_logical_op(pred->term_expr)) {
			bool is_sc = (pred->term_expr->op == SPECIAL_LOGICAL_AND && !take_true) ||
				     (pred->term_expr->op == SPECIAL_LOGICAL_OR && take_true);
			struct ts_domain ldom;
			if (is_sc && pred->term_expr->ctype &&
			    ts_domain_for_scalar(pred->term_expr->ctype, &ldom)) {
				ts_val_state_set_expr(state, pred->term_expr,
						      ts_rs_single(&ldom,
								   ts_int_from_u64(take_true ? 1 : 0)));
			} else if (!is_sc) {
				struct expression *lhs = ts_strip_noop_wrappers(pred->term_expr->left);
				if (lhs && is_logical_op(lhs) && lhs->ctype &&
				    ts_domain_for_scalar(lhs->ctype, &ldom)) {
					ts_val_state_set_expr(state, lhs,
							      ts_rs_single(&ldom,
									   ts_int_from_u64(take_true ? 1 : 0)));
				}
			}
		}
	}

	struct expression *stripped = ts_strip_noop_wrappers(pred->term_cond);
	if (is_logical_op(stripped)) {
		int sc = find_sc_op(state, stripped);
		if (sc >= 0) {
			if ((sc != 0) != take_true)
				state->infeasible = true;
			return;
		}
	}

	ts_constrain_leaf_cond(a, state, stripped, take_true, &ec, 0);

	/* Drop consumed condition range to keep state small */
	if (!state->infeasible && pred->term_stmt)
		ts_val_state_erase_expr(state, stripped);
	else if (!state->infeasible && pred->term_expr && is_logical_op(pred->term_expr) &&
		 state->nr_expr_ranges > 16)
		ts_val_state_erase_expr(state, stripped);
}

static void record_mat_attr_cov(struct ts_val_state *state, struct expression *call,
				const struct ts_attr *attr, const struct ts_range_set *cov)
{
	if (!state || !call || !attr || !cov || ts_rs_empty(cov))
		return;
	for (unsigned int i = 0; i < state->nr_mat_attr_cov; i++) {
		if (state->mat_attr_cov[i].call == call && state->mat_attr_cov[i].attr == attr) {
			struct ts_range_set inter =
				ts_rs_intersect(&state->mat_attr_cov[i].covered, cov);
			ts_rs_free(&state->mat_attr_cov[i].covered);
			state->mat_attr_cov[i].covered = inter;
			return;
		}
	}
	state->mat_attr_cov = ts_pow2_grow_buf(state->mat_attr_cov, state->nr_mat_attr_cov,
					       sizeof(*state->mat_attr_cov));
	state->mat_attr_cov[state->nr_mat_attr_cov].call = call;
	state->mat_attr_cov[state->nr_mat_attr_cov].attr = attr;
	state->mat_attr_cov[state->nr_mat_attr_cov].covered = ts_rs_clone(cov);
	state->nr_mat_attr_cov++;
}

static const struct ts_range_set *find_mat_attr_cov(const struct ts_val_state *state,
						    struct expression *call,
						    const struct ts_attr *attr)
{
	if (!state)
		return NULL;
	for (unsigned int i = 0; i < state->nr_mat_attr_cov; i++) {
		if (state->mat_attr_cov[i].call == call && state->mat_attr_cov[i].attr == attr)
			return &state->mat_attr_cov[i].covered;
	}
	return NULL;
}

static bool get_mat_attr_succ_set(const struct ts_verifier *v, const struct ts_val_state *state,
				  const struct ts_attr *at, struct expression *call,
				  struct symbol *callee, const struct ts_domain *cdom,
				  struct ts_range_set *out)
{
	if (!ts_get_trylock_success_set(at, cdom, out))
		return false;
	const struct ts_range_set *cov = find_mat_attr_cov(state, call, at);
	struct ts_range_set comb;
	if (cov && !ts_rs_empty(cov) &&
	    ts_get_combined_trylock_success_set(v->a, at, call, callee, cdom, true, &comb)) {
		struct ts_range_set cproj = ts_rs_reproject(cov, cdom);
		struct ts_range_set extra = ts_rs_intersect(&cproj, &comb);
		struct ts_range_set u = ts_rs_union(out, &extra);
		ts_rs_free(&cproj);
		ts_rs_free(&extra);
		ts_rs_free(&comb);
		ts_rs_free(out);
		*out = u;
	}
	return true;
}

static bool cap_handled_by_other_state_attr(const struct ts_verifier *v, struct expression *call,
					    struct symbol *callee, const struct ts_attr *at,
					    const struct ts_cap_expr *cap,
					    const struct ts_val_state *state,
					    const struct ts_domain *cdom,
					    const struct ts_range_set *active_range)
{
	struct ts_analyzer *a = v->a;
	for (struct ts_attr *other = ts_get_decl_attrs(callee); other; other = other->next) {
		if (other == at || !ts_is_trylock_attr(other))
			continue;
		bool other_cons = ts_val_state_has_any_consumed(state, call, other);
		bool other_acq = ts_val_state_has_acquired(state, call, other);
		bool acq_match = other_acq && other->is_shared == at->is_shared;
		if (!other_cons && !acq_match)
			continue;
		if (cdom && active_range) {
			struct ts_range_set osucc;
			if (get_mat_attr_succ_set(v, state, other, call, callee, cdom, &osucc)) {
				bool overlaps = ts_rs_intersects_set(active_range, &osucc);
				ts_rs_free(&osucc);
				if (!overlaps)
					continue;
			}
		}
		struct ts_cap_expr *ocaps = NULL;
		unsigned int nocaps = 0;
		ts_get_attr_caps(a, other, call, callee, &ocaps, &nocaps);
		bool hit = false;
		for (unsigned int i = 0; i < nocaps; i++) {
			if (ts_cap_equals(&ocaps[i], cap) &&
			    (acq_match ||
			     ts_val_state_has_consumed_cap(state, call, other, (int)i))) {
				hit = true;
				break;
			}
		}
		free(ocaps);
		if (hit)
			return true;
	}
	return false;
}

static void materialize_narrowed_trylocks_from(struct ts_verifier *v,
					       struct ts_fact_set *lockset,
					       struct ts_val_state *state,
					       unsigned int prune_acq_from)
{
	struct ts_analyzer *a = v->a;
	if (state->infeasible || state->nr_unmat_defs == 0)
		return;

	for (unsigned int i = 0; i < state->nr_unmat_defs; i++) {
		struct symbol *vd = state->unmat_defs[i].var;
		struct expression *def_e = state->unmat_defs[i].def_expr;
		unsigned int call_ctx = state->unmat_defs[i].def_ctx;

		struct ts_range_set *vr = ts_val_state_find_var(state, vd);
		if (!vr || ts_rs_empty(vr))
			continue;
		struct ts_domain vdom;
		if (!ts_domain_for_scalar(vd, &vdom))
			continue;

		struct ts_range_set call_range = ts_rs_clone(vr);
		bool preserves_exact = true;
		struct expression *e = def_e;
		struct expression *call = NULL;

		while ((e = ts_skip_value_preserving_wrappers(a, e, &call_ctx, true))) {
			if (e->type == EXPR_CALL) {
				call = e;
				break;
			}
			if (e->type == EXPR_PREOP && e->op == '!') {
				struct ts_domain bdom, subdom;
				if (!e->unop || !e->unop->ctype ||
				    !ts_domain_for_scalar(&bool_ctype, &bdom) ||
				    !ts_domain_for_scalar(e->unop->ctype, &subdom))
					break;
				struct ts_range_set bproj = ts_rs_reproject(&call_range, &bdom);
				bool may0 = ts_rs_may_be_zero(&bproj);
				bool maynz = ts_rs_may_be_nonzero(&bproj);
				ts_rs_free(&bproj);
				if (may0 == maynz)
					break;
				ts_rs_free(&call_range);
				call_range = ts_rs_truth(&subdom, may0);
				preserves_exact = false;
				e = e->unop;
				continue;
			}
			if (e->type == EXPR_COMPARE && e->ts_is_bool_cast &&
			    e->op == SPECIAL_NOTEQUAL && e->left) {
				struct ts_domain bdom, subdom;
				if (!e->left->ctype ||
				    !ts_domain_for_scalar(&bool_ctype, &bdom) ||
				    !ts_domain_for_scalar(e->left->ctype, &subdom))
					break;
				struct ts_range_set bproj = ts_rs_reproject(&call_range, &bdom);
				bool may0 = ts_rs_may_be_zero(&bproj);
				bool maynz = ts_rs_may_be_nonzero(&bproj);
				ts_rs_free(&bproj);
				if (may0 == maynz)
					break;
				ts_rs_free(&call_range);
				call_range = ts_rs_truth(&subdom, maynz);
				preserves_exact = false;
				e = e->left;
				continue;
			}
			if (e->type != EXPR_CAST && e->type != EXPR_FORCE_CAST &&
			    e->type != EXPR_IMPLIED_CAST)
				break;
			if (ts_is_bijective_reinterpret_cast(e)) {
				if (!e->cast_expression || !e->cast_expression->ctype)
					break;
				struct symbol *src_t = is_ptr_sym(e->cast_expression->ctype)
							       ? size_t_ctype
							       : e->cast_expression->ctype;
				struct symbol *dst_t = is_ptr_sym(e->ctype)
							       ? size_t_ctype : e->ctype;
				struct ts_domain ddom;
				if (!ts_domain_for_type(dst_t, &ddom))
					break;
				struct ts_range_set proj = ts_rs_reproject(&call_range, &ddom);
				struct ts_range_set mapped = ts_rs_cast(&proj, src_t);
				ts_rs_free(&proj);
				ts_rs_free(&call_range);
				call_range = mapped;
				e = e->cast_expression;
				continue;
			}
			if (is_bool_sym(e->ctype)) {
				struct ts_domain bdom, subdom;
				if (!e->cast_expression || !e->cast_expression->ctype ||
				    !ts_domain_for_scalar(e->ctype, &bdom) ||
				    !ts_domain_for_scalar(e->cast_expression->ctype, &subdom))
					break;
				struct ts_range_set bproj = ts_rs_reproject(&call_range, &bdom);
				bool may0 = ts_rs_may_be_zero(&bproj);
				bool maynz = ts_rs_may_be_nonzero(&bproj);
				ts_rs_free(&bproj);
				if (may0 == maynz)
					break;
				ts_rs_free(&call_range);
				call_range = ts_rs_truth(&subdom, maynz);
				preserves_exact = false;
				e = e->cast_expression;
				continue;
			}
			break;
		}
		if (!call) {
			ts_rs_free(&call_range);
			continue;
		}
		struct symbol *callee = ts_get_call_decl(call);
		if (!callee) {
			ts_rs_free(&call_range);
			continue;
		}

		bool saved_use = a->use_var_lookup;
		unsigned int saved_ctx = a->lookup_ctx;
		unsigned int *saved_ptr = a->lookup_ctx_ptr;
		a->use_var_lookup = true;
		a->lookup_ctx = call_ctx;
		a->lookup_ctx_ptr = NULL;

		struct ts_domain cdom = ts_get_trylock_call_domain(call);
		struct ts_range_set proj = ts_rs_reproject(&call_range, &cdom);
		ts_rs_free(&call_range);
		call_range = proj;

		/*
		 * Propagate narrowed variable ranges onto the underlying call expression
		 * so aliases and post-join state_call_attr_impossible() checks retain
		 * the narrowed trylock return domain.
		 */
		if (ts_get_trylock_callee(call)) {
			struct ts_range_set er;
			bool have_er = false;
			if (preserves_exact) {
				er = ts_rs_clone(&call_range);
				have_er = true;
			} else {
				bool may0 = ts_rs_may_be_zero(&call_range);
				bool maynz = ts_rs_may_be_nonzero(&call_range);
				if (may0 != maynz) {
					er = ts_rs_truth(&cdom, maynz);
					have_er = true;
				}
			}
			if (have_er) {
				struct ts_range_set *old = ts_val_state_find_expr(state, call);
				if (old) {
					struct ts_range_set oproj = ts_rs_reproject(old, &cdom);
					struct ts_range_set inter = ts_rs_intersect(&oproj, &er);
					ts_rs_free(&oproj);
					ts_rs_free(&er);
					er = inter;
				}
				if (ts_rs_empty(&er)) {
					ts_rs_free(&er);
					state->infeasible = true;
					ts_rs_free(&call_range);
					a->use_var_lookup = saved_use;
					a->lookup_ctx = saved_ctx;
					a->lookup_ctx_ptr = saved_ptr;
					return;
				}
				struct ts_range_set full = ts_rs_full(&cdom);
				if (!ts_rs_subset_of_set(&full, &er))
					ts_val_state_set_expr(state, call, er);
				else
					ts_rs_free(&er);
				ts_rs_free(&full);
			}
		}

		if (prune_acq_from < state->nr_acquired_attrs) {
			const struct ts_range_set *cer = ts_val_state_find_expr_const(state, call);
			if (cer) {
				struct ts_range_set cproj = ts_rs_reproject(cer, &cdom);
				for (unsigned int k = prune_acq_from;
				     k < state->nr_acquired_attrs; ) {
					if (state->acquired_attrs[k].call != call) {
						k++;
						continue;
					}
					struct ts_range_set indiv;
					if (ts_get_trylock_success_set(
						    state->acquired_attrs[k].attr, &cdom, &indiv)) {
						bool overlaps = ts_rs_intersects_set(&cproj,
										     &indiv);
						ts_rs_free(&indiv);
						if (!overlaps) {
							state->acquired_attrs[k] =
								state->acquired_attrs
									[--state->nr_acquired_attrs];
							continue;
						}
					}
					k++;
				}
				ts_rs_free(&cproj);
			}
		}

		struct ts_cap_expr *excl = NULL, *sh = NULL;
		unsigned int n_ex = 0, n_sh = 0;

		for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
			if (!ts_is_trylock_attr(at) || !ts_trylock_attr_applies_to(at, call->ctype))
				continue;
			if (ts_val_state_has_acquired(state, call, at) ||
			    ts_val_state_has_consumed(state, call, at))
				continue;
			struct ts_range_set indiv;
			if (ts_get_trylock_success_set(at, &cdom, &indiv)) {
				bool hits_indiv = ts_rs_intersects_set(&call_range, &indiv);
				ts_rs_free(&indiv);
				if (!hits_indiv)
					continue;
			}
			struct ts_range_set succ;
			if (ts_get_combined_trylock_success_set(
				    a, at, call, callee, &cdom,
				    ts_is_range_trylock_return_type(call->ctype), &succ)) {
				if (!ts_rs_empty(&call_range) &&
				    ts_rs_subset_of_set(&call_range, &succ)) {
					struct ts_cap_expr *at_caps = NULL;
					unsigned int n_at = 0;
					ts_get_attr_caps(a, at, call, callee, &at_caps, &n_at);
					if (n_at > 0) {
						for (unsigned int ci = 0; ci < n_at; ci++) {
							if (ts_val_state_has_consumed_cap(
								    state, call, at, (int)ci) ||
							    cap_handled_by_other_state_attr(v, call,
											    callee, at,
											    &at_caps[ci],
											    state, &cdom,
											    &call_range))
								continue;
							if (at->is_shared) {
								sh = ts_pow2_grow_buf(sh, n_sh, sizeof(*sh));
								sh[n_sh++] = at_caps[ci];
							} else {
								excl = ts_pow2_grow_buf(excl, n_ex, sizeof(*excl));
								excl[n_ex++] = at_caps[ci];
							}
						}
						ts_val_state_add_acquired(state, call, at);
						record_mat_attr_cov(state, call, at, &call_range);
						ts_verifier_record_call_ctx(v, call, call_ctx);
					}
					free(at_caps);
				}
				ts_rs_free(&succ);
			}
		}

		ts_add_trylock_facts(a, lockset, excl, n_ex, sh, n_sh,
				     call->pos, call);
		free(excl);
		free(sh);
		ts_rs_free(&call_range);

		a->use_var_lookup = saved_use;
		a->lookup_ctx = saved_ctx;
		a->lookup_ctx_ptr = saved_ptr;

		if (call_all_trylock_attrs_materialized(state, call)) {
			state->unmat_defs[i] = state->unmat_defs[--state->nr_unmat_defs];
			i--;
		}
	}
}

static void materialize_narrowed_trylocks(struct ts_verifier *v, struct ts_fact_set *lockset,
					  struct ts_val_state *state)
{
	materialize_narrowed_trylocks_from(v, lockset, state, UINT_MAX);
}

/* Pointer dereference tracking (DerefNonNullVars) */

static struct symbol *get_deref_ptr_var(struct ts_verifier *v, struct expression *ptr_e)
{
	while (ptr_e) {
		ptr_e = ts_strip_noop_wrappers(ptr_e);
		if (!ptr_e)
			return NULL;
		if (ptr_e->type == EXPR_CAST || ptr_e->type == EXPR_FORCE_CAST ||
		    ptr_e->type == EXPR_IMPLIED_CAST) {
			if (is_ptr_sym(ptr_e->ctype) && ptr_e->cast_expression &&
			    is_ptr_sym(ptr_e->cast_expression->ctype)) {
				ptr_e = ptr_e->cast_expression;
				continue;
			}
			return NULL;
		}
		if (ptr_e->type == EXPR_CALL && ts_is_builtin_expect_call(ptr_e) && ptr_e->args) {
			ptr_e = first_expression(ptr_e->args);
			continue;
		}
		struct symbol *sym = NULL;
		if (ts_unwrap_direct_lval_sym(ptr_e, &sym)) {
			sym = ts_canonical_sym(sym);
			if (is_ptr_sym(sym) &&
			    ts_is_trackable_local_var(sym, v->escaped, v->nr_escaped))
				return sym;
		}
		return NULL;
	}
	return NULL;
}

static struct symbol *get_accessed_lval_ptr_var(struct ts_verifier *v, struct expression *lv)
{
	while (lv) {
		lv = ts_strip_noop_wrappers(lv);
		if (!lv)
			return NULL;
		if (lv->ts_is_member_deref && expr_ts_orig_base(lv)) {
			if (lv->ts_is_arrow)
				return get_deref_ptr_var(v, expr_ts_orig_base(lv));
			lv = expr_ts_orig_base(lv);
			continue;
		}
		if (lv->type == EXPR_PREOP && lv->op == '*' && lv->ts_is_subscript &&
		    lv->unop && lv->unop->type == EXPR_BINOP && lv->unop->op == '+') {
			struct expression *base = lv->unop->left;
			if (base && base->ts_is_array_decay && expr_ts_orig_base(base)) {
				lv = expr_ts_orig_base(base);
				continue;
			}
			return get_deref_ptr_var(v, base);
		}
		if (lv->type == EXPR_PREOP && lv->op == '*' && !lv->ts_is_lval_deref &&
		    !lv->ts_is_addrof && !lv->ts_is_array_decay && !lv->ts_is_fn_decay &&
		    lv->ctype && unwrap_node(lv->ctype) && unwrap_node(lv->ctype)->type != SYM_FN)
			return get_deref_ptr_var(v, lv->unop);
		if (lv->type == EXPR_SLICE && !lv->ts_is_member_deref && lv->base) {
			lv = lv->base;
			continue;
		}
		return NULL;
	}
	return NULL;
}

static struct symbol *get_deref_ptr_in_elem(struct ts_verifier *v, const struct ts_cfg_elem *el)
{
	if (el->kind != TS_ELEM_EXPR || !el->expr)
		return NULL;
	struct expression *e = el->expr;
	struct symbol *vd = NULL;

	if (e->type == EXPR_ASSIGNMENT) {
		vd = get_accessed_lval_ptr_var(v, e->left);
	} else if ((e->type == EXPR_PREOP || e->type == EXPR_POSTOP) &&
		   (e->op == SPECIAL_INCREMENT || e->op == SPECIAL_DECREMENT)) {
		vd = get_accessed_lval_ptr_var(v, e->unop);
	} else if (e->ts_is_member_deref || e->ts_is_subscript ||
		   (e->type == EXPR_PREOP && e->op == '*' && !e->ts_is_lval_deref &&
		    !e->ts_is_addrof && !e->ts_is_array_decay && !e->ts_is_fn_decay) ||
		   e->type == EXPR_SLICE) {
		if (ts_is_lval_read_expr(v->cfg, e))
			vd = get_accessed_lval_ptr_var(v, e);
	}
	if (!vd)
		return NULL;

	struct symbol **mod = NULL;
	unsigned int nmod = 0;
	ts_scan_trylock_vars(NULL, e, NULL, NULL, &mod, &nmod);
	for (unsigned int i = 0; i < nmod; i++) {
		if (mod[i] == vd) {
			free(mod);
			return NULL;
		}
	}
	free(mod);
	return vd;
}

/* ========================================================================
 * Unmaterialized Trylock Scanning & ReturnValueForker
 * ======================================================================== */

static bool expr_has_unmat_trylock(struct ts_verifier *v, struct expression *e,
				   unsigned int ctx_id, const struct ts_val_state *state,
				   bool use_state_defs, bool include_mat,
				   struct expression ***calls_out, unsigned int *nr_calls_out,
				   bool *exhausted_out)
{
	if (exhausted_out)
		*exhausted_out = false;
	if (v->in_ret_eval && v->ret_eval_exhausted) {
		if (exhausted_out)
			*exhausted_out = true;
		return true;
	}

	struct ts_work_item *wl = NULL;
	unsigned int sp = 0, cap = 0;
	struct ts_work_vis_set vis;
	work_vis_init(&vis);

	unsigned int local_steps = TS_MAX_TRYLOCK_SCAN_STEPS;
	unsigned int *steps = v->in_ret_eval ? &v->ret_scan_steps : &local_steps;
	bool found = false;

	cap = 16;
	wl = ts_xmalloc(cap * sizeof(*wl));
	wl[sp++] = (struct ts_work_item){ e, ctx_id, use_state_defs };

	while (sp > 0) {
		struct ts_work_item it = wl[--sp];
		if (!it.e || ts_cfg_is_unevaluated(v->cfg, it.e))
			continue;
		struct expression *cur = ts_strip_noop_wrappers(it.e);
		if (!cur || ts_cfg_is_unevaluated(v->cfg, cur))
			continue;

		if (!work_vis_insert(&vis, cur, it.ctx, it.use_state))
			continue;

		if ((*steps)-- == 0) {
			if (v->in_ret_eval)
				v->ret_eval_exhausted = true;
			if (exhausted_out)
				*exhausted_out = true;
			free(wl);
			work_vis_free(&vis);
			return true;
		}

		#define PUSH_E(SUB, C, US) do { \
			if (SUB) { \
				if (sp == cap) { cap *= 2; wl = ts_xrealloc(wl, cap * sizeof(*wl)); } \
				wl[sp++] = (struct ts_work_item){ (SUB), (C), (US) }; \
			} \
		} while (0)

		if (is_logical_op(cur) && it.use_state && find_sc_op(state, cur) >= 0) {
			PUSH_E(cur->left, it.ctx, it.use_state);
			continue;
		}
		if (cur->type == EXPR_COMMA || (cur->type == EXPR_ASSIGNMENT && cur->op == '=')) {
			PUSH_E(cur->right, it.ctx, it.use_state);
			continue;
		}
		if (cur->type == EXPR_CALL) {
			if (ts_is_unevaluated_builtin_call(cur))
				continue;
			if (ts_is_builtin_expect_call(cur) && cur->args) {
				PUSH_E(first_expression(cur->args), it.ctx, it.use_state);
				continue;
			}
			struct symbol *callee = ts_get_call_decl(cur);
			if (callee) {
				for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
					if (ts_is_trylock_attr(at) &&
					    ts_trylock_attr_applies_to(at, cur->ctype) &&
					    (include_mat || !ts_val_state_has_acquired(state, cur, at))) {
						if (!calls_out) {
							free(wl);
							work_vis_free(&vis);
							return true;
						}
						expr_vec_add_uniq(calls_out, nr_calls_out, cur);
						found = true;
						break;
					}
				}
			}
			PUSH_E(cur->fn, it.ctx, it.use_state);
			struct expression *arg;
			FOR_EACH_PTR(cur->args, arg) {
				PUSH_E(arg, it.ctx, it.use_state);
			} END_FOR_EACH_PTR(arg);
			continue;
		}
		struct expression *cl_init = get_compound_literal_init(cur);
		if (cl_init) {
			PUSH_E(cl_init, it.ctx, it.use_state);
			continue;
		}
		struct symbol *sym = NULL;
		if (ts_unwrap_direct_lval_sym(cur, &sym)) {
			struct symbol *canon = ts_canonical_sym(sym);
			if (it.use_state && canon) {
				const struct ts_unmat_def_entry *ud =
					find_unmat_def_const(state, canon);
				if (ud) {
					PUSH_E(ud->def_expr, ud->def_ctx, false);
					continue;
				}
				if (ts_val_state_find_var_const(state, canon))
					continue;
			}
			unsigned int sub_ctx = it.ctx;
			struct expression *def_e = ts_vmap_lookup_value_expr(v->a, sym, &sub_ctx);
			if (!def_e && !it.use_state && canon && state) {
				unsigned int state_ctx = v->in_ret_eval ? v->cur_ret_ctx : ctx_id;
				unsigned int cur_did = ts_vmap_lookup_def_id(v->a, canon, it.ctx);
				unsigned int st_did = ts_vmap_lookup_def_id(v->a, canon, state_ctx);
				if (cur_did != 0 && cur_did == st_did) {
					const struct ts_unmat_def_entry *ud =
						find_unmat_def_const(state, canon);
					if (ud && ud->def_expr) {
						def_e = ud->def_expr;
						sub_ctx = ud->def_ctx;
					}
				}
			}
			if (def_e)
				PUSH_E(def_e, sub_ctx, false);
			continue;
		}
		if (cur->type == EXPR_STATEMENT) {
			PUSH_E(get_stmt_expr_last(cur), it.ctx, it.use_state);
			continue;
		}

		/* Recurse into expression children */
		if (cur->type == EXPR_VALUE) {
			if (expr_ts_orig_index(cur))
				PUSH_E(expr_ts_orig_index(cur), it.ctx, it.use_state);
			if (expr_ts_orig_base(cur))
				PUSH_E(expr_ts_orig_base(cur), it.ctx, it.use_state);
			continue;
		}
		if ((cur->ts_is_member_deref || cur->ts_is_addrof ||
		     cur->ts_is_array_decay || cur->ts_is_fn_decay) &&
		    expr_ts_orig_base(cur)) {
			PUSH_E(expr_ts_orig_base(cur), it.ctx, it.use_state);
			continue;
		}
		switch (cur->type) {
		case EXPR_PREOP:
		case EXPR_POSTOP:
			PUSH_E(cur->unop, it.ctx, it.use_state);
			break;
		case EXPR_BINOP:
		case EXPR_ASSIGNMENT:
		case EXPR_COMPARE:
		case EXPR_LOGICAL:
			PUSH_E(cur->left, it.ctx, it.use_state);
			PUSH_E(cur->right, it.ctx, it.use_state);
			break;
		case EXPR_CAST:
		case EXPR_FORCE_CAST:
		case EXPR_IMPLIED_CAST:
			PUSH_E(cur->cast_expression, it.ctx, it.use_state);
			break;
		case EXPR_CONDITIONAL:
		case EXPR_SELECT:
			PUSH_E(cur->conditional, it.ctx, it.use_state);
			if (cur->cond_true)
				PUSH_E(cur->cond_true, it.ctx, it.use_state);
			PUSH_E(cur->cond_false, it.ctx, it.use_state);
			break;
		case EXPR_SLICE:
			PUSH_E(cur->base, it.ctx, it.use_state);
			break;
		case EXPR_INITIALIZER: {
			struct expression *sub;
			FOR_EACH_PTR(cur->expr_list, sub) {
				PUSH_E(sub, it.ctx, it.use_state);
			} END_FOR_EACH_PTR(sub);
			break;
		}
		case EXPR_POS:
			PUSH_E(cur->init_expr, it.ctx, it.use_state);
			break;
		case EXPR_IDENTIFIER:
			PUSH_E(cur->ident_expression, it.ctx, it.use_state);
			break;
		case EXPR_INDEX:
			PUSH_E(cur->idx_expression, it.ctx, it.use_state);
			break;
		default:
			break;
		}
		#undef PUSH_E
	}

	free(wl);
	work_vis_free(&vis);
	return found;
}

static void pending_acq_add(struct ts_pending_acq **arr, unsigned int *nr,
			    struct ts_pending_acq pa)
{
	for (unsigned int i = 0; i < *nr; i++) {
		if (ts_cap_equals(&(*arr)[i].cap, &pa.cap)) {
			if (pa.lk == TS_LK_EXCLUSIVE)
				(*arr)[i].lk = TS_LK_EXCLUSIVE;
			(*arr)[i].may_only = (*arr)[i].may_only && pa.may_only;
			return;
		}
	}
	*arr = ts_pow2_grow_buf(*arr, *nr, sizeof(**arr));
	(*arr)[(*nr)++] = pa;
}

static bool trylock_def_may_acquire(struct ts_verifier *v, const struct ts_val_state *state,
				    struct expression *def_e, unsigned int def_ctx,
				    struct symbol *type, const struct ts_range_set *allowed,
				    struct ts_val_state *consume_dst);

static void collect_trylock_acquires(struct ts_verifier *v, struct expression *e,
				     unsigned int ctx_id, const struct ts_val_state *state,
				     bool use_state_defs, bool check_feasible,
				     struct ts_pending_acq **out, unsigned int *nr_out,
				     struct ts_work_vis_set *vis)
{
	unsigned int cap = 16, sp = 0;
	unsigned int steps = TS_MAX_TRYLOCK_SCAN_STEPS;
	struct ts_work_item *wl = ts_xmalloc(cap * sizeof(*wl));
	struct ts_range_eval_ctx fec = {
		.escaped = v->escaped,
		.nr_escaped = v->nr_escaped,
		.assume_deref_valid = true,
	};
	wl[sp++] = (struct ts_work_item){ e, ctx_id, use_state_defs };

	while (sp > 0) {
		if (steps-- == 0)
			break;
		struct ts_work_item it = wl[--sp];
		if (!it.e || ts_cfg_is_unevaluated(v->cfg, it.e))
			continue;
		struct expression *cur = ts_strip_noop_wrappers(it.e);
		if (!cur || ts_cfg_is_unevaluated(v->cfg, cur) ||
		    !work_vis_insert(vis, cur, it.ctx, it.use_state))
			continue;

		#define PUSH_C(SUB, C, US) do { \
			if (SUB) { \
				if (sp == cap) { cap *= 2; wl = ts_xrealloc(wl, cap * sizeof(*wl)); } \
				wl[sp++] = (struct ts_work_item){ (SUB), (C), (US) }; \
			} \
		} while (0)

		if (is_logical_op(cur)) {
			if (it.use_state && find_sc_op(state, cur) >= 0) {
				PUSH_C(cur->left, it.ctx, it.use_state);
				continue;
			}
			if (check_feasible) {
				bool skip_rhs = false;
				struct ts_range_set lr;
				if (ts_eval_pure_expr_range(v->a, cur->left, state, &fec, 0, &lr)) {
					if (cur->op == SPECIAL_LOGICAL_AND &&
					    !ts_rs_may_be_nonzero(&lr))
						skip_rhs = true;
					else if (cur->op == SPECIAL_LOGICAL_OR &&
						 !ts_rs_may_be_zero(&lr))
						skip_rhs = true;
					ts_rs_free(&lr);
				}
				PUSH_C(cur->left, it.ctx, it.use_state);
				if (!skip_rhs)
					PUSH_C(cur->right, it.ctx, it.use_state);
				continue;
			}
		}
		if (cur->type == EXPR_CALL) {
			if (ts_is_unevaluated_builtin_call(cur))
				continue;
			struct symbol *callee = ts_get_trylock_callee(cur);
			if (callee) {
				struct ts_analyzer *a = v->a;
				bool su = a->use_var_lookup;
				unsigned int sc = a->lookup_ctx;
				unsigned int *sp2 = a->lookup_ctx_ptr;
				a->use_var_lookup = true;
				a->lookup_ctx = lookup_call_ctx(v, cur, it.ctx);
				a->lookup_ctx_ptr = NULL;

				const struct ts_range_set *er = check_feasible
					? ts_val_state_find_expr_const(state, cur)
					: NULL;
				struct ts_domain cdom = ts_get_trylock_call_domain(cur);

				for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
					if (!ts_is_trylock_attr(at) ||
					    !ts_trylock_attr_applies_to(at, cur->ctype) ||
					    ts_val_state_has_acquired(state, cur, at) ||
					    ts_val_state_has_consumed(state, cur, at))
						continue;
					struct ts_range_set active;
					bool has_active = ts_get_trylock_success_set(at, &cdom, &active);
					if (er && has_active) {
						struct ts_range_set proj =
							ts_rs_reproject(er, &cdom);
						struct ts_range_set inter =
							ts_rs_intersect(&proj, &active);
						ts_rs_free(&proj);
						ts_rs_free(&active);
						active = inter;
						if (ts_rs_empty(&active)) {
							ts_rs_free(&active);
							continue;
						}
					}
					struct ts_cap_expr *caps = NULL;
					unsigned int ncaps = 0;
					ts_get_attr_caps(a, at, cur, callee, &caps, &ncaps);
					for (unsigned int k = 0; k < ncaps; k++) {
						if (!ts_cap_should_ignore(&caps[k]) &&
						    !ts_val_state_has_consumed_cap(
							    state, cur, at, (int)k) &&
						    !cap_handled_by_other_state_attr(
							    v, cur, callee, at, &caps[k], state,
							    &cdom, has_active ? &active : NULL))
							pending_acq_add(out, nr_out, (struct ts_pending_acq){
								.cap = caps[k],
								.lk = at->is_shared ? TS_LK_SHARED : TS_LK_EXCLUSIVE,
								.loc = cur->pos,
								.depth = 0,
								.may_only = false,
							});
					}
					free(caps);
					if (has_active)
						ts_rs_free(&active);
				}

				a->use_var_lookup = su;
				a->lookup_ctx = sc;
				a->lookup_ctx_ptr = sp2;
			}
			PUSH_C(cur->fn, it.ctx, it.use_state);
			struct expression *arg;
			FOR_EACH_PTR(cur->args, arg) {
				PUSH_C(arg, it.ctx, it.use_state);
			} END_FOR_EACH_PTR(arg);
			continue;
		}
		struct expression *cl_init = get_compound_literal_init(cur);
		if (cl_init) {
			PUSH_C(cl_init, it.ctx, it.use_state);
			continue;
		}
		struct symbol *sym = NULL;
		if (ts_unwrap_direct_lval_sym(cur, &sym)) {
			struct symbol *canon = ts_canonical_sym(sym);
			if (it.use_state && canon) {
				const struct ts_unmat_def_entry *ud =
					find_unmat_def_const(state, canon);
				if (ud) {
					if (check_feasible) {
						const struct ts_range_set *vr =
							ts_val_state_find_var_const(state, canon);
						if (!trylock_def_may_acquire(v, state, ud->def_expr,
									     ud->def_ctx, canon, vr,
									     NULL))
							continue;
					}
					PUSH_C(ud->def_expr, ud->def_ctx, false);
					continue;
				}
			}
			unsigned int sub_ctx = it.ctx;
			struct expression *def_e = ts_vmap_lookup_value_expr(v->a, sym, &sub_ctx);
			if (def_e) {
				if (check_feasible && canon) {
					const struct ts_range_set *vr =
						ts_val_state_find_var_const(state, canon);
					if (vr && !trylock_def_may_acquire(v, state, def_e,
									   sub_ctx, canon, vr,
									   NULL))
						continue;
				}
				PUSH_C(def_e, sub_ctx, false);
			}
			continue;
		}
		if (cur->type == EXPR_STATEMENT) {
			PUSH_C(get_stmt_expr_last(cur), it.ctx, it.use_state);
			continue;
		}
		if (cur->type == EXPR_VALUE) {
			if (expr_ts_orig_index(cur))
				PUSH_C(expr_ts_orig_index(cur), it.ctx, it.use_state);
			if (expr_ts_orig_base(cur))
				PUSH_C(expr_ts_orig_base(cur), it.ctx, it.use_state);
			continue;
		}
		if ((cur->ts_is_member_deref || cur->ts_is_addrof ||
		     cur->ts_is_array_decay || cur->ts_is_fn_decay) &&
		    expr_ts_orig_base(cur)) {
			PUSH_C(expr_ts_orig_base(cur), it.ctx, it.use_state);
			continue;
		}
		switch (cur->type) {
		case EXPR_PREOP:
		case EXPR_POSTOP:
			PUSH_C(cur->unop, it.ctx, it.use_state);
			break;
		case EXPR_BINOP:
		case EXPR_ASSIGNMENT:
		case EXPR_COMPARE:
		case EXPR_LOGICAL:
		case EXPR_COMMA:
			PUSH_C(cur->left, it.ctx, it.use_state);
			PUSH_C(cur->right, it.ctx, it.use_state);
			break;
		case EXPR_CAST:
		case EXPR_FORCE_CAST:
		case EXPR_IMPLIED_CAST:
			PUSH_C(cur->cast_expression, it.ctx, it.use_state);
			break;
		case EXPR_CONDITIONAL:
		case EXPR_SELECT: {
			bool may_t = true, may_f = true;
			if (check_feasible) {
				struct ts_range_set cr;
				if (ts_eval_pure_expr_range(v->a, cur->conditional, state, &fec, 0, &cr)) {
					may_t = ts_rs_may_be_nonzero(&cr);
					may_f = ts_rs_may_be_zero(&cr);
					ts_rs_free(&cr);
				}
			}
			PUSH_C(cur->conditional, it.ctx, it.use_state);
			if (may_t && cur->cond_true)
				PUSH_C(cur->cond_true, it.ctx, it.use_state);
			if (may_f)
				PUSH_C(cur->cond_false, it.ctx, it.use_state);
			break;
		}
		case EXPR_SLICE:
			PUSH_C(cur->base, it.ctx, it.use_state);
			break;
		case EXPR_INITIALIZER: {
			struct expression *sub;
			FOR_EACH_PTR(cur->expr_list, sub) {
				PUSH_C(sub, it.ctx, it.use_state);
			} END_FOR_EACH_PTR(sub);
			break;
		}
		case EXPR_POS:
			PUSH_C(cur->init_expr, it.ctx, it.use_state);
			break;
		case EXPR_IDENTIFIER:
			PUSH_C(cur->ident_expression, it.ctx, it.use_state);
			break;
		case EXPR_INDEX:
			PUSH_C(cur->idx_expression, it.ctx, it.use_state);
			break;
		default:
			break;
		}
		#undef PUSH_C
	}
	free(wl);
}

/* ReturnValueForker */

struct ts_fork_binding {
	struct expression *expr;
	struct ts_range_set vals;
};

struct ts_fork {
	struct ts_fact_set lockset;
	struct ts_pending_acq *pending;
	unsigned int nr_pending;
	unsigned int cap_pending;
	struct ts_fork_binding *bindings;
	unsigned int nr_bindings;
	unsigned int cap_bindings;
	struct ts_var_range_entry *var_ranges;
	unsigned int nr_var_ranges;
	unsigned int cap_var_ranges;
};

struct ts_fork_list {
	struct ts_fork *items;
	unsigned int nr;
	unsigned int cap;
};

struct ts_fork_def_var {
	struct expression *def_key;
	struct symbol *var;
	bool is_cur_def;
};

struct ts_forker {
	struct ts_verifier *v;
	struct ts_analyzer *a;
	const struct ts_val_state *state;
	struct expression *root_expr;
	unsigned int root_ctx;
	struct expression *cur_root;
	unsigned int cur_root_ctx;
	struct expression **shadowed;
	unsigned int nr_shadowed;
	struct expression **bind_log;
	unsigned int nr_bind_log;
	struct expression **dead;
	unsigned int nr_dead;
	struct ts_fork_def_var *def_vars;
	unsigned int nr_def_vars;
};

static void fork_free(struct ts_fork *f)
{
	ts_fset_free(&f->lockset);
	free(f->pending);
	for (unsigned int i = 0; i < f->nr_bindings; i++)
		ts_rs_free(&f->bindings[i].vals);
	free(f->bindings);
	for (unsigned int i = 0; i < f->nr_var_ranges; i++)
		ts_rs_free(&f->var_ranges[i].range);
	free(f->var_ranges);
	memset(f, 0, sizeof(*f));
}

static struct ts_fork fork_clone(const struct ts_fork *f)
{
	struct ts_fork out = { 0 };
	out.lockset = ts_fset_clone(&f->lockset);
	if (f->nr_pending) {
		out.pending = ts_xmalloc(f->nr_pending * sizeof(*out.pending));
		memcpy(out.pending, f->pending, f->nr_pending * sizeof(*out.pending));
		out.nr_pending = out.cap_pending = f->nr_pending;
	}
	if (f->nr_bindings) {
		out.bindings = ts_xmalloc(f->nr_bindings * sizeof(*out.bindings));
		out.nr_bindings = out.cap_bindings = f->nr_bindings;
		for (unsigned int i = 0; i < f->nr_bindings; i++) {
			out.bindings[i].expr = f->bindings[i].expr;
			out.bindings[i].vals = ts_rs_clone(&f->bindings[i].vals);
		}
	}
	if (f->nr_var_ranges) {
		out.var_ranges = ts_xmalloc(f->nr_var_ranges * sizeof(*out.var_ranges));
		out.nr_var_ranges = out.cap_var_ranges = f->nr_var_ranges;
		for (unsigned int i = 0; i < f->nr_var_ranges; i++) {
			out.var_ranges[i].var = f->var_ranges[i].var;
			out.var_ranges[i].range = ts_rs_clone(&f->var_ranges[i].range);
		}
	}
	return out;
}

static void fork_list_free(struct ts_fork_list *fl)
{
	for (unsigned int i = 0; i < fl->nr; i++)
		fork_free(&fl->items[i]);
	free(fl->items);
	fl->items = NULL;
	fl->nr = 0;
	fl->cap = 0;
}

static void fork_list_push(struct ts_fork_list *fl, struct ts_fork f)
{
	if (fl->nr == fl->cap) {
		fl->cap = fl->cap ? fl->cap * 2 : 4;
		fl->items = ts_xrealloc(fl->items, fl->cap * sizeof(*fl->items));
	}
	fl->items[fl->nr++] = f;
}

static const struct ts_fork_binding *fork_find_binding_const(const struct ts_fork *f,
							     struct expression *e)
{
	for (unsigned int i = 0; i < f->nr_bindings; i++) {
		if (f->bindings[i].expr == e)
			return &f->bindings[i];
	}
	return NULL;
}

static struct ts_fork_binding *fork_find_binding(struct ts_fork *f, struct expression *e)
{
	for (unsigned int i = 0; i < f->nr_bindings; i++) {
		if (f->bindings[i].expr == e)
			return &f->bindings[i];
	}
	return NULL;
}

static bool forker_bind(struct ts_forker *fk, struct ts_fork *f,
			struct expression *e, struct ts_range_set vals)
{
	struct ts_fork_binding *b = fork_find_binding(f, e);
	if (b) {
		struct ts_range_set inter = ts_rs_intersect(&b->vals, &vals);
		ts_rs_free(&vals);
		ts_rs_free(&b->vals);
		b->vals = inter;
		return !ts_rs_empty(&b->vals);
	}
	expr_vec_add_uniq(&fk->bind_log, &fk->nr_bind_log, e);
	if (ts_rs_empty(&vals)) {
		ts_rs_free(&vals);
		return false;
	}
	if (f->nr_bindings == f->cap_bindings) {
		f->cap_bindings = f->cap_bindings ? f->cap_bindings * 2 : 4;
		f->bindings = ts_xrealloc(f->bindings, f->cap_bindings * sizeof(*f->bindings));
	}
	f->bindings[f->nr_bindings].expr = e;
	f->bindings[f->nr_bindings].vals = vals;
	f->nr_bindings++;
	return true;
}

static struct ts_range_set forker_constrain_by_state(const struct ts_forker *fk,
						     struct expression *e,
						     struct ts_range_set v,
						     const struct ts_domain *dom,
						     bool use_state_defs)
{
	if (!use_state_defs && e->type != EXPR_CALL)
		return v;
	for (unsigned int i = 0; i < fk->state->nr_expr_ranges; i++) {
		if (fk->state->expr_ranges[i].expr == e) {
			struct ts_range_set proj = ts_rs_reproject(&fk->state->expr_ranges[i].range, dom);
			struct ts_range_set inter = ts_rs_intersect(&v, &proj);
			ts_rs_free(&proj);
			ts_rs_free(&v);
			return inter;
		}
	}
	return v;
}

static bool forker_eval(const struct ts_forker *fk, struct expression *e,
			const struct ts_fork *f, bool use_state_defs,
			struct ts_range_set *out)
{
	struct ts_val_state eval_st;
	ts_val_state_init(&eval_st);
	if (use_state_defs) {
		eval_st = ts_val_state_clone(fk->state);
		for (unsigned int i = 0; i < fk->nr_shadowed; i++)
			ts_val_state_erase_expr(&eval_st, fk->shadowed[i]);
	} else {
		for (unsigned int i = 0; i < fk->state->nr_expr_ranges; i++) {
			if (fk->state->expr_ranges[i].expr->type == EXPR_CALL)
				ts_val_state_set_expr(&eval_st, fk->state->expr_ranges[i].expr,
						      ts_rs_clone(&fk->state->expr_ranges[i].range));
		}
	}
	for (unsigned int i = 0; i < f->nr_var_ranges; i++)
		ts_val_state_set_var(&eval_st, f->var_ranges[i].var,
				     ts_rs_clone(&f->var_ranges[i].range));
	struct expression **pinned = f->nr_bindings ? ts_xmalloc(f->nr_bindings * sizeof(*pinned)) : NULL;
	for (unsigned int i = 0; i < f->nr_bindings; i++) {
		ts_val_state_set_expr(&eval_st, f->bindings[i].expr, ts_rs_clone(&f->bindings[i].vals));
		pinned[i] = f->bindings[i].expr;
	}
	struct ts_range_eval_ctx ec = {
		.escaped = fk->v->escaped,
		.nr_escaped = fk->v->nr_escaped,
		.assume_deref_valid = true,
		.pinned = pinned,
		.nr_pinned = f->nr_bindings,
	};
	bool ok = ts_eval_pure_expr_range(fk->a, e, &eval_st, &ec, 0, out);
	free(pinned);
	ts_val_state_free(&eval_st);
	return ok;
}

static bool forks_same_live_bindings(const struct ts_forker *fk,
				     const struct ts_fork *a, const struct ts_fork *b)
{
	unsigned int live_a = 0, live_b = 0;
	for (unsigned int i = 0; i < a->nr_bindings; i++) {
		if (expr_in_vec(fk->dead, fk->nr_dead, a->bindings[i].expr))
			continue;
		live_a++;
		const struct ts_fork_binding *bb = fork_find_binding_const(b, a->bindings[i].expr);
		if (!bb || !ts_rs_eq(&a->bindings[i].vals, &bb->vals))
			return false;
	}
	for (unsigned int i = 0; i < b->nr_bindings; i++) {
		if (!expr_in_vec(fk->dead, fk->nr_dead, b->bindings[i].expr))
			live_b++;
	}
	if (live_a != live_b || a->nr_var_ranges != b->nr_var_ranges)
		return false;
	for (unsigned int i = 0; i < a->nr_var_ranges; i++) {
		bool matched = false;
		for (unsigned int j = 0; j < b->nr_var_ranges; j++) {
			if (b->var_ranges[j].var == a->var_ranges[i].var) {
				if (!ts_rs_eq(&a->var_ranges[i].range, &b->var_ranges[j].range))
					return false;
				matched = true;
				break;
			}
		}
		if (!matched)
			return false;
	}
	return true;
}

static void pending_acq_push(struct ts_pending_acq **arr, unsigned int *nr,
			     unsigned int *cap, struct ts_pending_acq item)
{
	if (*nr == *cap) {
		*cap = *cap ? *cap * 2 : 4;
		*arr = ts_xrealloc(*arr, *cap * sizeof(**arr));
	}
	(*arr)[(*nr)++] = item;
}

static void fork_apply_inc_acq(struct ts_analyzer *a, struct ts_fact_set *fs,
			       const struct ts_pending_acq *pa,
			       struct ts_pending_acq **dbl, unsigned int *nr_dbl,
			       unsigned int *cap_dbl)
{
	if (ts_cap_should_ignore(&pa->cap))
		return;
	if (!pa->cap.neg) {
		struct ts_cap_expr neg_c = ts_cap_negate(pa->cap);
		ts_fset_remove(a, fs, &neg_c);
	}
	int idx = ts_fset_find(a, fs, &pa->cap);
	if (idx >= 0) {
		struct ts_fact ex = a->facts[fs->ids[idx]];
		if (ex.cap.reentrant && ex.kind == pa->lk) {
			unsigned int nid = ts_fact_create(a, ex.cap, ex.kind, ex.loc,
							  ex.source, ex.depth + 1);
			ts_fset_replace(fs, idx, nid);
		} else {
			for (unsigned int i = 0; i < *nr_dbl; i++) {
				if ((*dbl)[i].lk == pa->lk &&
				    ts_cmp_pos((*dbl)[i].loc, pa->loc) == 0 &&
				    ts_cap_equals(&(*dbl)[i].cap, &pa->cap))
					return;
			}
			pending_acq_push(dbl, nr_dbl, cap_dbl, (struct ts_pending_acq){
				.cap = pa->cap,
				.lk = pa->lk,
				.loc = pa->loc,
				.depth = 0,
				.may_only = true,
				.incremental = true,
			});
		}
	} else {
		unsigned int fid = ts_fact_create(a, pa->cap, pa->lk, pa->loc,
						  TS_FS_ACQUIRED, pa->depth);
		ts_fset_add_id(fs, fid);
	}
}

static void fork_apply_abs_may_acq(struct ts_analyzer *a, struct ts_fact_set *fs,
				   const struct ts_pending_acq *pa)
{
	if (ts_cap_should_ignore(&pa->cap))
		return;
	if (!pa->cap.neg) {
		struct ts_cap_expr neg_c = ts_cap_negate(pa->cap);
		ts_fset_remove(a, fs, &neg_c);
	}
	int idx = ts_fset_find(a, fs, &pa->cap);
	if (idx < 0) {
		unsigned int fid = ts_fact_create(a, pa->cap, pa->lk, pa->loc,
						  TS_FS_ACQUIRED, pa->depth);
		ts_fset_add_id(fs, fid);
	} else {
		struct ts_fact ef = a->facts[fs->ids[idx]];
		enum ts_lock_kind nk = (pa->lk == TS_LK_EXCLUSIVE || ef.kind == TS_LK_EXCLUSIVE)
					       ? TS_LK_EXCLUSIVE : TS_LK_SHARED;
		unsigned int nd = pa->depth > ef.depth ? pa->depth : ef.depth;
		if (nk != ef.kind || nd != ef.depth) {
			unsigned int fid = ts_fact_create(a, pa->cap, nk, pa->loc,
							  TS_FS_ACQUIRED, nd);
			ts_fset_replace(fs, idx, fid);
		}
	}
}

static void forker_merge_forks(const struct ts_forker *fk, struct ts_fork_list *forks)
{
	bool *used = ts_xcalloc(forks->nr, sizeof(bool));
	struct ts_fork_list merged = { 0 };

	for (unsigned int i = 0; i < forks->nr; i++) {
		if (used[i])
			continue;
		unsigned int *grp = ts_xmalloc(forks->nr * sizeof(*grp));
		unsigned int ngrp = 0;
		grp[ngrp++] = i;
		used[i] = true;
		for (unsigned int j = i + 1; j < forks->nr; j++) {
			if (!used[j] && forks_same_live_bindings(fk, &forks->items[i], &forks->items[j])) {
				grp[ngrp++] = j;
				used[j] = true;
			}
		}

		struct ts_fork m = fork_clone(&forks->items[i]);
		if (ngrp > 1) {
			/* Reconcile dead bindings across all forks in the merge group */
			for (unsigned int bi = 0; bi < m.nr_bindings; ) {
				struct expression *be = m.bindings[bi].expr;
				if (!expr_in_vec(fk->dead, fk->nr_dead, be)) {
					bi++;
					continue;
				}
				bool in_all = true;
				for (unsigned int gi = 1; gi < ngrp; gi++) {
					struct ts_fork_binding *ob =
						fork_find_binding(&forks->items[grp[gi]], be);
					if (!ob) {
						in_all = false;
						break;
					}
					struct ts_range_set u =
						ts_rs_union(&m.bindings[bi].vals, &ob->vals);
					ts_rs_widen(&u, TS_MAX_STATE_RANGE_INTERVALS);
					ts_rs_free(&m.bindings[bi].vals);
					m.bindings[bi].vals = u;
				}
				if (!in_all) {
					ts_rs_free(&m.bindings[bi].vals);
					m.bindings[bi] = m.bindings[--m.nr_bindings];
					continue;
				}
				bi++;
			}

			/* Materialize each fork's pending acquisitions before intersecting/unioning */
			struct ts_fact_set *must_fs = ts_xcalloc(ngrp, sizeof(*must_fs));
			struct ts_fact_set *may_fs = ts_xcalloc(ngrp, sizeof(*may_fs));
			struct ts_pending_acq *dbl = NULL;
			unsigned int nr_dbl = 0, cap_dbl = 0;

			for (unsigned int gi = 0; gi < ngrp; gi++) {
				const struct ts_fork *gf = &forks->items[grp[gi]];
				must_fs[gi] = ts_fset_clone(&gf->lockset);
				for (unsigned int pi = 0; pi < gf->nr_pending; pi++) {
					if (!gf->pending[pi].may_only)
						fork_apply_inc_acq(fk->a, &must_fs[gi],
								   &gf->pending[pi],
								   &dbl, &nr_dbl, &cap_dbl);
				}
				may_fs[gi] = ts_fset_clone(&must_fs[gi]);
				for (unsigned int pi = 0; pi < gf->nr_pending; pi++) {
					if (gf->pending[pi].may_only && !gf->pending[pi].incremental)
						fork_apply_abs_may_acq(fk->a, &may_fs[gi],
								       &gf->pending[pi]);
				}
				for (unsigned int pi = 0; pi < gf->nr_pending; pi++) {
					if (gf->pending[pi].may_only && gf->pending[pi].incremental)
						fork_apply_inc_acq(fk->a, &may_fs[gi],
								   &gf->pending[pi],
								   &dbl, &nr_dbl, &cap_dbl);
				}
			}

			ts_fset_free(&m.lockset);
			for (unsigned int fi = 0; fi < must_fs[0].nr; fi++) {
				const struct ts_fact *fe = &fk->a->facts[must_fs[0].ids[fi]];
				bool in_all = true;
				bool exact_same = true;
				bool all_excl = (fe->kind == TS_LK_EXCLUSIVE);
				unsigned int min_depth = fe->depth;
				for (unsigned int gi = 1; gi < ngrp; gi++) {
					int oi = ts_fset_find(fk->a, &must_fs[gi], &fe->cap);
					if (oi < 0) {
						in_all = false;
						break;
					}
					const struct ts_fact *ofe =
						&fk->a->facts[must_fs[gi].ids[oi]];
					if (ofe->cap.neg != fe->cap.neg) {
						in_all = false;
						break;
					}
					if (ofe->kind != fe->kind || ofe->depth != fe->depth ||
					    ofe->source != fe->source)
						exact_same = false;
					if (ofe->kind != TS_LK_EXCLUSIVE)
						all_excl = false;
					if (ofe->depth < min_depth)
						min_depth = ofe->depth;
				}
				if (!in_all)
					continue;
				if (exact_same || fe->cap.neg) {
					ts_fset_add_id(&m.lockset, must_fs[0].ids[fi]);
				} else {
					unsigned int fid = ts_fact_create(
						fk->a, fe->cap,
						all_excl ? TS_LK_EXCLUSIVE : TS_LK_SHARED,
						fe->loc, TS_FS_ACQUIRED, min_depth);
					ts_fset_add_id(&m.lockset, fid);
				}
			}

			free(m.pending);
			m.pending = NULL;
			m.nr_pending = 0;
			m.cap_pending = 0;

			for (unsigned int gi = 0; gi < ngrp; gi++) {
				for (unsigned int fi = 0; fi < may_fs[gi].nr; fi++) {
					const struct ts_fact *fe = &fk->a->facts[may_fs[gi].ids[fi]];
					if (fe->cap.neg)
						continue;
					enum ts_lock_kind nk = fe->kind;
					unsigned int nd = fe->depth;
					int mi = ts_fset_find(fk->a, &m.lockset, &fe->cap);
					if (mi >= 0 && !fk->a->facts[m.lockset.ids[mi]].cap.neg) {
						const struct ts_fact *mf =
							&fk->a->facts[m.lockset.ids[mi]];
						if (mf->kind == TS_LK_EXCLUSIVE)
							nk = TS_LK_EXCLUSIVE;
						if (mf->depth > nd)
							nd = mf->depth;
						if (nk == mf->kind && nd == mf->depth)
							continue;
					}
					bool found = false;
					for (unsigned int pi = 0; pi < m.nr_pending; pi++) {
						if (!m.pending[pi].incremental &&
						    ts_cap_equals(&m.pending[pi].cap, &fe->cap)) {
							if (nk == TS_LK_EXCLUSIVE)
								m.pending[pi].lk = TS_LK_EXCLUSIVE;
							if (nd > m.pending[pi].depth)
								m.pending[pi].depth = nd;
							found = true;
							break;
						}
					}
					if (!found) {
						pending_acq_push(&m.pending, &m.nr_pending,
								 &m.cap_pending,
								 (struct ts_pending_acq){
									 .cap = fe->cap,
									 .lk = nk,
									 .loc = fe->loc,
									 .depth = nd,
									 .may_only = true,
									 .incremental = false,
								 });
					}
				}
			}
			for (unsigned int di = 0; di < nr_dbl; di++)
				pending_acq_push(&m.pending, &m.nr_pending, &m.cap_pending, dbl[di]);

			free(dbl);
			for (unsigned int gi = 0; gi < ngrp; gi++) {
				ts_fset_free(&must_fs[gi]);
				ts_fset_free(&may_fs[gi]);
			}
			free(must_fs);
			free(may_fs);
		}
		fork_list_push(&merged, m);
		free(grp);
	}
	free(used);
	fork_list_free(forks);
	*forks = merged;
}

static bool forker_check_count(struct ts_forker *fk, struct ts_fork_list *forks)
{
	/* The result is discarded once exhausted: do not keep merging. */
	if (fk->v->ret_eval_exhausted)
		return false;
	if (forks->nr <= TS_MAX_RETURN_OUTCOMES)
		return true;
	forker_merge_forks(fk, forks);
	if (forks->nr <= TS_MAX_RETURN_OUTCOMES)
		return true;
	fk->v->ret_eval_exhausted = true;
	return false;
}

static bool forker_is_opaque_call(struct expression *ce)
{
	if (ts_get_trylock_callee(ce))
		return true;
	if (ts_is_builtin_expect_call(ce))
		return false;
	struct symbol *callee = ts_get_direct_callee(ce);
	if (!callee)
		return false;
	if (callee->builtin || (callee->ctype.modifiers & MOD_CONSTEXPR))
		return false;
	return !ts_lookup_trivial_inline_body(ce);
}

static bool sym_in_sym_vec(struct symbol **vec, unsigned int nr, struct symbol *s)
{
	for (unsigned int i = 0; i < nr; i++) {
		if (vec[i] == s)
			return true;
	}
	return false;
}

static bool forker_bind_var(struct ts_fork *f, struct symbol *vd, struct ts_range_set vals)
{
	if (ts_rs_empty(&vals)) {
		ts_rs_free(&vals);
		return false;
	}
	for (unsigned int i = 0; i < f->nr_var_ranges; i++) {
		if (f->var_ranges[i].var == vd) {
			struct ts_range_set inter = ts_rs_intersect(&f->var_ranges[i].range, &vals);
			ts_rs_free(&vals);
			ts_rs_free(&f->var_ranges[i].range);
			f->var_ranges[i].range = inter;
			return !ts_rs_empty(&f->var_ranges[i].range);
		}
	}
	if (f->nr_var_ranges == f->cap_var_ranges) {
		f->cap_var_ranges = f->cap_var_ranges ? f->cap_var_ranges * 2 : 4;
		f->var_ranges = ts_xrealloc(f->var_ranges,
					    f->cap_var_ranges * sizeof(*f->var_ranges));
	}
	f->var_ranges[f->nr_var_ranges].var = vd;
	f->var_ranges[f->nr_var_ranges].range = vals;
	f->nr_var_ranges++;
	return true;
}

static void append_syms_uniq(struct symbol ***dst, unsigned int *nr_dst,
			     struct symbol *const *src, unsigned int nr_src)
{
	for (unsigned int i = 0; i < nr_src; i++) {
		if (!sym_in_sym_vec(*dst, *nr_dst, src[i])) {
			*dst = ts_pow2_grow_buf(*dst, *nr_dst, sizeof(**dst));
			(*dst)[(*nr_dst)++] = src[i];
		}
	}
}

static void collect_expr_mod_vars(struct expression *e, struct symbol ***out,
				  unsigned int *nr_out)
{
	if (!e)
		return;
	struct symbol **tmp = NULL;
	unsigned int ntmp = 0;
	ts_scan_trylock_vars(NULL, e, NULL, NULL, &tmp, &ntmp);
	append_syms_uniq(out, nr_out, tmp, ntmp);
	free(tmp);
}

static void collect_lval_mod_vars(struct expression *lv, struct symbol ***out,
				  unsigned int *nr_out)
{
	if (!lv)
		return;
	struct symbol **tmp = NULL;
	unsigned int ntmp = 0;
	ts_collect_mod_lval_vars(lv, &tmp, &ntmp);
	append_syms_uniq(out, nr_out, tmp, ntmp);
	free(tmp);
}

static bool forker_constrain_cond_vars(struct ts_forker *fk, struct ts_fork *f,
				       struct expression *key, bool want_true,
				       bool use_state_defs,
				       struct symbol **mod_vars, unsigned int nr_mod,
				       struct symbol **extra_mod, unsigned int nr_extra_mod)
{
	if (!key)
		return true;
	struct ts_val_state cst;
	ts_val_state_init(&cst);
	if (use_state_defs) {
		for (unsigned int i = 0; i < fk->state->nr_var_ranges; i++)
			ts_val_state_set_var(&cst, fk->state->var_ranges[i].var,
					     ts_rs_clone(&fk->state->var_ranges[i].range));
		for (unsigned int i = 0; i < f->nr_var_ranges; i++)
			ts_val_state_set_var(&cst, f->var_ranges[i].var,
					     ts_rs_clone(&f->var_ranges[i].range));
		for (unsigned int i = 0; i < fk->nr_def_vars; i++) {
			if (!fk->def_vars[i].is_cur_def)
				continue;
			struct ts_fork_binding *db = fork_find_binding(f, fk->def_vars[i].def_key);
			struct ts_domain vdom;
			if (!db || !ts_domain_for_scalar(fk->def_vars[i].var, &vdom))
				continue;
			struct ts_range_set proj = ts_rs_reproject(&db->vals, &vdom);
			struct ts_range_set *cur = ts_val_state_find_var(&cst, fk->def_vars[i].var);
			if (cur) {
				struct ts_range_set inter = ts_rs_intersect(cur, &proj);
				ts_rs_free(&proj);
				proj = inter;
			}
			ts_val_state_set_var(&cst, fk->def_vars[i].var, proj);
		}
	}
	struct ts_range_eval_ctx ec = {
		.escaped = fk->v->escaped,
		.nr_escaped = fk->v->nr_escaped,
		.assume_deref_valid = true,
	};
	ts_constrain_leaf_cond(fk->a, &cst, key, want_true, &ec, 0);
	bool ok = !cst.infeasible;
	for (unsigned int i = 0; ok && i < cst.nr_var_ranges; i++) {
		struct symbol *vd = cst.var_ranges[i].var;
		if (sym_in_sym_vec(mod_vars, nr_mod, vd) ||
		    sym_in_sym_vec(extra_mod, nr_extra_mod, vd))
			continue;
		struct ts_domain vdom;
		if (!ts_domain_for_scalar(vd, &vdom))
			continue;
		struct ts_range_set full = ts_rs_full(&vdom);
		bool narrowed = !ts_rs_subset_of_set(&full, &cst.var_ranges[i].range);
		ts_rs_free(&full);
		if (!narrowed)
			continue;
		bool bound_def = false;
		if (use_state_defs) {
			for (unsigned int di = 0; ok && di < fk->nr_def_vars; di++) {
				if (!fk->def_vars[di].is_cur_def || fk->def_vars[di].var != vd)
					continue;
				struct expression *dk = fk->def_vars[di].def_key;
				struct ts_domain ddom;
				if (dk && dk->ctype && fork_find_binding(f, dk) &&
				    ts_domain_for_scalar(dk->ctype, &ddom) &&
				    ts_int_cmp(vdom.lo, ddom.lo) <= 0 &&
				    ts_int_cmp(vdom.hi, ddom.hi) >= 0) {
					bound_def = true;
					if (!forker_bind(fk, f, dk,
							 ts_rs_reproject(&cst.var_ranges[i].range,
									 &ddom)))
						ok = false;
				}
			}
		}
		if (ok && !bound_def && use_state_defs) {
			const struct ts_range_set *orig =
				ts_val_state_find_var_const(fk->state, vd);
			if (!orig || !ts_rs_eq(orig, &cst.var_ranges[i].range)) {
				if (!forker_bind_var(f, vd, ts_rs_clone(&cst.var_ranges[i].range)))
					ok = false;
			}
		}
	}
	ts_val_state_free(&cst);
	return ok;
}

static void forker_split_cond(struct ts_forker *fk, struct expression *cond, bool use_state_defs,
			      struct ts_fork_list *forks,
			      struct ts_fork_list *t_forks, struct ts_fork_list *f_forks,
			      struct symbol **t_mod, unsigned int nr_t_mod,
			      struct symbol **f_mod, unsigned int nr_f_mod)
{
	const struct ts_val_state *saved_state = fk->state;
	struct ts_val_state sub_st;
	bool used_sub = false;
	if (use_state_defs && (nr_t_mod > 0 || nr_f_mod > 0)) {
		sub_st = ts_val_state_clone(fk->state);
		if (nr_t_mod > 0)
			ts_erase_mod_vars_from_state(&sub_st, t_mod, nr_t_mod, NULL, 0);
		if (nr_f_mod > 0)
			ts_erase_mod_vars_from_state(&sub_st, f_mod, nr_f_mod, NULL, 0);
		fk->state = &sub_st;
		used_sub = true;
	}

	struct expression *key = ts_strip_noop_wrappers(cond);
	struct ts_domain cdom;
	bool has_dom = cond && cond->ctype && ts_domain_for_scalar(cond->ctype, &cdom);
	struct symbol **mod_vars = NULL;
	unsigned int nr_mod = 0;
	if (key && has_dom)
		ts_scan_trylock_vars(NULL, key, NULL, NULL, &mod_vars, &nr_mod);

	for (unsigned int i = 0; i < forks->nr; i++) {
		struct ts_fork f = forks->items[i];
		struct ts_range_set cv;
		bool has_cv = false;

		if (has_dom && forker_eval(fk, cond, &f, use_state_defs, &cv)) {
			struct ts_range_set proj = ts_rs_reproject(&cv, &cdom);
			ts_rs_free(&cv);
			cv = forker_constrain_by_state(fk, key, proj, &cdom, use_state_defs);
			has_cv = true;
		}
		bool may_t = !has_cv || ts_rs_may_be_nonzero(&cv);
		bool may_f = !has_cv || ts_rs_may_be_zero(&cv);
		if (may_t && may_f && !has_dom) {
			struct ts_fork tf = fork_clone(&f);
			fork_list_push(t_forks, tf);
			fork_list_push(f_forks, f);
			continue;
		}
		if (may_t && may_f && has_dom) {
			struct ts_range_set all = has_cv ? cv : ts_rs_full(&cdom);
			struct ts_range_set tmask = ts_rs_truth(&cdom, true);
			struct ts_range_set fmask = ts_rs_truth(&cdom, false);
			struct ts_fork tf = fork_clone(&f);
			if (forker_bind(fk, &tf, key, ts_rs_intersect(&all, &tmask)) &&
			    forker_constrain_cond_vars(fk, &tf, key, true, use_state_defs,
						       mod_vars, nr_mod, t_mod, nr_t_mod))
				fork_list_push(t_forks, tf);
			else
				fork_free(&tf);
			if (forker_bind(fk, &f, key, ts_rs_intersect(&all, &fmask)) &&
			    forker_constrain_cond_vars(fk, &f, key, false, use_state_defs,
						       mod_vars, nr_mod, f_mod, nr_f_mod))
				fork_list_push(f_forks, f);
			else
				fork_free(&f);
			ts_rs_free(&tmask);
			ts_rs_free(&fmask);
			ts_rs_free(&all);
			continue;
		}
		if (has_cv && !forker_bind(fk, &f, key, cv)) {
			fork_free(&f);
			continue;
		}
		if (may_t)
			fork_list_push(t_forks, f);
		else if (may_f)
			fork_list_push(f_forks, f);
		else
			fork_free(&f);
	}
	free(mod_vars);
	if (used_sub) {
		fk->state = saved_state;
		ts_val_state_free(&sub_st);
	}
	free(forks->items);
	forks->items = NULL;
	forks->nr = 0;
	forks->cap = 0;
}

static unsigned int lookup_call_ctx(const struct ts_verifier *v, struct expression *call,
				    unsigned int fallback);

static void forker_record_def_var(struct ts_forker *fk, struct expression *def_key,
				  struct symbol *var, bool is_cur_def)
{
	var = ts_canonical_sym(var);
	if (!def_key || !var)
		return;
	for (unsigned int i = 0; i < fk->nr_def_vars; i++) {
		if (fk->def_vars[i].def_key == def_key && fk->def_vars[i].var == var) {
			if (is_cur_def)
				fk->def_vars[i].is_cur_def = true;
			return;
		}
	}
	fk->def_vars = ts_pow2_grow_buf(fk->def_vars, fk->nr_def_vars, sizeof(*fk->def_vars));
	fk->def_vars[fk->nr_def_vars].def_key = def_key;
	fk->def_vars[fk->nr_def_vars].var = var;
	fk->def_vars[fk->nr_def_vars].is_cur_def = is_cur_def;
	fk->nr_def_vars++;
}

static bool forker_var_used_outside(const struct ts_forker *fk, struct expression *skip_ce,
				    struct symbol *target_var)
{
	target_var = ts_canonical_sym(target_var);
	if (!target_var)
		return false;

	unsigned int cap = 32, sp = 0;
	struct ts_work_item *wl = ts_xmalloc(cap * sizeof(*wl));
	struct ts_work_vis_set vis;
	work_vis_init(&vis);

	#define PUSH_U(SUB, C, US) do { \
		if (SUB) { \
			if (sp == cap) { cap *= 2; wl = ts_xrealloc(wl, cap * sizeof(*wl)); } \
			wl[sp++] = (struct ts_work_item){ (SUB), (C), (US) }; \
		} \
	} while (0)

	if (fk->root_expr)
		PUSH_U(fk->root_expr, fk->root_ctx, true);
	if (fk->cur_root && fk->cur_root != fk->root_expr)
		PUSH_U(fk->cur_root, fk->cur_root_ctx, false);
	if (fk->state) {
		for (unsigned int i = 0; i < fk->state->nr_unmat_defs; i++)
			PUSH_U(fk->state->unmat_defs[i].def_expr,
			       fk->state->unmat_defs[i].def_ctx, false);
		for (unsigned int i = 0; i < fk->state->nr_overwritten_defs; i++)
			PUSH_U(fk->state->overwritten_defs[i].def_expr,
			       fk->state->overwritten_defs[i].def_ctx, false);
		for (unsigned int i = 0; i < fk->state->nr_discarded_calls; i++) {
			struct expression *dce = fk->state->discarded_calls[i];
			PUSH_U(dce, lookup_call_ctx(fk->v, dce, fk->root_ctx), false);
		}
	}

	unsigned int steps = 4096;
	bool found = false;
	while (sp > 0) {
		struct ts_work_item it = wl[--sp];
		if (!it.e || ts_cfg_is_unevaluated(fk->v->cfg, it.e))
			continue;
		struct expression *cur = ts_strip_noop_wrappers(it.e);
		if (!cur || cur == skip_ce || ts_cfg_is_unevaluated(fk->v->cfg, cur))
			continue;
		if (!work_vis_insert(&vis, cur, it.ctx, it.use_state))
			continue;
		if (steps-- == 0) {
			found = true;
			break;
		}

		if (is_logical_op(cur) && it.use_state && fk->state &&
		    find_sc_op(fk->state, cur) >= 0) {
			PUSH_U(cur->left, it.ctx, it.use_state);
			continue;
		}
		if (cur->type == EXPR_CALL) {
			if (ts_is_unevaluated_builtin_call(cur))
				continue;
			PUSH_U(cur->fn, it.ctx, it.use_state);
			struct expression *arg;
			FOR_EACH_PTR(cur->args, arg) {
				PUSH_U(arg, it.ctx, it.use_state);
			} END_FOR_EACH_PTR(arg);
			continue;
		}
		struct expression *cl_init = get_compound_literal_init(cur);
		if (cl_init) {
			PUSH_U(cl_init, it.ctx, it.use_state);
			continue;
		}
		struct symbol *sym = NULL;
		if (ts_unwrap_direct_lval_sym(cur, &sym)) {
			struct symbol *canon = ts_canonical_sym(sym);
			if (canon == target_var) {
				found = true;
				break;
			}
			if (it.use_state && canon && fk->state) {
				const struct ts_unmat_def_entry *ud =
					find_unmat_def_const(fk->state, canon);
				if (ud) {
					PUSH_U(ud->def_expr, ud->def_ctx, false);
					continue;
				}
				if (ts_val_state_find_var_const(fk->state, canon))
					continue;
			}
			unsigned int sub_ctx = it.ctx;
			struct expression *def_e = ts_vmap_lookup_value_expr(fk->a, sym, &sub_ctx);
			if (def_e)
				PUSH_U(def_e, sub_ctx, false);
			continue;
		}
		if (cur->type == EXPR_STATEMENT) {
			PUSH_U(get_stmt_expr_last(cur), it.ctx, it.use_state);
			continue;
		}
		if (cur->type == EXPR_VALUE) {
			if (expr_ts_orig_index(cur))
				PUSH_U(expr_ts_orig_index(cur), it.ctx, it.use_state);
			if (expr_ts_orig_base(cur))
				PUSH_U(expr_ts_orig_base(cur), it.ctx, it.use_state);
			continue;
		}
		if ((cur->ts_is_member_deref || cur->ts_is_addrof ||
		     cur->ts_is_array_decay || cur->ts_is_fn_decay) &&
		    expr_ts_orig_base(cur)) {
			PUSH_U(expr_ts_orig_base(cur), it.ctx, it.use_state);
			continue;
		}
		switch (cur->type) {
		case EXPR_PREOP:
		case EXPR_POSTOP:
			PUSH_U(cur->unop, it.ctx, it.use_state);
			break;
		case EXPR_BINOP:
		case EXPR_ASSIGNMENT:
		case EXPR_COMPARE:
		case EXPR_LOGICAL:
		case EXPR_COMMA:
			PUSH_U(cur->left, it.ctx, it.use_state);
			PUSH_U(cur->right, it.ctx, it.use_state);
			break;
		case EXPR_CAST:
		case EXPR_FORCE_CAST:
		case EXPR_IMPLIED_CAST:
			PUSH_U(cur->cast_expression, it.ctx, it.use_state);
			break;
		case EXPR_CONDITIONAL:
		case EXPR_SELECT:
			PUSH_U(cur->conditional, it.ctx, it.use_state);
			if (cur->cond_true)
				PUSH_U(cur->cond_true, it.ctx, it.use_state);
			PUSH_U(cur->cond_false, it.ctx, it.use_state);
			break;
		case EXPR_SLICE:
			PUSH_U(cur->base, it.ctx, it.use_state);
			break;
		case EXPR_INITIALIZER: {
			struct expression *sub;
			FOR_EACH_PTR(cur->expr_list, sub) {
				PUSH_U(sub, it.ctx, it.use_state);
			} END_FOR_EACH_PTR(sub);
			break;
		}
		case EXPR_POS:
			PUSH_U(cur->init_expr, it.ctx, it.use_state);
			break;
		case EXPR_IDENTIFIER:
			PUSH_U(cur->ident_expression, it.ctx, it.use_state);
			break;
		case EXPR_INDEX:
			PUSH_U(cur->idx_expression, it.ctx, it.use_state);
			break;
		default:
			break;
		}
	}
	#undef PUSH_U

	free(wl);
	work_vis_free(&vis);
	return found;
}

static void forker_fork(struct ts_forker *fk, struct expression *e, unsigned int ctx_id,
			bool use_state_defs, struct ts_fork_list *forks, unsigned int depth);

static void forker_fork_with_erased(struct ts_forker *fk, struct expression *e,
				    unsigned int ctx_id, bool use_state_defs,
				    struct ts_fork_list *forks, unsigned int depth,
				    struct symbol **mod_vars, unsigned int nr_mod)
{
	if (!use_state_defs || nr_mod == 0) {
		forker_fork(fk, e, ctx_id, use_state_defs, forks, depth);
		return;
	}
	const struct ts_val_state *saved_state = fk->state;
	struct ts_val_state sub_st = ts_val_state_clone(fk->state);
	ts_erase_mod_vars_from_state(&sub_st, mod_vars, nr_mod, NULL, 0);
	fk->state = &sub_st;
	forker_fork(fk, e, ctx_id, use_state_defs, forks, depth);
	fk->state = saved_state;
	ts_val_state_free(&sub_st);
}

static void forker_fork_call(struct ts_forker *fk, struct expression *ce, unsigned int ctx_id,
			     bool use_state_defs, struct ts_fork_list *forks, unsigned int depth)
{
	unsigned int first_bind = fk->nr_bind_log;
	unsigned int n_subs = (ce->fn ? 1 : 0) + expression_list_size(ce->args);
	if (use_state_defs && n_subs > 1) {
		struct expression **sub_es = ts_xmalloc(n_subs * sizeof(*sub_es));
		struct symbol ***sub_mods = ts_xcalloc(n_subs, sizeof(*sub_mods));
		unsigned int *sub_nmods = ts_xcalloc(n_subs, sizeof(*sub_nmods));
		unsigned int idx = 0;
		bool any_mod = false;
		if (ce->fn)
			sub_es[idx++] = ce->fn;
		struct expression *arg;
		FOR_EACH_PTR(ce->args, arg) {
			sub_es[idx++] = arg;
		} END_FOR_EACH_PTR(arg);
		for (unsigned int i = 0; i < n_subs; i++) {
			ts_scan_trylock_vars(NULL, sub_es[i], NULL, NULL,
					     &sub_mods[i], &sub_nmods[i]);
			if (sub_nmods[i] > 0)
				any_mod = true;
		}
		for (unsigned int i = 0; i < n_subs; i++) {
			if (!any_mod) {
				forker_fork(fk, sub_es[i], ctx_id, use_state_defs,
					    forks, depth + 1);
				continue;
			}
			struct symbol **other = NULL;
			unsigned int n_other = 0;
			for (unsigned int k = 0; k < n_subs; k++) {
				if (k != i && sub_nmods[k] > 0)
					append_syms_uniq(&other, &n_other,
							 sub_mods[k], sub_nmods[k]);
			}
			forker_fork_with_erased(fk, sub_es[i], ctx_id, use_state_defs,
						forks, depth + 1, other, n_other);
			free(other);
		}
		for (unsigned int i = 0; i < n_subs; i++)
			free(sub_mods[i]);
		free(sub_mods);
		free(sub_nmods);
		free(sub_es);
	} else {
		if (ce->fn)
			forker_fork(fk, ce->fn, ctx_id, use_state_defs, forks, depth + 1);
		struct expression *arg;
		FOR_EACH_PTR(ce->args, arg) {
			forker_fork(fk, arg, ctx_id, use_state_defs, forks, depth + 1);
		} END_FOR_EACH_PTR(arg);
	}
	if (fk->v->ret_eval_exhausted)
		return;

	if (forker_is_opaque_call(ce)) {
		for (unsigned int i = first_bind; i < fk->nr_bind_log; i++) {
			struct expression *be = fk->bind_log[i];
			bool still_used = false;
			for (unsigned int di = 0; di < fk->nr_def_vars; di++) {
				if (fk->def_vars[di].def_key == be &&
				    forker_var_used_outside(fk, ce, fk->def_vars[di].var)) {
					still_used = true;
					break;
				}
			}
			if (!still_used)
				expr_vec_add_uniq(&fk->dead, &fk->nr_dead, be);
		}
	}

	struct symbol *callee = ts_get_trylock_callee(ce);
	if (!callee)
		return;
	struct ts_domain cdom;
	if (!ts_domain_for_scalar(ce->ctype, &cdom)) {
		fk->v->ret_eval_exhausted = true;
		return;
	}

	struct call_cap_spec {
		struct ts_cap_expr cap;
		struct ts_range_set excl_set;
		struct ts_range_set sh_set;
		struct ts_range_set mat_set;
	};
	struct call_cap_spec *cspecs = NULL;
	unsigned int n_cspecs = 0;

	bool su = fk->a->use_var_lookup;
	unsigned int sc = fk->a->lookup_ctx;
	unsigned int *sp = fk->a->lookup_ctx_ptr;
	fk->a->use_var_lookup = true;
	fk->a->lookup_ctx = lookup_call_ctx(fk->v, ce, ctx_id);
	fk->a->lookup_ctx_ptr = NULL;

	for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
		if (!ts_is_trylock_attr(at) || !ts_trylock_attr_applies_to(at, ce->ctype))
			continue;
		bool mat = ts_val_state_has_acquired(fk->state, ce, at) ||
			   ts_val_state_has_consumed(fk->state, ce, at);
		struct ts_range_set succ;
		bool got_succ = mat
			? get_mat_attr_succ_set(fk->v, fk->state, at, ce, callee, &cdom, &succ)
			: ts_get_trylock_success_set(at, &cdom, &succ);
		if (!got_succ) {
			fk->v->ret_eval_exhausted = true;
			goto restore_call;
		}
		struct ts_cap_expr *caps = NULL;
		unsigned int ncaps = 0;
		ts_get_attr_caps(fk->a, at, ce, callee, &caps, &ncaps);
		for (unsigned int k = 0; k < ncaps; k++) {
			if (ts_cap_should_ignore(&caps[k]))
				continue;
			int found = -1;
			for (unsigned int j = 0; j < n_cspecs; j++) {
				if (ts_cap_equals(&cspecs[j].cap, &caps[k])) {
					found = (int)j;
					break;
				}
			}
			if (found < 0) {
				cspecs = ts_pow2_grow_buf(cspecs, n_cspecs, sizeof(*cspecs));
				found = (int)n_cspecs++;
				cspecs[found].cap = caps[k];
				ts_rs_init(&cspecs[found].excl_set);
				ts_rs_init(&cspecs[found].sh_set);
				ts_rs_init(&cspecs[found].mat_set);
			}
			bool cap_mat = mat ||
				       ts_val_state_has_consumed_cap(fk->state, ce, at, (int)k);
			struct ts_range_set *dst = cap_mat ? &cspecs[found].mat_set
							   : (at->is_shared ? &cspecs[found].sh_set
									    : &cspecs[found].excl_set);
			struct ts_range_set u = ts_rs_union(dst, &succ);
			ts_rs_free(dst);
			*dst = u;
		}
		free(caps);
		ts_rs_free(&succ);
	}

restore_call:
	fk->a->use_var_lookup = su;
	fk->a->lookup_ctx = sc;
	fk->a->lookup_ctx_ptr = sp;

	if (fk->v->ret_eval_exhausted)
		goto cleanup_cspecs;

	const struct ts_range_set *allowed_p =
		ts_val_state_find_expr_const(fk->state, ce);
	struct ts_range_set allowed = allowed_p ? ts_rs_reproject(allowed_p, &cdom)
						: ts_rs_full(&cdom);

	struct ts_fork_list done = { 0 }, todo = { 0 };
	for (unsigned int i = 0; i < forks->nr; i++) {
		if (fork_find_binding(&forks->items[i], ce)) {
			fork_list_push(&done, forks->items[i]);
		} else if (forker_bind(fk, &forks->items[i], ce, ts_rs_clone(&allowed))) {
			fork_list_push(&todo, forks->items[i]);
		} else {
			fork_free(&forks->items[i]);
		}
	}
	free(forks->items);
	forks->items = NULL;
	forks->nr = forks->cap = 0;
	ts_rs_free(&allowed);

	if (todo.nr > 0) {
		for (unsigned int si = 0; si < n_cspecs; si++) {
			if (!ts_rs_empty(&cspecs[si].mat_set)) {
				struct ts_range_set unmat =
					ts_rs_complement(&cspecs[si].mat_set, &cdom);
				struct ts_range_set ne =
					ts_rs_intersect(&cspecs[si].excl_set, &unmat);
				struct ts_range_set ns =
					ts_rs_intersect(&cspecs[si].sh_set, &unmat);
				ts_rs_free(&unmat);
				ts_rs_free(&cspecs[si].excl_set);
				ts_rs_free(&cspecs[si].sh_set);
				cspecs[si].excl_set = ne;
				cspecs[si].sh_set = ns;
			}
			if (ts_rs_empty(&cspecs[si].excl_set) && ts_rs_empty(&cspecs[si].sh_set))
				continue;

			struct ts_range_set comp_ex = ts_rs_complement(&cspecs[si].excl_set, &cdom);
			struct ts_range_set sh_only = ts_rs_intersect(&cspecs[si].sh_set, &comp_ex);
			struct ts_range_set both = ts_rs_union(&cspecs[si].excl_set, &cspecs[si].sh_set);
			struct ts_range_set fail = ts_rs_complement(&both, &cdom);
			ts_rs_free(&comp_ex);
			ts_rs_free(&both);

			struct ts_fork_list next = { 0 };
			for (unsigned int fi = 0; fi < todo.nr; fi++) {
				const struct ts_range_set *sets[3] = {
					&cspecs[si].excl_set, &sh_only, &fail
				};
				int lks[3] = { TS_LK_EXCLUSIVE, TS_LK_SHARED, -1 };
				for (int m = 0; m < 3; m++) {
					if (ts_rs_empty(sets[m]))
						continue;
					struct ts_fork nf = fork_clone(&todo.items[fi]);
					if (!forker_bind(fk, &nf, ce, ts_rs_clone(sets[m]))) {
						fork_free(&nf);
						continue;
					}
					if (lks[m] >= 0) {
						if (nf.nr_pending == nf.cap_pending) {
							nf.cap_pending = nf.cap_pending ? nf.cap_pending * 2 : 4;
							nf.pending = ts_xrealloc(nf.pending,
									     nf.cap_pending * sizeof(*nf.pending));
						}
						nf.pending[nf.nr_pending++] = (struct ts_pending_acq){
							.cap = cspecs[si].cap,
							.lk = (enum ts_lock_kind)lks[m],
							.loc = ce->pos,
							.may_only = false,
						};
					}
					fork_list_push(&next, nf);
				}
			}
			ts_rs_free(&sh_only);
			ts_rs_free(&fail);
			fork_list_free(&todo);
			todo = next;
			if (todo.nr == 0 || !forker_check_count(fk, &todo))
				break;
		}
		for (unsigned int i = 0; i < todo.nr; i++)
			fork_list_push(&done, todo.items[i]);
		free(todo.items);
	}

	*forks = done;
	forker_check_count(fk, forks);

cleanup_cspecs:
	for (unsigned int i = 0; i < n_cspecs; i++) {
		ts_rs_free(&cspecs[i].excl_set);
		ts_rs_free(&cspecs[i].sh_set);
		ts_rs_free(&cspecs[i].mat_set);
	}
	free(cspecs);
}

static void forker_fork_decl_ref(struct ts_forker *fk, struct expression *dre, struct symbol *sym,
				 unsigned int ctx_id, bool use_state_defs,
				 struct ts_fork_list *forks, unsigned int depth)
{
	bool all_bound = true;
	for (unsigned int i = 0; i < forks->nr; i++) {
		if (!fork_find_binding(&forks->items[i], dre)) {
			all_bound = false;
			break;
		}
	}
	if (all_bound)
		return;

	struct symbol *vd = ts_canonical_sym(sym);
	struct expression *def_e = NULL;
	unsigned int def_ctx = ctx_id;

	if (use_state_defs && vd) {
		const struct ts_unmat_def_entry *ud =
			find_unmat_def_const(fk->state, vd);
		if (ud) {
			def_e = ud->def_expr;
			def_ctx = ud->def_ctx;
		} else if (ts_val_state_find_var_const(fk->state, vd)) {
			return;
		}
	}
	if (!def_e)
		def_e = ts_vmap_lookup_value_expr(fk->a, sym, &def_ctx);
	if (!def_e && !use_state_defs && vd) {
		unsigned int cur_did = ts_vmap_lookup_def_id(fk->a, vd, ctx_id);
		unsigned int root_did = ts_vmap_lookup_def_id(fk->a, vd, fk->root_ctx);
		if (cur_did != 0 && cur_did == root_did) {
			const struct ts_unmat_def_entry *ud =
				find_unmat_def_const(fk->state, vd);
			if (ud && ud->def_expr &&
			    ts_strip_noop_wrappers(ud->def_expr) != fk->cur_root) {
				def_e = ud->def_expr;
				def_ctx = ud->def_ctx;
			}
		}
	}
	if (!def_e)
		return;

	struct ts_domain def_dom, ref_dom;
	if (!ts_domain_for_scalar(def_e->ctype, &def_dom) ||
	    !ts_domain_for_scalar(dre->ctype, &ref_dom)) {
		fk->v->ret_eval_exhausted = true;
		return;
	}

	struct expression *def_key = ts_strip_noop_wrappers(def_e);
	bool is_cur_def = use_state_defs;
	if (!is_cur_def && vd) {
		const struct ts_unmat_def_entry *ud =
			find_unmat_def_const(fk->state, vd);
		if (ud && (ud->def_expr == def_e ||
			   ts_strip_noop_wrappers(ud->def_expr) == def_key))
			is_cur_def = true;
	}
	forker_record_def_var(fk, def_key, vd, is_cur_def);
	const struct ts_range_set *vr = (is_cur_def && vd)
						? ts_val_state_find_var_const(fk->state, vd)
						: NULL;
	struct ts_range_set var_c;
	bool has_vc = false;
	if (vr) {
		var_c = ts_rs_reproject(vr, &ref_dom);
		has_vc = true;
	}

	struct ts_fork_list done = { 0 }, todo = { 0 };
	for (unsigned int i = 0; i < forks->nr; i++) {
		if (fork_find_binding(&forks->items[i], def_key))
			fork_list_push(&done, forks->items[i]);
		else
			fork_list_push(&todo, forks->items[i]);
	}
	free(forks->items);
	forks->items = NULL;
	forks->nr = forks->cap = 0;

	if (todo.nr > 0) {
		forker_fork(fk, def_key, def_ctx, false, &todo, depth + 1);
		if (fk->v->ret_eval_exhausted) {
			fork_list_free(&done);
			fork_list_free(&todo);
			if (has_vc)
				ts_rs_free(&var_c);
			return;
		}
		for (unsigned int i = 0; i < todo.nr; i++) {
			struct ts_range_set dv, vals;
			if (forker_eval(fk, def_key, &todo.items[i], false, &dv)) {
				vals = ts_rs_reproject(&dv, &ref_dom);
				ts_rs_free(&dv);
			} else {
				vals = ts_rs_full(&ref_dom);
			}
			if (has_vc) {
				struct ts_range_set inter = ts_rs_intersect(&vals, &var_c);
				ts_rs_free(&vals);
				vals = inter;
			}
			struct ts_range_set dvals = ts_rs_reproject(&vals, &def_dom);
			ts_rs_free(&vals);
			if (forker_bind(fk, &todo.items[i], def_key, dvals))
				fork_list_push(&done, todo.items[i]);
			else
				fork_free(&todo.items[i]);
		}
		free(todo.items);
	}

	struct ts_fork_list next = { 0 };
	for (unsigned int i = 0; i < done.nr; i++) {
		struct ts_fork_binding *db = fork_find_binding(&done.items[i], def_key);
		struct ts_range_set vals = ts_rs_reproject(&db->vals, &ref_dom);
		if (has_vc) {
			struct ts_range_set inter = ts_rs_intersect(&vals, &var_c);
			ts_rs_free(&vals);
			vals = inter;
		}
		vals = forker_constrain_by_state(fk, dre, vals, &ref_dom, use_state_defs);
		if (forker_bind(fk, &done.items[i], dre, vals))
			fork_list_push(&next, done.items[i]);
		else
			fork_free(&done.items[i]);
	}
	free(done.items);
	if (has_vc)
		ts_rs_free(&var_c);
	*forks = next;
	forker_check_count(fk, forks);
}

static void forker_fork_pending_def(struct ts_forker *fk, struct expression *def_e,
				    unsigned int def_ctx, struct symbol *type,
				    const struct ts_range_set *allowed,
				    struct ts_fork_list *forks, bool clear_bindings)
{
	if (!def_e || forks->nr == 0 || fk->v->ret_eval_exhausted)
		return;
	struct ts_domain dom;
	if (!ts_domain_for_scalar(type, &dom)) {
		if (allowed || expr_has_unmat_trylock(fk->v, def_e, def_ctx, fk->state,
						      false, false, NULL, NULL, NULL))
			fk->v->ret_eval_exhausted = true;
		return;
	}
	struct expression *def_key = ts_strip_noop_wrappers(def_e);
	struct expression **def_calls = NULL;
	unsigned int nr_def_calls = 0;
	bool have_def_calls = false;

	struct ts_fork_list done = { 0 }, todo = { 0 };
	for (unsigned int i = 0; i < forks->nr; i++) {
		if (fork_find_binding(&forks->items[i], def_key)) {
			if (!allowed || forker_bind(fk, &forks->items[i], def_key,
						    ts_rs_reproject(allowed, &dom)))
				fork_list_push(&done, forks->items[i]);
			else
				fork_free(&forks->items[i]);
			continue;
		}
		if (!allowed) {
			if (!have_def_calls) {
				expr_has_unmat_trylock(fk->v, def_key, def_ctx, fk->state,
						       false, false, &def_calls, &nr_def_calls,
						       NULL);
				have_def_calls = true;
			}
			if (fk->v->ret_eval_exhausted) {
				free(def_calls);
				fork_list_free(&done);
				fork_list_free(&todo);
				for (unsigned int j = i; j < forks->nr; j++)
					fork_free(&forks->items[j]);
				free(forks->items);
				forks->items = NULL;
				forks->nr = forks->cap = 0;
				return;
			}
			bool all_bound = true;
			for (unsigned int k = 0; k < nr_def_calls; k++) {
				if (!fork_find_binding(&forks->items[i], def_calls[k])) {
					all_bound = false;
					break;
				}
			}
			if (all_bound) {
				fork_list_push(&done, forks->items[i]);
				continue;
			}
		}
		fork_list_push(&todo, forks->items[i]);
	}
	free(def_calls);
	free(forks->items);
	forks->items = NULL;
	forks->nr = forks->cap = 0;

	if (todo.nr == 0) {
		*forks = done;
		return;
	}

	struct expression *saved_cur_root = fk->cur_root;
	unsigned int saved_cur_root_ctx = fk->cur_root_ctx;
	fk->cur_root = def_key;
	fk->cur_root_ctx = def_ctx;
	forker_fork(fk, def_key, def_ctx, false, &todo, 0);
	fk->cur_root = saved_cur_root;
	fk->cur_root_ctx = saved_cur_root_ctx;
	if (fk->v->ret_eval_exhausted) {
		fork_list_free(&done);
		fork_list_free(&todo);
		return;
	}

	for (unsigned int i = 0; i < todo.nr; i++) {
		struct ts_range_set dv, vals;
		if (forker_eval(fk, def_key, &todo.items[i], false, &dv)) {
			vals = ts_rs_reproject(&dv, &dom);
			ts_rs_free(&dv);
		} else {
			vals = ts_rs_full(&dom);
		}
		if (allowed) {
			struct ts_range_set pa = ts_rs_reproject(allowed, &dom);
			struct ts_range_set inter = ts_rs_intersect(&vals, &pa);
			ts_rs_free(&pa);
			ts_rs_free(&vals);
			vals = inter;
		}
		if (forker_bind(fk, &todo.items[i], def_key, vals))
			fork_list_push(&done, todo.items[i]);
		else
			fork_free(&todo.items[i]);
	}
	free(todo.items);

	if (clear_bindings) {
		fk->nr_bind_log = 0;
		fk->nr_dead = 0;
		fk->nr_shadowed = 0;
		fk->nr_def_vars = 0;
		for (unsigned int i = 0; i < done.nr; i++) {
			for (unsigned int k = 0; k < done.items[i].nr_bindings; k++)
				ts_rs_free(&done.items[i].bindings[k].vals);
			free(done.items[i].bindings);
			done.items[i].bindings = NULL;
			done.items[i].nr_bindings = 0;
			done.items[i].cap_bindings = 0;
		}
	}
	*forks = done;
	forker_check_count(fk, forks);
}

static void forker_fork(struct ts_forker *fk, struct expression *e, unsigned int ctx_id,
			bool use_state_defs, struct ts_fork_list *forks, unsigned int depth)
{
	if (!e || forks->nr == 0 || fk->v->ret_eval_exhausted ||
	    ts_cfg_is_unevaluated(fk->v->cfg, e))
		return;
	if (fk->v->ret_eval_steps == 0 || depth > TS_MAX_CONSTRAIN_DEPTH) {
		fk->v->ret_eval_exhausted = true;
		return;
	}
	fk->v->ret_eval_steps--;

	struct expression *cur = ts_strip_noop_wrappers(e);
	if (!cur || ts_cfg_is_unevaluated(fk->v->cfg, cur))
		return;

	bool has_tl = expr_has_unmat_trylock(fk->v, cur, ctx_id, fk->state,
					     use_state_defs, true, NULL, NULL, NULL);
	if (!has_tl && use_state_defs)
		return;

	if (cur->type == EXPR_CALL) {
		if (ts_is_unevaluated_builtin_call(cur))
			return;
		if (has_tl && !ts_get_trylock_callee(cur))
			expr_vec_add_uniq(&fk->shadowed, &fk->nr_shadowed, cur);
		if (ts_is_builtin_expect_call(cur) && cur->args) {
			forker_fork(fk, first_expression(cur->args), ctx_id, use_state_defs,
				    forks, depth + 1);
			return;
		}
		forker_fork_call(fk, cur, ctx_id, use_state_defs, forks, depth);
		return;
	}

	struct expression *cl_init = get_compound_literal_init(cur);
	if (cl_init) {
		forker_fork(fk, cl_init, ctx_id, use_state_defs, forks, depth + 1);
		return;
	}

	struct symbol *sym = NULL;
	if (ts_unwrap_direct_lval_sym(cur, &sym)) {
		forker_fork_decl_ref(fk, cur, sym, ctx_id, use_state_defs, forks, depth);
		return;
	}

	if (is_logical_op(cur) && use_state_defs && find_sc_op(fk->state, cur) >= 0) {
		forker_fork(fk, cur->left, ctx_id, use_state_defs, forks, depth + 1);
		return;
	}

	if (has_tl)
		expr_vec_add_uniq(&fk->shadowed, &fk->nr_shadowed, cur);

	if (cur->type == EXPR_COMMA) {
		forker_fork(fk, cur->right, ctx_id, use_state_defs, forks, depth + 1);
		return;
	}
	if (cur->type == EXPR_ASSIGNMENT && cur->op == '=') {
		unsigned int rhs_ctx = ctx_id;
		struct symbol *lhs_sym = NULL;
		if (ts_unwrap_direct_lval_sym(cur->left, &lhs_sym)) {
			unsigned int c = ctx_id;
			struct expression *def = ts_vmap_lookup_value_expr(fk->v->a, lhs_sym, &c);
			if (def && ts_strip_noop_wrappers(def) == ts_strip_noop_wrappers(cur->right))
				rhs_ctx = c;
		}
		bool rhs_use_state = (rhs_ctx == ctx_id) ? use_state_defs : false;
		if (rhs_use_state) {
			struct symbol **lmod = NULL;
			unsigned int nlmod = 0;
			collect_lval_mod_vars(cur->left, &lmod, &nlmod);
			collect_expr_mod_vars(cur->left, &lmod, &nlmod);
			forker_fork_with_erased(fk, cur->right, rhs_ctx, rhs_use_state,
						forks, depth + 1, lmod, nlmod);
			free(lmod);
		} else {
			forker_fork(fk, cur->right, rhs_ctx, rhs_use_state, forks, depth + 1);
		}
		return;
	}

	if (is_logical_op(cur) && has_tl) {
		bool is_and = (cur->op == SPECIAL_LOGICAL_AND);
		bool known_true = false, known_false = false;
		if (use_state_defs && fk->state) {
			const struct ts_range_set *cer = ts_val_state_find_expr_const(fk->state, cur);
			if (cer) {
				bool may0 = ts_rs_may_be_zero(cer);
				bool maynz = ts_rs_may_be_nonzero(cer);
				known_true = !may0 && maynz;
				known_false = may0 && !maynz;
			}
		}
		bool force_both = (is_and && known_true) || (!is_and && known_false);
		bool force_rhs = known_true || known_false;
		struct symbol **rmod = NULL;
		unsigned int nrmod = 0;
		if (use_state_defs)
			collect_expr_mod_vars(cur->right, &rmod, &nrmod);
		if (force_both) {
			const struct ts_val_state *saved_state = fk->state;
			struct ts_val_state lst = ts_val_state_clone(fk->state);
			struct ts_range_eval_ctx ec = {
				.escaped = fk->a->vmap.escaped_vars,
				.nr_escaped = fk->a->vmap.nr_escaped,
			};
			if (nrmod > 0)
				ts_erase_mod_vars_from_state(&lst, rmod, nrmod, NULL, 0);
			ts_constrain_leaf_cond(fk->a, &lst, cur->left, known_true, &ec, 0);
			if (lst.infeasible) {
				for (unsigned int i = 0; i < forks->nr; i++)
					fork_free(&forks->items[i]);
				free(forks->items);
				forks->items = NULL;
				forks->nr = forks->cap = 0;
			} else {
				fk->state = &lst;
				forker_fork(fk, cur->left, ctx_id, use_state_defs, forks, depth + 1);
				fk->state = saved_state;
			}
			ts_val_state_free(&lst);
		} else {
			forker_fork_with_erased(fk, cur->left, ctx_id, use_state_defs, forks, depth + 1,
						rmod, nrmod);
		}
		if (fk->v->ret_eval_exhausted) {
			free(rmod);
			return;
		}
		struct ts_fork_list tf = { 0 }, ff = { 0 };
		forker_split_cond(fk, cur->left, use_state_defs, forks, &tf, &ff,
				  is_and ? rmod : NULL, is_and ? nrmod : 0,
				  is_and ? NULL : rmod, is_and ? 0 : nrmod);
		free(rmod);
		struct ts_fork_list *eval_rhs = is_and ? &tf : &ff;
		struct ts_fork_list *skip_rhs = is_and ? &ff : &tf;
		if (force_both) {
			for (unsigned int i = 0; i < skip_rhs->nr; i++)
				fork_free(&skip_rhs->items[i]);
			free(skip_rhs->items);
			skip_rhs->items = NULL;
			skip_rhs->nr = skip_rhs->cap = 0;
		}
		if (force_rhs && eval_rhs->nr > 0) {
			const struct ts_val_state *saved_state = fk->state;
			struct ts_val_state rst = ts_val_state_clone(fk->state);
			struct ts_range_eval_ctx ec = {
				.escaped = fk->a->vmap.escaped_vars,
				.nr_escaped = fk->a->vmap.nr_escaped,
			};
			ts_constrain_leaf_cond(fk->a, &rst, cur->right, known_true, &ec, 0);
			if (rst.infeasible) {
				for (unsigned int i = 0; i < eval_rhs->nr; i++)
					fork_free(&eval_rhs->items[i]);
				free(eval_rhs->items);
				eval_rhs->items = NULL;
				eval_rhs->nr = eval_rhs->cap = 0;
			} else {
				fk->state = &rst;
				forker_fork(fk, cur->right, ctx_id, use_state_defs, eval_rhs, depth + 1);
				fk->state = saved_state;
			}
			ts_val_state_free(&rst);
		} else {
			forker_fork(fk, cur->right, ctx_id, use_state_defs, eval_rhs, depth + 1);
		}
		for (unsigned int i = 0; i < eval_rhs->nr; i++)
			fork_list_push(skip_rhs, eval_rhs->items[i]);
		free(eval_rhs->items);
		*forks = *skip_rhs;
		forker_check_count(fk, forks);
		return;
	}

	if ((cur->type == EXPR_CONDITIONAL || cur->type == EXPR_SELECT) && has_tl) {
		struct symbol **tmod = NULL, **fmod = NULL, **arm_mod = NULL;
		unsigned int ntmod = 0, nfmod = 0, n_arm = 0;
		if (use_state_defs) {
			collect_expr_mod_vars(cur->cond_true, &tmod, &ntmod);
			collect_expr_mod_vars(cur->cond_false, &fmod, &nfmod);
			append_syms_uniq(&arm_mod, &n_arm, tmod, ntmod);
			append_syms_uniq(&arm_mod, &n_arm, fmod, nfmod);
		}
		forker_fork_with_erased(fk, cur->conditional, ctx_id, use_state_defs,
					forks, depth + 1, arm_mod, n_arm);
		free(arm_mod);
		if (fk->v->ret_eval_exhausted) {
			free(tmod);
			free(fmod);
			return;
		}
		struct ts_fork_list tf = { 0 }, ff = { 0 };
		forker_split_cond(fk, cur->conditional, use_state_defs, forks, &tf, &ff,
				  tmod, ntmod, fmod, nfmod);
		free(tmod);
		free(fmod);
		if (cur->cond_true)
			forker_fork(fk, cur->cond_true, ctx_id, use_state_defs, &tf, depth + 1);
		forker_fork(fk, cur->cond_false, ctx_id, use_state_defs, &ff, depth + 1);
		for (unsigned int i = 0; i < ff.nr; i++)
			fork_list_push(&tf, ff.items[i]);
		free(ff.items);
		*forks = tf;
		forker_check_count(fk, forks);
		return;
	}

	if (cur->type == EXPR_STATEMENT) {
		if (!use_state_defs) {
			struct expression *inner = ts_extract_pure_stmt_expr(cur);
			if (inner) {
				forker_fork(fk, inner, ctx_id, use_state_defs, forks, depth + 1);
				return;
			}
		}
		struct expression *last = get_stmt_expr_last(cur);
		struct ts_domain dom;
		if (!last || !ts_domain_for_scalar(cur->ctype, &dom)) {
			if (has_tl)
				fk->v->ret_eval_exhausted = true;
			return;
		}
		forker_fork(fk, last, ctx_id, use_state_defs, forks, depth + 1);
		if (fk->v->ret_eval_exhausted)
			return;
		struct ts_fork_list next = { 0 };
		for (unsigned int i = 0; i < forks->nr; i++) {
			struct ts_range_set ev, vals;
			if (forker_eval(fk, last, &forks->items[i], use_state_defs, &ev)) {
				vals = ts_rs_reproject(&ev, &dom);
				ts_rs_free(&ev);
			} else {
				vals = ts_rs_full(&dom);
			}
			vals = forker_constrain_by_state(fk, cur, vals, &dom, use_state_defs);
			if (forker_bind(fk, &forks->items[i], cur, vals))
				fork_list_push(&next, forks->items[i]);
			else
				fork_free(&forks->items[i]);
		}
		free(forks->items);
		*forks = next;
		return;
	}

	/* Recurse on subexpressions */
	if (cur->type == EXPR_VALUE) {
		if (expr_ts_orig_base(cur))
			forker_fork(fk, expr_ts_orig_base(cur), ctx_id, use_state_defs,
				    forks, depth + 1);
		if (expr_ts_orig_index(cur))
			forker_fork(fk, expr_ts_orig_index(cur), ctx_id, use_state_defs,
				    forks, depth + 1);
		return;
	}
	if ((cur->ts_is_member_deref || cur->ts_is_addrof ||
	     cur->ts_is_array_decay || cur->ts_is_fn_decay) &&
	    expr_ts_orig_base(cur)) {
		forker_fork(fk, expr_ts_orig_base(cur), ctx_id, use_state_defs, forks, depth + 1);
		return;
	}
	switch (cur->type) {
	case EXPR_PREOP:
	case EXPR_POSTOP:
		forker_fork(fk, cur->unop, ctx_id, use_state_defs, forks, depth + 1);
		break;
	case EXPR_BINOP:
	case EXPR_ASSIGNMENT:
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
		if (use_state_defs) {
			struct symbol **lmod = NULL, **rmod = NULL;
			unsigned int nlmod = 0, nrmod = 0;
			if (cur->type == EXPR_ASSIGNMENT)
				collect_lval_mod_vars(cur->left, &lmod, &nlmod);
			collect_expr_mod_vars(cur->left, &lmod, &nlmod);
			collect_expr_mod_vars(cur->right, &rmod, &nrmod);
			forker_fork_with_erased(fk, cur->left, ctx_id, use_state_defs,
						forks, depth + 1, rmod, nrmod);
			forker_fork_with_erased(fk, cur->right, ctx_id, use_state_defs,
						forks, depth + 1, lmod, nlmod);
			free(lmod);
			free(rmod);
		} else {
			forker_fork(fk, cur->left, ctx_id, use_state_defs, forks, depth + 1);
			forker_fork(fk, cur->right, ctx_id, use_state_defs, forks, depth + 1);
		}
		break;
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		forker_fork(fk, cur->cast_expression, ctx_id, use_state_defs, forks, depth + 1);
		break;
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		forker_fork(fk, cur->conditional, ctx_id, use_state_defs, forks, depth + 1);
		if (cur->cond_true)
			forker_fork(fk, cur->cond_true, ctx_id, use_state_defs, forks, depth + 1);
		forker_fork(fk, cur->cond_false, ctx_id, use_state_defs, forks, depth + 1);
		break;
	case EXPR_SLICE:
		forker_fork(fk, cur->base, ctx_id, use_state_defs, forks, depth + 1);
		break;
	case EXPR_INITIALIZER: {
		struct expression *sub;
		FOR_EACH_PTR(cur->expr_list, sub) {
			forker_fork(fk, sub, ctx_id, use_state_defs, forks, depth + 1);
		} END_FOR_EACH_PTR(sub);
		break;
	}
	case EXPR_POS:
		forker_fork(fk, cur->init_expr, ctx_id, use_state_defs, forks, depth + 1);
		break;
	case EXPR_IDENTIFIER:
		forker_fork(fk, cur->ident_expression, ctx_id, use_state_defs, forks, depth + 1);
		break;
	case EXPR_INDEX:
		forker_fork(fk, cur->idx_expression, ctx_id, use_state_defs, forks, depth + 1);
		break;
	default:
		break;
	}
}

static void mark_non_acquiring_def_consumed(struct ts_verifier *v, struct ts_val_state *state,
					    struct expression *def_expr, unsigned int def_ctx,
					    const struct ts_fork_list *forks);

static bool trylock_def_may_acquire(struct ts_verifier *v, const struct ts_val_state *state,
				    struct expression *def_e, unsigned int def_ctx,
				    struct symbol *type, const struct ts_range_set *allowed,
				    struct ts_val_state *consume_dst)
{
	if (state->infeasible)
		return false;
	struct ts_domain dom;
	if (!ts_domain_for_scalar(type, &dom) || v->in_ret_eval)
		return true;

	unsigned int saved_ret_ctx = v->cur_ret_ctx;
	v->ret_eval_steps = TS_MAX_RETURN_EVAL_STEPS;
	v->ret_scan_steps = TS_MAX_TRYLOCK_SCAN_STEPS;
	v->in_ret_eval = true;
	v->cur_ret_ctx = def_ctx;
	v->ret_eval_exhausted = false;

	struct ts_forker fk = {
		.v = v,
		.a = v->a,
		.state = state,
		.root_expr = def_e,
		.root_ctx = def_ctx,
	};
	struct ts_fork_list forks = { 0 };
	fork_list_push(&forks, (struct ts_fork){ 0 });
	forker_fork_pending_def(&fk, def_e, def_ctx, type, allowed, &forks, false);

	bool may = v->ret_eval_exhausted;
	if (!may) {
		for (unsigned int i = 0; i < forks.nr; i++) {
			if (forks.items[i].nr_pending > 0 ||
			    !ts_fset_is_empty(v->a, &forks.items[i].lockset)) {
				may = true;
				break;
			}
		}
	}

	free(fk.shadowed);
	free(fk.bind_log);
	free(fk.dead);
	free(fk.def_vars);
	v->ret_eval_steps = 0;
	v->ret_scan_steps = 0;
	v->in_ret_eval = false;
	v->cur_ret_ctx = saved_ret_ctx;
	v->ret_eval_exhausted = false;

	if (!may && consume_dst && forks.nr > 0)
		mark_non_acquiring_def_consumed(v, consume_dst, def_e, def_ctx, &forks);

	fork_list_free(&forks);
	return may;
}

/* ========================================================================
 * Scope Pruning & Statement Value-State Updates
 * ======================================================================== */

static bool expr_uncond_uses_any_var(const struct ts_verifier *v, struct expression *e,
				     struct symbol **vars, unsigned int nr_vars, int depth)
{
	if (!e || nr_vars == 0 || depth > 128 || ts_cfg_is_unevaluated(v->cfg, e))
		return false;
	e = ts_strip_noop_wrappers(e);
	if (!e || ts_cfg_is_unevaluated(v->cfg, e))
		return false;

	struct expression *cl_init = get_compound_literal_init(e);
	if (cl_init)
		return expr_uncond_uses_any_var(v, cl_init, vars, nr_vars, depth + 1);

	struct symbol *sym = NULL;
	if (ts_unwrap_direct_lval_sym(e, &sym)) {
		sym = ts_canonical_sym(sym);
		for (unsigned int i = 0; i < nr_vars; i++) {
			if (vars[i] == sym)
				return true;
		}
		return false;
	}
	if (e->type == EXPR_COMMA || (e->type == EXPR_ASSIGNMENT && e->op == '='))
		return expr_uncond_uses_any_var(v, e->right, vars, nr_vars, depth + 1);
	if (is_logical_op(e))
		return expr_uncond_uses_any_var(v, e->left, vars, nr_vars, depth + 1);
	if (e->type == EXPR_CONDITIONAL || e->type == EXPR_SELECT)
		return expr_uncond_uses_any_var(v, e->conditional, vars, nr_vars, depth + 1);
	if (e->type == EXPR_STATEMENT) {
		struct expression *inner = ts_extract_pure_stmt_expr(e);
		if (inner)
			return expr_uncond_uses_any_var(v, inner, vars, nr_vars, depth + 1);
		return expr_uncond_uses_any_var(v, get_stmt_expr_last(e), vars, nr_vars, depth + 1);
	}
	if (e->type == EXPR_CALL) {
		if (ts_is_unevaluated_builtin_call(e))
			return false;
		if (ts_is_builtin_expect_call(e) && e->args)
			return expr_uncond_uses_any_var(v, first_expression(e->args),
							vars, nr_vars, depth + 1);
		if (expr_uncond_uses_any_var(v, e->fn, vars, nr_vars, depth + 1))
			return true;
		struct expression *arg;
		FOR_EACH_PTR(e->args, arg) {
			if (expr_uncond_uses_any_var(v, arg, vars, nr_vars, depth + 1))
				return true;
		} END_FOR_EACH_PTR(arg);
		return false;
	}
	if (e->type == EXPR_VALUE)
		return (expr_ts_orig_base(e) &&
			expr_uncond_uses_any_var(v, expr_ts_orig_base(e), vars, nr_vars,
						 depth + 1)) ||
		       (expr_ts_orig_index(e) &&
			expr_uncond_uses_any_var(v, expr_ts_orig_index(e), vars, nr_vars,
						 depth + 1));
	if ((e->ts_is_member_deref || e->ts_is_addrof ||
	     e->ts_is_array_decay || e->ts_is_fn_decay) &&
	    expr_ts_orig_base(e))
		return expr_uncond_uses_any_var(v, expr_ts_orig_base(e), vars, nr_vars,
						depth + 1);
	switch (e->type) {
	case EXPR_PREOP:
	case EXPR_POSTOP:
		return expr_uncond_uses_any_var(v, e->unop, vars, nr_vars, depth + 1);
	case EXPR_BINOP:
	case EXPR_ASSIGNMENT:
	case EXPR_COMPARE:
		return expr_uncond_uses_any_var(v, e->left, vars, nr_vars, depth + 1) ||
		       expr_uncond_uses_any_var(v, e->right, vars, nr_vars, depth + 1);
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		return expr_uncond_uses_any_var(v, e->cast_expression, vars, nr_vars, depth + 1);
	case EXPR_SLICE:
		return expr_uncond_uses_any_var(v, e->base, vars, nr_vars, depth + 1);
	case EXPR_INITIALIZER: {
		struct expression *sub;
		FOR_EACH_PTR(e->expr_list, sub) {
			if (expr_uncond_uses_any_var(v, sub, vars, nr_vars, depth + 1))
				return true;
		} END_FOR_EACH_PTR(sub);
		return false;
	}
	case EXPR_POS:
		return expr_uncond_uses_any_var(v, e->init_expr, vars, nr_vars, depth + 1);
	case EXPR_IDENTIFIER:
		return expr_uncond_uses_any_var(v, e->ident_expression, vars, nr_vars, depth + 1);
	case EXPR_INDEX:
		return expr_uncond_uses_any_var(v, e->idx_expression, vars, nr_vars, depth + 1);
	default:
		return false;
	}
}

static void mark_non_acquiring_def_consumed(struct ts_verifier *v, struct ts_val_state *state,
					    struct expression *def_expr, unsigned int def_ctx,
					    const struct ts_fork_list *forks)
{
	if (!forks || forks->nr == 0)
		return;
	struct expression **calls = NULL;
	unsigned int ncalls = 0;
	bool exhausted = false;
	expr_has_unmat_trylock(v, def_expr, def_ctx, state, false, false, &calls, &ncalls,
			       &exhausted);
	if (!exhausted) {
		for (unsigned int ci = 0; ci < ncalls; ci++) {
			struct expression *ce = ts_strip_noop_wrappers(calls[ci]);
			struct symbol *callee = ce ? ts_get_trylock_callee(ce) : NULL;
			struct ts_domain cdom;
			if (!callee || !ts_domain_for_scalar(ce->ctype, &cdom))
				continue;
			for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
				if (!ts_is_trylock_attr(at) ||
				    !ts_trylock_attr_applies_to(at, ce->ctype))
					continue;
				if (ts_val_state_has_acquired(state, ce, at) ||
				    ts_val_state_has_consumed(state, ce, at))
					continue;
				struct ts_range_set succ;
				if (!ts_get_trylock_success_set(at, &cdom, &succ))
					continue;
				bool all_disjoint = true;
				for (unsigned int fi = 0; fi < forks->nr; fi++) {
					const struct ts_fork_binding *fb =
						fork_find_binding_const(&forks->items[fi], ce);
					if (!fb) {
						all_disjoint = false;
						break;
					}
					struct ts_range_set proj = ts_rs_reproject(&fb->vals, &cdom);
					bool overlaps = ts_rs_intersects_set(&proj, &succ);
					ts_rs_free(&proj);
					if (overlaps) {
						all_disjoint = false;
						break;
					}
				}
				ts_rs_free(&succ);
				if (all_disjoint)
					ts_val_state_add_consumed(state, ce, at);
			}
		}
	}
	free(calls);
}

static void retire_var_def(struct ts_verifier *v, struct ts_val_state *state,
			   struct symbol *vd, struct expression *new_rhs,
			   unsigned int stmt_ctx)
{
	vd = ts_canonical_sym(vd);
	struct ts_unmat_def_entry *ud = find_unmat_def(state, vd);
	if (!ud)
		return;
	struct expression *def_expr = ud->def_expr;
	unsigned int def_ctx = ud->def_ctx;
	struct ts_range_set *vr = ts_val_state_find_var(state, vd);

	if (new_rhs && !vr) {
		/*
		 * Only skip retiring vd's old def when new_rhs unconditionally
		 * evaluates a variable sharing def_expr in value position AND
		 * vmap at stmt_ctx still resolves that variable (not a PHI),
		 * so the downstream def_expr expansion can still reach def_expr.
		 */
		struct symbol **same_vars = NULL;
		unsigned int nr_same = 0, cap_same = 0;
		for (unsigned int i = 0; i < state->nr_unmat_defs; i++) {
			if (state->unmat_defs[i].def_expr == def_expr) {
				unsigned int c = stmt_ctx;
				if (!ts_vmap_lookup_value_expr(v->a, state->unmat_defs[i].var, &c))
					continue;
				if (nr_same == cap_same) {
					cap_same = cap_same ? cap_same * 2 : 4;
					same_vars = ts_xrealloc(same_vars,
							    cap_same * sizeof(*same_vars));
				}
				same_vars[nr_same++] = state->unmat_defs[i].var;
			}
		}
		bool refd = nr_same > 0 &&
			    expr_uncond_uses_any_var(v, new_rhs, same_vars, nr_same, 0);
		free(same_vars);
		if (refd)
			return;
	}

	struct ts_range_set allowed;
	bool has_allowed = false;
	if (vr) {
		allowed = ts_rs_clone(vr);
		has_allowed = true;
	}
	erase_unmat_def(state, vd);

	if (trylock_def_may_acquire(v, state, def_expr, def_ctx, vd,
				    has_allowed ? &allowed : NULL, state)) {
		struct ts_overwritten_def od = {
			.def_expr = def_expr,
			.def_ctx = def_ctx,
			.type = vd,
			.has_allowed = has_allowed,
			.allowed = has_allowed ? allowed : (struct ts_range_set){ 0 },
			.from_earlier_iter = false,
		};
		ts_val_state_add_overwritten(state, od, true);
	} else if (has_allowed) {
		ts_rs_free(&allowed);
	}
}

static bool is_ancestor_of(const struct ts_cfg *cfg, const void *anc, const void *rep)
{
	const void *cur = rep;
	for (int guard = 0; guard < 128 && cur; guard++) {
		if (cur == anc)
			return true;
		bool p_is_stmt = false;
		cur = ts_cfg_get_parent(cfg, cur, &p_is_stmt);
	}
	return false;
}

static bool is_inside_stmt_expr(const struct ts_cfg *cfg, const void *node)
{
	const void *cur = node;
	for (int guard = 0; guard < 128 && cur; guard++) {
		bool p_is_stmt = false;
		void *p = ts_cfg_get_parent(cfg, cur, &p_is_stmt);
		if (!p)
			return false;
		if (!p_is_stmt && ((struct expression *)p)->type == EXPR_STATEMENT)
			return true;
		cur = p;
	}
	return false;
}

static void prune_sc_ops_under(const struct ts_cfg *cfg, struct ts_val_state *state,
			       const void *anc)
{
	if (!anc)
		return;
	for (unsigned int i = 0; i < state->nr_sc_ops; ) {
		if (is_ancestor_of(cfg, anc, state->sc_ops[i].expr)) {
			state->sc_ops[i] = state->sc_ops[--state->nr_sc_ops];
			continue;
		}
		i++;
	}
}

static bool var_in_scope(const struct ts_cfg *cfg, struct symbol *vd, const void *rep)
{
	bool is_expr = false;
	void *scope = ts_cfg_get_var_scope(cfg, vd, &is_expr);
	if (!scope || is_ancestor_of(cfg, scope, rep))
		return true;
	if (is_expr && ((struct expression *)scope)->type == EXPR_STATEMENT) {
		/* Keep if enclosing expression still contains rep */
		void *top = scope;
		for (int g = 0; g < 64; g++) {
			bool pis = false;
			void *p = ts_cfg_get_parent(cfg, top, &pis);
			if (!p)
				break;
			if (!pis || ((struct statement *)p)->type == STMT_RETURN) {
				top = p;
				continue;
			}
			break;
		}
		if (is_ancestor_of(cfg, top, rep))
			return true;
	}
	return false;
}

static void prune_out_of_scope_vars(struct ts_verifier *v, struct ts_val_state *state,
				    const struct ts_cfg_block *b)
{
	if (state->infeasible ||
	    (state->nr_var_ranges == 0 && state->nr_unmat_defs == 0 &&
	     state->nr_deref_nonnull == 0))
		return;
	const void *rep = NULL;
	for (unsigned int ei = 0; ei < b->nr_elems; ei++) {
		if (b->elems[ei].kind == TS_ELEM_CLEANUP)
			continue;
		if (b->elems[ei].expr) {
			rep = b->elems[ei].expr;
			break;
		}
		if (b->elems[ei].stmt) {
			rep = b->elems[ei].stmt;
			break;
		}
	}
	if (!rep)
		rep = b->term_stmt ? (const void *)b->term_stmt : (const void *)b->term_cond;
	if (!rep)
		return;

	/* Collect dead vars from unmat_defs first (retire before erasing range) */
	struct symbol **dead_defs = NULL;
	unsigned int nr_dead_defs = 0;
	for (unsigned int i = 0; i < state->nr_unmat_defs; i++) {
		struct symbol *vd = state->unmat_defs[i].var;
		if (var_in_scope(v->cfg, vd, rep))
			continue;
		dead_defs = ts_pow2_grow_buf(dead_defs, nr_dead_defs, sizeof(*dead_defs));
		dead_defs[nr_dead_defs++] = vd;
	}
	for (unsigned int i = 0; i < nr_dead_defs; i++)
		retire_var_def(v, state, dead_defs[i], NULL, 0);
	free(dead_defs);

	for (unsigned int i = 0; i < state->nr_var_ranges; ) {
		struct symbol *vd = state->var_ranges[i].var;
		if (!var_in_scope(v->cfg, vd, rep)) {
			ts_val_state_erase_deref_nonnull(state, vd);
			ts_rs_free(&state->var_ranges[i].range);
			state->var_ranges[i] = state->var_ranges[--state->nr_var_ranges];
			continue;
		}
		i++;
	}

	for (unsigned int i = 0; i < state->nr_deref_nonnull; ) {
		struct symbol *vd = state->deref_nonnull[i];
		if (!var_in_scope(v->cfg, vd, rep)) {
			state->deref_nonnull[i] =
				state->deref_nonnull[--state->nr_deref_nonnull];
			continue;
		}
		i++;
	}
}

static void update_var_from_expr(struct ts_verifier *v, struct ts_val_state *state,
				 struct symbol *vd, struct expression *rhs, unsigned int stmt_ctx)
{
	vd = ts_canonical_sym(vd);

	if (!ts_is_trackable_local_var(vd, v->escaped, v->nr_escaped) || !rhs) {
		retire_var_def(v, state, vd, NULL, 0);
		ts_val_state_erase_deref_nonnull(state, vd);
		ts_val_state_erase_var(state, vd);
		return;
	}

	struct symbol *src_vd = ts_extract_trackable_var(rhs, v->escaped, v->nr_escaped);
	if (!src_vd) {
		struct expression *se = ts_strip_noop_wrappers(rhs);
		while (se && (se->type == EXPR_CAST || se->type == EXPR_FORCE_CAST ||
			      se->type == EXPR_IMPLIED_CAST) &&
		       ts_is_value_preserving_cast(se))
			se = ts_strip_noop_wrappers(se->cast_expression);
		if (se && se->type == EXPR_STATEMENT) {
			struct expression *last = get_stmt_expr_last(se);
			if (last && se->ctype && last->ctype) {
				struct ts_domain sdom, ldom;
				if (ts_domain_for_scalar(se->ctype, &sdom) &&
				    ts_domain_for_scalar(last->ctype, &ldom) &&
				    ts_int_cmp(sdom.lo, ldom.lo) <= 0 &&
				    ts_int_cmp(sdom.hi, ldom.hi) >= 0)
					src_vd = ts_extract_trackable_var(last, v->escaped,
									  v->nr_escaped);
			}
		}
	}
	bool src_deref = src_vd && ts_val_state_has_deref_nonnull(state, src_vd);

	bool has_new_unmat = false;
	struct expression *new_def_expr = NULL;
	unsigned int new_def_ctx = 0;
	struct ts_unmat_def_entry *src_ud = src_vd ? find_unmat_def(state, src_vd) : NULL;
	if (src_ud) {
		has_new_unmat = true;
		new_def_expr = src_ud->def_expr;
		new_def_ctx = src_ud->def_ctx;
	} else if (expr_has_unmat_trylock(v, rhs, stmt_ctx, state, true, false,
					  NULL, NULL, NULL)) {
		has_new_unmat = true;
		new_def_expr = rhs;
		new_def_ctx = stmt_ctx;
	}

	struct ts_domain vdom;
	struct ts_range_eval_ctx ec = { .escaped = v->escaped, .nr_escaped = v->nr_escaped };
	struct ts_range_set new_range;
	ts_rs_init(&new_range);
	bool has_new_range = false;
	if (ts_domain_for_scalar(vd, &vdom)) {
		struct ts_range_set r;
		if (ts_eval_pure_expr_range(v->a, rhs, state, &ec, 0, &r)) {
			new_range = ts_rs_reproject(&r, &vdom);
			ts_rs_free(&r);
			has_new_range = true;
		}
	}

	if (src_vd != vd)
		retire_var_def(v, state, vd, has_new_unmat ? rhs : NULL, stmt_ctx);

	ts_val_state_erase_deref_nonnull(state, vd);
	if (src_deref)
		ts_val_state_add_deref_nonnull(state, vd);

	if (has_new_unmat)
		set_unmat_def(state, vd, new_def_expr, new_def_ctx);

	if (has_new_range)
		ts_val_state_set_var(state, vd, new_range);
	else
		ts_val_state_erase_var(state, vd);
}

static void invalidate_compound_lval(struct ts_verifier *v, struct ts_val_state *state,
				     struct expression *lv)
{
	struct symbol **vars = NULL;
	unsigned int nv = 0;
	ts_collect_mod_lval_vars(lv, &vars, &nv);
	for (unsigned int i = 0; i < nv; i++) {
		retire_var_def(v, state, vars[i], NULL, 0);
		ts_val_state_erase_deref_nonnull(state, vars[i]);
		ts_val_state_erase_var(state, vars[i]);
	}
	free(vars);
}

static void update_val_state_for_elem(struct ts_verifier *v, struct ts_val_state *state,
				      const struct ts_cfg_elem *el, unsigned int stmt_ctx)
{
	const void *k = elem_key(el);
	if (state->infeasible || !k || elem_is_unevaluated(v->cfg, el))
		return;

	struct ts_range_eval_ctx ec = { .escaped = v->escaped, .nr_escaped = v->nr_escaped };

	if (el->kind == TS_ELEM_EXPR && el->expr) {
		struct expression *e = el->expr;
		ts_val_state_erase_expr(state, ts_strip_noop_wrappers(e));
		if (e->type == EXPR_CALL) {
			if (expr_in_vec(v->discarded_calls, v->nr_discarded_calls, e))
				ts_val_state_add_discarded(state, e);
			for (unsigned int i = 0; i < state->nr_acquired_attrs; ) {
				if (state->acquired_attrs[i].call == e)
					state->acquired_attrs[i] =
						state->acquired_attrs[--state->nr_acquired_attrs];
				else
					i++;
			}
			for (unsigned int i = 0; i < state->nr_consumed_attrs; ) {
				if (state->consumed_attrs[i].call == e)
					state->consumed_attrs[i] =
						state->consumed_attrs[--state->nr_consumed_attrs];
				else
					i++;
			}
			for (unsigned int i = 0; i < state->nr_mat_attr_cov; ) {
				if (state->mat_attr_cov[i].call == e) {
					ts_rs_free(&state->mat_attr_cov[i].covered);
					state->mat_attr_cov[i] =
						state->mat_attr_cov[--state->nr_mat_attr_cov];
				} else {
					i++;
				}
			}
		}
	}

	struct symbol *deref_vd = get_deref_ptr_in_elem(v, el);
	if (deref_vd)
		ts_val_state_add_deref_nonnull(state, deref_vd);

	if (el->kind == TS_ELEM_DECL && el->decl) {
		struct symbol *d = el->decl;
		struct expression_list *vlas = NULL;
		struct expression *sz;
		ts_collect_type_vla_exprs(d, false, &vlas);
		FOR_EACH_PTR(vlas, sz) {
			struct symbol **mvars = NULL;
			unsigned int nmv = 0;
			ts_scan_trylock_vars(NULL, sz, NULL, NULL, &mvars, &nmv);
			for (unsigned int i = 0; i < nmv; i++) {
				retire_var_def(v, state, mvars[i], NULL, 0);
				ts_val_state_erase_var(state, mvars[i]);
				ts_val_state_erase_deref_nonnull(state, mvars[i]);
			}
			free(mvars);
		} END_FOR_EACH_PTR(sz);
		free_ptr_list(&vlas);

		update_var_from_expr(v, state, d, d->initializer, stmt_ctx);
		if (d->initializer)
			ts_val_state_erase_expr(state, ts_strip_noop_wrappers(d->initializer));
		bool sc_is_expr = false;
		void *scope = ts_cfg_get_var_scope(v->cfg, d, &sc_is_expr);
		bool in_se = (sc_is_expr && scope &&
			      ((struct expression *)scope)->type == EXPR_STATEMENT) ||
			     (scope && is_inside_stmt_expr(v->cfg, scope)) ||
			     (d->initializer && is_inside_stmt_expr(v->cfg, d->initializer));
		if (!in_se)
			state->nr_sc_ops = 0;
		else
			prune_sc_ops_under(v->cfg, state, d->initializer);
		return;
	}

	if (el->kind == TS_ELEM_STMT && el->stmt && el->stmt->type == STMT_ASM) {
		struct asm_operand *op;
		FOR_EACH_PTR(el->stmt->asm_outputs, op) {
			invalidate_compound_lval(v, state, op->expr);
		} END_FOR_EACH_PTR(op);
		return;
	}

	if (el->kind != TS_ELEM_EXPR || !el->expr)
		return;
	struct expression *e = el->expr;

	if (e->type == EXPR_ASSIGNMENT) {
		unsigned int bw = 0;
		bool is_bf = ts_refers_to_bitfield(e->left, &bw);
		struct symbol *lhs_sym = NULL;
		if (is_bf || !ts_unwrap_direct_lval_sym(e->left, &lhs_sym)) {
			invalidate_compound_lval(v, state, e->left);
			if (e->op == '=' && is_bf && bw > 0) {
				struct ts_domain bdom;
				struct ts_range_set rr;
				if (ts_domain_for_scalar(e->ctype, &bdom) &&
				    ts_eval_pure_expr_range(v->a, e->right, state, &ec, 0, &rr)) {
					ts_val_state_set_expr(state, ts_strip_noop_wrappers(e),
						ts_rs_truncate_bitfield(&rr, bw, e->ctype, &bdom));
					ts_rs_free(&rr);
				}
			}
		} else {
			struct symbol *vd = ts_canonical_sym(lhs_sym);
			if (e->op == '=') {
				update_var_from_expr(v, state, vd, e->right, stmt_ctx);
				struct ts_range_set *vr = ts_val_state_find_var(state, vd);
				if (vr)
					ts_val_state_set_expr(state, ts_strip_noop_wrappers(e),
							      ts_rs_clone(vr));
			} else {
				retire_var_def(v, state, vd, NULL, 0);
				ts_val_state_erase_deref_nonnull(state, vd);
				bool updated = false;
				if (ts_is_trackable_local_var(vd, v->escaped, v->nr_escaped) &&
				    is_int_or_enum_sym(vd) &&
				    (e->op == SPECIAL_ADD_ASSIGN || e->op == SPECIAL_SUB_ASSIGN)) {
					struct ts_range_set l, r;
					struct ts_int lv, rv, resv;
					if (ts_eval_pure_expr_range(v->a, e->left, state, &ec, 0, &l) &&
					    ts_eval_pure_expr_range(v->a, e->right, state, &ec, 0, &r)) {
						int bop = (e->op == SPECIAL_ADD_ASSIGN) ? '+' : '-';
						struct ts_domain vdom;
						struct symbol *calc_t = vd;
						if (is_bool_sym(vd)) {
							struct ts_domain rdom;
							if (e->right && e->right->ctype &&
							    is_int_or_enum_sym(e->right->ctype) &&
							    ts_domain_for_scalar(e->right->ctype, &rdom) &&
							    rdom.bits >= (unsigned int)bits_in_int) {
								struct symbol *rt = unwrap_node(e->right->ctype);
								if (rt && rt->type == SYM_BITFIELD &&
								    rt->ctype.base_type)
									calc_t = rt->ctype.base_type;
								else
									calc_t = e->right->ctype;
							} else {
								calc_t = &int_ctype;
							}
						}
						if (ts_domain_for_scalar(vd, &vdom)) {
							if (ts_rs_is_single(&l, &lv) && ts_rs_is_single(&r, &rv) &&
							    ts_fold_int_binop(bop, lv, rv, calc_t, &resv)) {
								if (is_bool_sym(vd))
									resv = ts_int_from_u64(
										ts_int_is_zero(resv) ? 0 : 1);
								ts_val_state_set_var(state, vd,
										     ts_rs_single(&vdom, resv));
								updated = true;
							} else if (ts_rs_is_single(&r, &rv)) {
								struct ts_range_set sum =
									ts_rs_add_const(&l, rv, bop == '-', calc_t);
								struct ts_range_set proj = is_bool_sym(vd)
									? ts_rs_cast(&sum, vd)
									: ts_rs_reproject(&sum, &vdom);
								ts_rs_free(&sum);
								if (!ts_rs_empty(&proj)) {
									ts_val_state_set_var(state, vd, proj);
									updated = true;
								} else {
									ts_rs_free(&proj);
								}
							}
						}
						ts_rs_free(&r);
					}
					ts_rs_free(&l);
				}
				if (updated) {
					struct ts_range_set *vr = ts_val_state_find_var(state, vd);
					if (vr)
						ts_val_state_set_expr(state, ts_strip_noop_wrappers(e),
								      ts_rs_clone(vr));
				} else {
					ts_val_state_erase_var(state, vd);
				}
			}
		}
	} else if ((e->type == EXPR_PREOP || e->type == EXPR_POSTOP) &&
		   (e->op == SPECIAL_INCREMENT || e->op == SPECIAL_DECREMENT)) {
		struct symbol *sym = NULL;
		if (!ts_unwrap_direct_lval_sym(e->unop, &sym)) {
			invalidate_compound_lval(v, state, e->unop);
		} else {
			struct symbol *vd = ts_canonical_sym(sym);
			retire_var_def(v, state, vd, NULL, 0);
			ts_val_state_erase_deref_nonnull(state, vd);
			bool updated = false;
			if (ts_is_trackable_local_var(vd, v->escaped, v->nr_escaped) &&
			    is_int_or_enum_sym(vd)) {
				struct ts_range_set *vr = ts_val_state_find_var(state, vd);
				struct ts_int cur_v, next_v;
				struct ts_domain vdom;
				if (vr && ts_rs_is_single(vr, &cur_v) &&
				    ts_domain_for_scalar(vd, &vdom) &&
				    ts_fold_int_binop(e->op == SPECIAL_INCREMENT ? '+' : '-',
						      cur_v, ts_int_from_u64(1), vd, &next_v)) {
					struct ts_range_set nv = ts_rs_single(&vdom, next_v);
					if (e->type == EXPR_PREOP)
						ts_val_state_set_expr(state, ts_strip_noop_wrappers(e),
								      ts_rs_clone(&nv));
					else
						ts_val_state_set_expr(state, ts_strip_noop_wrappers(e),
								      ts_rs_clone(vr));
					ts_val_state_set_var(state, vd, nv);
					updated = true;
				}
			}
			if (!updated)
				ts_val_state_erase_var(state, vd);
		}
	} else if (e->type == EXPR_STATEMENT) {
		struct expression *last = get_stmt_expr_last(e);
		struct ts_domain dom;
		if (last && ts_domain_for_scalar(e->ctype, &dom)) {
			struct ts_range_set r, rd;
			struct ts_range_eval_ctx ec_d = ec;
			ec_d.assume_deref_valid = true;
			bool hr = ts_eval_pure_expr_range(v->a, last, state, &ec, 0, &r);
			bool hrd = ts_eval_pure_expr_range(v->a, last, state, &ec_d, 0, &rd);
			bool same = (!hr && !hrd) || (hr && hrd && ts_rs_eq(&r, &rd));
			if (same) {
				ts_val_state_set_expr(state, ts_strip_noop_wrappers(e),
						      hr ? ts_rs_reproject(&r, &dom)
							 : ts_rs_full(&dom));
			}
			if (hr)
				ts_rs_free(&r);
			if (hrd)
				ts_rs_free(&rd);
			ts_val_state_erase_expr(state, ts_strip_noop_wrappers(last));
		}
	}

	/* Drop full-expression range once statement is complete */
	bool p_is_stmt = false;
	void *p = ts_cfg_get_parent(v->cfg, e, &p_is_stmt);
	if (p_is_stmt && p && ((struct statement *)p)->type == STMT_EXPRESSION) {
		if (!is_stmt_expr_last_stmt(v->cfg, p, NULL, NULL)) {
			ts_val_state_erase_expr(state, ts_strip_noop_wrappers(e));
			if (!is_inside_stmt_expr(v->cfg, p))
				state->nr_sc_ops = 0;
			else
				prune_sc_ops_under(v->cfg, state, p);
		}
	}
}

/* ========================================================================
 * Verifier Lifecycle & Per-Block Hooks
 * ======================================================================== */

void ts_verifier_record_call_ctx(struct ts_verifier *v, struct expression *call, unsigned int ctx)
{
	if (!v || !call)
		return;
	for (unsigned int i = 0; i < v->nr_call_ctxs; i++) {
		if (v->call_ctxs[i].call == call) {
			v->call_ctxs[i].ctx_id = ctx;
			return;
		}
	}
	if (v->nr_call_ctxs == v->cap_call_ctxs) {
		v->cap_call_ctxs = v->cap_call_ctxs ? v->cap_call_ctxs * 2 : 8;
		v->call_ctxs = ts_xrealloc(v->call_ctxs, v->cap_call_ctxs * sizeof(*v->call_ctxs));
	}
	v->call_ctxs[v->nr_call_ctxs].call = call;
	v->call_ctxs[v->nr_call_ctxs].ctx_id = ctx;
	v->nr_call_ctxs++;
}

static unsigned int lookup_call_ctx(const struct ts_verifier *v, struct expression *call,
				    unsigned int fallback)
{
	for (unsigned int i = 0; i < v->nr_call_ctxs; i++) {
		if (v->call_ctxs[i].call == call)
			return v->call_ctxs[i].ctx_id;
	}
	return fallback;
}

static void compute_scc_for_header(const struct ts_cfg *cfg, unsigned int head_id,
				   bool *cycle)
{
	unsigned int n = cfg->nr_blocks;
	bool *can_reach = ts_xcalloc(n, sizeof(bool));
	unsigned int *q = ts_xmalloc(n * sizeof(*q));
	unsigned int qn = 0;

	can_reach[head_id] = true;
	q[qn++] = head_id;
	while (qn > 0) {
		struct ts_cfg_block *b = cfg->blocks[q[--qn]];
		for (unsigned int pi = 0; pi < b->nr_preds; pi++) {
			struct ts_cfg_block *p = b->preds[pi];
			if (p && cfg->rpo_idx[p->id] != UINT_MAX && !can_reach[p->id]) {
				can_reach[p->id] = true;
				q[qn++] = p->id;
			}
		}
	}
	cycle[head_id] = true;
	q[qn++] = head_id;
	while (qn > 0) {
		struct ts_cfg_block *b = cfg->blocks[q[--qn]];
		for (unsigned int si = 0; si < b->nr_succs; si++) {
			struct ts_cfg_block *s = b->succs[si];
			if (s && can_reach[s->id] && !cycle[s->id]) {
				cycle[s->id] = true;
				q[qn++] = s->id;
			}
		}
	}
	free(q);
	free(can_reach);
}

static void mark_irreducible_entry_preds(struct ts_verifier *v)
{
	for (unsigned int ri = 0; ri < v->cfg->nr_rpo; ri++) {
		struct ts_cfg_block *h = v->cfg->rpo[ri];
		if (!h || h == v->cfg->exit)
			continue;
		bool has_back = false;
		for (unsigned int pi = 0; pi < h->nr_preds; pi++) {
			struct ts_cfg_block *p = h->preds[pi];
			if (p && v->cfg->rpo_idx[p->id] != UINT_MAX &&
			    v->cfg->rpo_idx[p->id] >= v->cfg->rpo_idx[h->id]) {
				has_back = true;
				break;
			}
		}
		if (!has_back)
			continue;

		bool *in_loop = ts_xcalloc(v->nr_blocks, sizeof(bool));
		unsigned int *wl = ts_xmalloc(v->nr_blocks * sizeof(*wl));
		unsigned int sp = 0;
		in_loop[h->id] = true;
		for (unsigned int pi = 0; pi < h->nr_preds; pi++) {
			struct ts_cfg_block *p = h->preds[pi];
			if (p && v->cfg->rpo_idx[p->id] != UINT_MAX &&
			    v->cfg->rpo_idx[p->id] >= v->cfg->rpo_idx[h->id] &&
			    !in_loop[p->id]) {
				in_loop[p->id] = true;
				wl[sp++] = p->id;
			}
		}
		bool irreducible = false;
		while (sp > 0) {
			unsigned int id = wl[--sp];
			if (id == v->cfg->entry->id) {
				irreducible = true;
				break;
			}
			struct ts_cfg_block *lb = v->cfg->blocks[id];
			for (unsigned int pi = 0; pi < lb->nr_preds; pi++) {
				struct ts_cfg_block *p = lb->preds[pi];
				if (p && v->cfg->rpo_idx[p->id] != UINT_MAX && !in_loop[p->id]) {
					in_loop[p->id] = true;
					wl[sp++] = p->id;
				}
			}
		}
		free(wl);
		free(in_loop);
		if (!irreducible)
			continue;

		bool *cycle = ts_xcalloc(v->nr_blocks, sizeof(bool));
		compute_scc_for_header(v->cfg, h->id, cycle);
		for (unsigned int bi = 0; bi < v->cfg->nr_rpo; bi++) {
			struct ts_cfg_block *b = v->cfg->rpo[bi];
			if (!cycle[b->id] || b->id == h->id)
				continue;
			for (unsigned int pi = 0; pi < b->nr_preds; pi++) {
				struct ts_cfg_block *p = b->preds[pi];
				if (p && !cycle[p->id] && !p->never_returns &&
				    v->cfg->rpo_idx[p->id] != UINT_MAX)
					v->keep_state_for_exit[p->id] = true;
			}
		}
		free(cycle);
	}
}

struct ts_verifier *ts_verifier_create(struct ts_analyzer *a,
				       struct ts_trylock_exit_spec *specs, unsigned int nr_specs,
				       struct ts_domain ret_dom,
				       struct symbol **escaped, unsigned int nr_escaped)
{
	struct ts_verifier *v = ts_xcalloc(1, sizeof(*v));
	v->a = a;
	v->cfg = a->cfg;
	v->nr_blocks = a->cfg->nr_blocks;
	v->exit_specs = specs;
	v->nr_exit_specs = nr_specs;
	v->ret_dom = ret_dom;
	v->escaped = escaped;
	v->nr_escaped = nr_escaped;

	/* Unique exit capabilities */
	for (unsigned int i = 0; i < nr_specs; i++) {
		bool dup = false;
		for (unsigned int j = 0; j < v->nr_exit_caps; j++) {
			if (ts_cap_equals(&v->exit_caps[j], &specs[i].cap)) {
				dup = true;
				break;
			}
		}
		if (!dup) {
			v->exit_caps = ts_pow2_grow_buf(v->exit_caps, v->nr_exit_caps,
							sizeof(*v->exit_caps));
			v->exit_caps[v->nr_exit_caps++] = specs[i].cap;
		}
	}

	/* Collect discarded trylock calls & value-position logical ops */
	struct expression **branch_tl = NULL;
	unsigned int nr_branch_tl = 0;

	for (unsigned int ri = 0; ri < v->cfg->nr_rpo; ri++) {
		struct ts_cfg_block *b = v->cfg->rpo[ri];
		for (unsigned int ei = 0; ei < b->nr_elems; ei++) {
			const struct ts_cfg_elem *el = &b->elems[ei];
			if (elem_is_unevaluated(v->cfg, el))
				continue;

			if (el->kind == TS_ELEM_STMT && el->stmt && el->stmt->type == STMT_RETURN) {
				mark_value_logical_ops_rec(v, el->stmt->ret_value, 0);
			} else if (el->kind == TS_ELEM_DECL && el->decl) {
				if (el->decl->initializer &&
				    ts_is_trackable_local_var(el->decl, v->escaped, v->nr_escaped))
					mark_value_logical_ops_rec(v, el->decl->initializer, 0);
			} else if (el->kind == TS_ELEM_EXPR && el->expr) {
				struct expression *e = el->expr;
				if (e->type == EXPR_ASSIGNMENT) {
					struct symbol *ls = NULL;
					if (ts_unwrap_direct_lval_sym(e->left, &ls) &&
					    ts_is_trackable_local_var(ls, v->escaped, v->nr_escaped))
						mark_value_logical_ops_rec(v, e->right, 0);
				} else if (e->type == EXPR_CALL && ts_get_trylock_callee(e)) {
					bool reached_branch = false;
					if (is_discarded_value(v, e, &reached_branch))
						expr_vec_add_uniq(&v->discarded_calls,
								  &v->nr_discarded_calls, e);
					else if (reached_branch)
						expr_vec_add_uniq(&branch_tl, &nr_branch_tl, e);
				}
			}
		}
		if (b->term_expr && is_logical_op(b->term_expr) && !b->term_stmt) {
			bool p_is_stmt = false;
			void *p = ts_cfg_get_parent(v->cfg, b->term_expr, &p_is_stmt);
			while (p && !p_is_stmt) {
				struct expression *pe = p;
				if ((pe->type == EXPR_PREOP && pe->op == '(') || is_logical_op(pe)) {
					p = ts_cfg_get_parent(v->cfg, pe, &p_is_stmt);
					continue;
				}
				break;
			}
			bool is_ctrl_stmt = p_is_stmt && p &&
					    (((struct statement *)p)->type == STMT_IF ||
					     ((struct statement *)p)->type == STMT_ITERATOR);
			if (!is_ctrl_stmt)
				expr_vec_add_uniq(&v->value_logical_ops, &v->nr_value_logical_ops,
						  b->term_expr);
		}
	}

	if (nr_branch_tl > 0) {
		struct expression **modeled = NULL;
		unsigned int nr_modeled = 0;
		for (unsigned int ri = 0; ri < v->cfg->nr_rpo; ri++) {
			struct ts_cfg_block *b = v->cfg->rpo[ri];
			a->inline_expansion_count = 0;
			struct ts_trylock_cond_res cr;
			const struct ts_switch_table *tbl = NULL;
			struct expression *casts[8];
			unsigned int ncasts = 0;
			if (ts_get_terminator_trylock_cond(a, b, &cr, &tbl, casts, &ncasts)) {
				expr_vec_add_uniq(&modeled, &nr_modeled, cr.call);
				ts_rs_free(&cr.true_set);
				ts_rs_free(&cr.false_set);
				ts_rs_free(&cr.short_circuit_true);
				ts_rs_free(&cr.short_circuit_false);
			}
		}
		for (unsigned int i = 0; i < nr_branch_tl; i++) {
			if (!expr_in_vec(modeled, nr_modeled, branch_tl[i]))
				expr_vec_add_uniq(&v->discarded_calls, &v->nr_discarded_calls,
						  branch_tl[i]);
		}
		free(modeled);
	}
	free(branch_tl);

	/* Identify pure exit path blocks in reverse RPO order */
	v->pure_blocks = ts_xcalloc(v->nr_blocks, sizeof(bool));
	for (int ri = (int)v->cfg->nr_rpo - 1; ri >= 0; ri--) {
		struct ts_cfg_block *b = v->cfg->rpo[ri];
		if (b == v->cfg->exit || b == v->cfg->entry || b->never_returns || b->nr_succs == 0)
			continue;

		bool has_non_fwd_pred = false;
		for (unsigned int pi = 0; pi < b->nr_preds; pi++) {
			struct ts_cfg_block *p = b->preds[pi];
			if (!p || v->cfg->rpo_idx[p->id] == UINT_MAX)
				continue;
			if (v->cfg->rpo_idx[p->id] >= v->cfg->rpo_idx[b->id] ||
			    p->term_kind == TS_TERM_CONTINUE) {
				has_non_fwd_pred = true;
				break;
			}
		}
		if (has_non_fwd_pred)
			continue;

		bool all_succs_pure = true, has_succ = false;
		for (unsigned int si = 0; si < b->nr_succs; si++) {
			struct ts_cfg_block *s = b->succs[si];
			if (!s || v->cfg->rpo_idx[s->id] == UINT_MAX)
				continue;
			has_succ = true;
			if (v->cfg->rpo_idx[s->id] <= v->cfg->rpo_idx[b->id] ||
			    (s != v->cfg->exit && !v->pure_blocks[s->id])) {
				all_succs_pure = false;
				break;
			}
		}
		if (!has_succ || !all_succs_pure)
			continue;

		a->inline_expansion_count = 0;
		struct ts_cap_expr *tcaps = NULL;
		unsigned int ntcaps = 0;
		ts_get_terminator_trylock_caps(a, b, NULL, NULL, NULL, 0, &tcaps, &ntcaps);
		free(tcaps);
		if (ntcaps > 0)
			continue;

		if (is_pure_exit_block(v, b))
			v->pure_blocks[b->id] = true;
	}

	v->keep_state_for_exit = ts_xcalloc(v->nr_blocks, sizeof(bool));
	for (unsigned int pi = 0; pi < v->cfg->exit->nr_preds; pi++) {
		struct ts_cfg_block *ep = v->cfg->exit->preds[pi];
		if (!ep)
			continue;
		v->keep_state_for_exit[ep->id] = true;
		for (unsigned int qi = 0; qi < ep->nr_preds; qi++) {
			if (ep->preds[qi])
				v->keep_state_for_exit[ep->preds[qi]->id] = true;
		}
	}
	mark_irreducible_entry_preds(v);

	v->pure_bundles = ts_xcalloc(v->nr_blocks, sizeof(*v->pure_bundles));
	v->collapsed_bundles = ts_xcalloc(v->nr_blocks, sizeof(bool));
	v->bundle_overflow = ts_xcalloc(v->nr_blocks, sizeof(bool));
	v->block_exit_state = ts_xcalloc(v->nr_blocks, sizeof(*v->block_exit_state));
	v->pre_ret_lockset = ts_xcalloc(v->nr_blocks, sizeof(*v->pre_ret_lockset));
	v->pre_ret_state = ts_xcalloc(v->nr_blocks, sizeof(*v->pre_ret_state));
	v->pre_ret_ctx = ts_xcalloc(v->nr_blocks, sizeof(*v->pre_ret_ctx));

	return v;
}

static void free_joined_preds(struct ts_verifier *v)
{
	for (unsigned int i = 0; i < v->nr_joined_preds; i++) {
		free(v->joined_preds[i].acquired);
		free(v->joined_preds[i].consumed);
	}
	free(v->joined_preds);
	v->joined_preds = NULL;
	v->nr_joined_preds = 0;
}

void ts_verifier_free(struct ts_verifier *v)
{
	if (!v)
		return;
	for (unsigned int i = 0; i < v->nr_exit_specs; i++)
		ts_rs_free(&v->exit_specs[i].success_set);
	free(v->exit_specs);
	free(v->exit_caps);
	free(v->discarded_calls);
	free(v->value_logical_ops);
	free(v->call_ctxs);
	for (unsigned int i = 0; i < v->cap_acq_caps; i++)
		free(v->acq_caps[i].caps);
	free(v->acq_caps);
	free(v->pure_blocks);
	free(v->keep_state_for_exit);
	free(v->collapsed_bundles);
	free(v->bundle_overflow);
	for (unsigned int i = 0; i < v->nr_blocks; i++) {
		bundle_list_free(&v->pure_bundles[i]);
		ts_val_state_free(&v->block_exit_state[i]);
		ts_fset_free(&v->pre_ret_lockset[i]);
		ts_val_state_free(&v->pre_ret_state[i]);
	}
	free(v->pure_bundles);
	free(v->block_exit_state);
	free(v->pre_ret_lockset);
	free(v->pre_ret_state);
	free(v->pre_ret_ctx);
	ts_val_state_free(&v->cur_state);
	free(v->back_preds);
	for (unsigned int i = 0; i < v->nr_pure_pred_lsets; i++)
		ts_fset_free(&v->pure_pred_lsets[i]);
	free(v->pure_pred_lsets);
	free_joined_preds(v);
	free(v->cur_block_trylocks);
	free(v->injected_cleanups);
	free(v);
}

bool ts_verifier_is_pure_block(const struct ts_verifier *v)
{
	return v && v->cur_is_pure;
}

void ts_verifier_get_exit_caps(const struct ts_verifier *v,
			       struct ts_cap_expr **out_caps, unsigned int *out_nr)
{
	for (unsigned int i = 0; i < v->nr_exit_caps; i++) {
		*out_caps = ts_pow2_grow_buf(*out_caps, *out_nr, sizeof(**out_caps));
		(*out_caps)[(*out_nr)++] = v->exit_caps[i];
	}
}

void ts_verifier_visit_exit_block(struct ts_verifier *v, struct ts_block_info *binfo,
				  const bool *visited)
{
	for (unsigned int pi = 0; pi < v->cfg->exit->nr_preds; pi++) {
		struct ts_cfg_block *p = v->cfg->exit->preds[pi];
		if (!p || v->cfg->rpo_idx[p->id] == UINT_MAX || !visited[p->id])
			continue;
		if (!p->never_returns && v->a->binfo[p->id].reachable) {
			binfo->reachable = true;
			return;
		}
	}
}

void ts_verifier_begin_block(struct ts_verifier *v, const struct ts_cfg_block *b)
{
	v->cur_bb = b;
	v->cur_bid = b->id;
	v->cur_is_pure = v->pure_blocks[b->id];
	v->cur_seen_ret = false;
	ts_val_state_free(&v->cur_state);
	ts_val_state_init(&v->cur_state);
	if (b != v->cfg->entry)
		v->cur_state.infeasible = true;
	free(v->back_preds);
	v->back_preds = NULL;
	v->nr_back_preds = 0;
	for (unsigned int i = 0; i < v->nr_pure_pred_lsets; i++)
		ts_fset_free(&v->pure_pred_lsets[i]);
	free(v->pure_pred_lsets);
	v->pure_pred_lsets = NULL;
	v->nr_pure_pred_lsets = 0;
	free_joined_preds(v);
	free(v->cur_block_trylocks);
	v->cur_block_trylocks = NULL;
	v->nr_cur_block_trylocks = 0;
}

void ts_verifier_add_back_pred(struct ts_verifier *v, const struct ts_cfg_block *pred)
{
	v->back_preds = ts_pow2_grow_buf(v->back_preds, v->nr_back_preds, sizeof(*v->back_preds));
	v->back_preds[v->nr_back_preds++] = pred;
}

static struct ts_val_state get_edge_state(struct ts_verifier *v,
					  const struct ts_cfg_block *pred,
					  const struct ts_cfg_block *succ,
					  struct ts_fact_set *lockset_out)
{
	struct ts_val_state st = ts_val_state_clone(&v->block_exit_state[pred->id]);
	struct ts_overwritten_def *mixed = NULL;
	unsigned int nr_mixed = 0;

	unsigned int prev_nr_acq = st.nr_acquired_attrs;
	if (!ts_get_edge_lockset(v->a, lockset_out, &v->a->binfo[pred->id].exit_set,
				 pred, succ, &st, &mixed, &nr_mixed, NULL))
		st.infeasible = true;
	for (unsigned int i = 0; i < nr_mixed; i++)
		ts_val_state_add_overwritten(&st, mixed[i], true);
	free(mixed);

	constrain_val_state_on_edge(v, &st, pred, succ);
	materialize_narrowed_trylocks_from(v, lockset_out, &st, prev_nr_acq);
	if (!st.infeasible) {
		for (unsigned int k = prev_nr_acq; k < st.nr_acquired_attrs; ) {
			struct expression *call = st.acquired_attrs[k].call;
			const struct ts_range_set *er = ts_val_state_find_expr_const(&st, call);
			if (er) {
				struct ts_domain cdom = ts_get_trylock_call_domain(call);
				struct ts_range_set indiv;
				if (ts_get_trylock_success_set(st.acquired_attrs[k].attr,
							       &cdom, &indiv)) {
					struct ts_range_set proj = ts_rs_reproject(er, &cdom);
					bool overlaps = ts_rs_intersects_set(&proj, &indiv);
					if (overlaps) {
						const struct ts_attr *at = st.acquired_attrs[k].attr;
						struct symbol *callee = ts_get_call_decl(call);
						record_mat_attr_cov(&st, call, at, &proj);
						if (callee) {
							bool su = v->a->use_var_lookup;
							unsigned int sc = v->a->lookup_ctx;
							unsigned int *sp = v->a->lookup_ctx_ptr;
							unsigned int cctx = lookup_call_ctx(v, call, 0);
							v->a->use_var_lookup = (cctx != 0);
							v->a->lookup_ctx = cctx;
							v->a->lookup_ctx_ptr = NULL;
							struct ts_cap_expr *acaps = NULL;
							unsigned int nacaps = 0;
							ts_get_attr_caps(v->a, at, call, callee,
									 &acaps, &nacaps);
							struct ts_cap_expr *excl = NULL, *sh = NULL;
							unsigned int n_ex = 0, n_sh = 0;
							for (unsigned int ci = 0; ci < nacaps; ci++) {
								if (ts_cap_should_ignore(&acaps[ci]) ||
								    ts_val_state_has_consumed_cap(
									    &st, call, at,
									    (int)ci) ||
								    ts_fset_find(v->a, lockset_out,
										 &acaps[ci]) >= 0 ||
								    cap_handled_by_other_state_attr(
									    v, call, callee, at,
									    &acaps[ci], &st, &cdom,
									    &proj))
									continue;
								if (at->is_shared) {
									sh = ts_pow2_grow_buf(
										sh, n_sh, sizeof(*sh));
									sh[n_sh++] = acaps[ci];
								} else {
									excl = ts_pow2_grow_buf(
										excl, n_ex,
										sizeof(*excl));
									excl[n_ex++] = acaps[ci];
								}
							}
							if (n_ex || n_sh)
								ts_add_trylock_facts(v->a,
										     lockset_out,
										     excl, n_ex,
										     sh, n_sh,
										     call->pos,
										     call);
							free(excl);
							free(sh);
							free(acaps);
							v->a->use_var_lookup = su;
							v->a->lookup_ctx = sc;
							v->a->lookup_ctx_ptr = sp;
						}
					}
					ts_rs_free(&proj);
					ts_rs_free(&indiv);
					if (!overlaps) {
						st.acquired_attrs[k] =
							st.acquired_attrs[--st.nr_acquired_attrs];
						continue;
					}
				}
			}
			k++;
		}
	}
	return st;
}

static void drop_non_acquiring_mismatched_defs(struct ts_verifier *v,
					       struct ts_val_state *s,
					       const struct ts_val_state *other)
{
	for (unsigned int i = 0; i < s->nr_unmat_defs; ) {
		struct symbol *vd = s->unmat_defs[i].var;
		struct expression *de = s->unmat_defs[i].def_expr;
		bool same = false;
		for (unsigned int j = 0; j < other->nr_unmat_defs; j++) {
			if (other->unmat_defs[j].var == vd && other->unmat_defs[j].def_expr == de) {
				same = true;
				break;
			}
		}
		if (!same) {
			struct ts_range_set *vr = ts_val_state_find_var(s, vd);
			unsigned int dctx = s->unmat_defs[i].def_ctx;
			if (!trylock_def_may_acquire(v, s, de, dctx, vd, vr, s)) {
				s->unmat_defs[i] = s->unmat_defs[--s->nr_unmat_defs];
				continue;
			}
		}
		i++;
	}
}

bool ts_verifier_get_edge_lockset(struct ts_verifier *v, const struct ts_cfg_block *pred,
				  const struct ts_cfg_block *succ,
				  struct ts_fact_set *lockset_out)
{
	struct ts_val_state st = get_edge_state(v, pred, succ, lockset_out);
	bool feasible = !st.infeasible;

	ts_val_state_free(&st);
	return feasible;
}

bool ts_verifier_join_pred(struct ts_verifier *v, const struct ts_cfg_block *pred,
			   struct ts_fact_set *prev_lockset, bool *pred_is_pure)
{
	unsigned int pbid = pred->id;
	if (pred_is_pure)
		*pred_is_pure = false;
	if (pred == v->cur_bb) {
		ts_verifier_add_back_pred(v, pred);
		return false;
	}
	struct ts_val_state edge_st = get_edge_state(v, pred, v->cur_bb, prev_lockset);

	if (edge_st.infeasible) {
		ts_val_state_free(&edge_st);
		ts_fset_free(prev_lockset);
		return false;
	}

	if (pred_is_pure)
		*pred_is_pure = v->pure_blocks[pbid] && !v->bundle_overflow[pbid];

	if (v->cur_is_pure) {
		if (v->bundle_overflow[pbid]) {
			v->bundle_overflow[v->cur_bid] = true;
			bundle_list_free(&v->pure_bundles[v->cur_bid]);
		} else if (v->pure_blocks[pbid]) {
			struct ts_bundle_list *pbl = &v->pure_bundles[pbid];
			bool any_feasible_bundle = false;
			for (unsigned int i = 0; i < pbl->nr; i++) {
				struct ts_edge_bundle nb = {
					.lockset = ts_fset_clone(&pbl->items[i].lockset),
					.val_state = ts_val_state_clone(&pbl->items[i].val_state),
				};
				constrain_val_state_on_edge(v, &nb.val_state, pred, v->cur_bb);
				if (nb.val_state.infeasible) {
					bundle_free(&nb);
					continue;
				}
				materialize_narrowed_trylocks(v, &nb.lockset, &nb.val_state);
				if (nb.val_state.infeasible) {
					bundle_free(&nb);
					continue;
				}
				any_feasible_bundle = true;
				ts_verifier_add_pure_pred_lockset(v, &nb.lockset);
				add_or_merge_bundle(v, v->cur_bid, nb);
			}
			if (!any_feasible_bundle) {
				ts_val_state_free(&edge_st);
				ts_fset_free(prev_lockset);
				return false;
			}
		} else {
			struct ts_edge_bundle nb = {
				.lockset = ts_fset_clone(prev_lockset),
				.val_state = ts_val_state_clone(&edge_st),
			};
			add_or_merge_bundle(v, v->cur_bid, nb);
		}
	}

	v->joined_preds = ts_pow2_grow_buf(v->joined_preds, v->nr_joined_preds,
					   sizeof(*v->joined_preds));
	struct ts_pred_edge_attrs *pe = &v->joined_preds[v->nr_joined_preds++];
	memset(pe, 0, sizeof(*pe));
	if (edge_st.nr_acquired_attrs) {
		pe->acquired = ts_xmalloc(edge_st.nr_acquired_attrs * sizeof(*pe->acquired));
		memcpy(pe->acquired, edge_st.acquired_attrs,
		       edge_st.nr_acquired_attrs * sizeof(*pe->acquired));
		pe->nr_acquired = edge_st.nr_acquired_attrs;
	}
	if (edge_st.nr_consumed_attrs) {
		pe->consumed = ts_xmalloc(edge_st.nr_consumed_attrs * sizeof(*pe->consumed));
		memcpy(pe->consumed, edge_st.consumed_attrs,
		       edge_st.nr_consumed_attrs * sizeof(*pe->consumed));
		pe->nr_consumed = edge_st.nr_consumed_attrs;
	}

	prune_out_of_scope_vars(v, &edge_st, v->cur_bb);
	if (!v->cur_state.infeasible) {
		drop_non_acquiring_mismatched_defs(v, &v->cur_state, &edge_st);
		drop_non_acquiring_mismatched_defs(v, &edge_st, &v->cur_state);
	}
	ts_val_state_union(&v->cur_state, &edge_st);
	ts_val_state_free(&edge_st);
	return true;
}

bool ts_verifier_pred_acquired_attr(struct ts_verifier *v, unsigned int pred_idx,
				    struct expression *call, const struct ts_attr *at,
				    int cap_idx)
{
	if (!v || !call || !at || pred_idx >= v->nr_joined_preds)
		return false;
	const struct ts_pred_edge_attrs *pe = &v->joined_preds[pred_idx];
	bool acq = false;
	for (unsigned int i = 0; i < pe->nr_acquired; i++) {
		if (pe->acquired[i].call == call && pe->acquired[i].attr == at) {
			acq = true;
			break;
		}
	}
	if (!acq)
		return false;
	for (unsigned int i = 0; i < pe->nr_consumed; i++) {
		if (pe->consumed[i].call == call && pe->consumed[i].attr == at &&
		    (pe->consumed[i].cap_idx == TS_CONSUMED_ALL_CAPS ||
		     (cap_idx != TS_CONSUMED_ALL_CAPS && pe->consumed[i].cap_idx == cap_idx)))
			return false;
	}
	return true;
}

void ts_verifier_add_pure_pred_lockset(struct ts_verifier *v, const struct ts_fact_set *ls)
{
	v->pure_pred_lsets = ts_pow2_grow_buf(v->pure_pred_lsets, v->nr_pure_pred_lsets,
					      sizeof(*v->pure_pred_lsets));
	v->pure_pred_lsets[v->nr_pure_pred_lsets++] = ts_fset_clone(ls);
}

void ts_verifier_report_overflowed_join(struct ts_verifier *v, const struct ts_block_info *binfo)
{
	if (!v->cur_is_pure || !v->bundle_overflow[v->cur_bid] || v->nr_pure_pred_lsets <= 1)
		return;
	struct ts_cap_expr *tcaps = NULL;
	unsigned int ntcaps = 0;
	ts_get_terminator_trylock_caps(v->a, v->cur_bb, NULL, NULL, NULL, 0, &tcaps, &ntcaps);

	for (unsigned int ci = 0; ci < v->nr_exit_caps; ci++) {
		bool in_term = false;
		for (unsigned int ti = 0; ti < ntcaps; ti++) {
			if (ts_cap_equals(&tcaps[ti], &v->exit_caps[ci])) {
				in_term = true;
				break;
			}
		}
		if (in_term)
			continue;
		const struct ts_fact *held = NULL;
		bool missing = false;
		for (unsigned int li = 0; li < v->nr_pure_pred_lsets; li++) {
			int idx = ts_fset_find(v->a, &v->pure_pred_lsets[li], &v->exit_caps[ci]);
			if (idx >= 0 && !v->a->facts[v->pure_pred_lsets[li].ids[idx]].cap.neg) {
				const struct ts_fact *f =
					&v->a->facts[v->pure_pred_lsets[li].ids[idx]];
				if (!held || (held->asserted && !f->asserted))
					held = f;
			} else {
				missing = true;
			}
		}
		if (held && missing && !held->asserted && !held->cap.neg &&
		    !ts_cap_is_universal(&held->cap)) {
			char name[256];
			ts_cap_to_string(&held->cap, name, sizeof(name));
			ts_warn_mutex_held_end_of_scope(v->a, held->cap.cap_kind, name,
							held->loc, binfo->entry_pos,
							TS_LEK_LOCKED_SOME_PREDECESSORS,
							false, NULL);
		}
	}
	free(tcaps);
}

/* Loop header entry (irreducible cycle + natural loop 1-iteration simulation) */

static void erase_modified_var(struct ts_verifier *v, struct symbol *vd)
{
	retire_var_def(v, &v->cur_state, vd, NULL, 0);
	ts_val_state_erase_var(&v->cur_state, vd);
	ts_val_state_erase_deref_nonnull(&v->cur_state, vd);
}

struct ts_loop_block_cond {
	bool valid;
	struct expression *call_key;
	struct ts_trylock_cond_res cond;
	const struct ts_switch_table *tbl;
	struct expression *casts[8];
	unsigned int ncasts;
};

static bool loop_range_is_clean(const struct ts_range_set *r,
				const struct ts_range_set *succs, unsigned int nsucc)
{
	for (unsigned int i = 0; i < nsucc; i++) {
		if (!ts_rs_subset_of_set(r, &succs[i]) &&
		    ts_rs_intersects_set(r, &succs[i]))
			return false;
	}
	return true;
}

static bool call_cleanly_tested_in_loop(const struct ts_verifier *v, const bool *in_loop,
					const struct ts_loop_block_cond *bconds,
					unsigned int start_bid, struct expression *call,
					unsigned int call_ctx)
{
	struct symbol *callee = ts_get_trylock_callee(call);
	if (!callee)
		return false;

	struct ts_domain dom = ts_get_trylock_call_domain(call);
	struct expression *ck = ts_strip_noop_wrappers(call);

	bool saved_use = v->a->use_var_lookup;
	unsigned int saved_ctx = v->a->lookup_ctx;
	unsigned int *saved_ptr = v->a->lookup_ctx_ptr;
	v->a->use_var_lookup = true;
	v->a->lookup_ctx = lookup_call_ctx(v, call, call_ctx);
	v->a->lookup_ctx_ptr = NULL;

	struct ts_range_set *succs = NULL;
	unsigned int nsucc = 0;
	bool ok_attrs = true;
	for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
		if (!ts_is_trylock_attr(at) || !ts_trylock_attr_applies_to(at, call->ctype))
			continue;
		struct ts_range_set s;
		if (!ts_get_combined_trylock_success_set(v->a, at, call, callee, &dom, true, &s)) {
			ok_attrs = false;
			break;
		}
		if (!ts_rs_empty(&s)) {
			succs = ts_pow2_grow_buf(succs, nsucc, sizeof(*succs));
			succs[nsucc++] = s;
		} else {
			ts_rs_free(&s);
		}
	}

	v->a->use_var_lookup = saved_use;
	v->a->lookup_ctx = saved_ctx;
	v->a->lookup_ctx_ptr = saved_ptr;

	if (!ok_attrs) {
		for (unsigned int i = 0; i < nsucc; i++)
			ts_rs_free(&succs[i]);
		free(succs);
		return false;
	}
	if (nsucc == 0) {
		free(succs);
		return true;
	}

	struct ts_range_set *seen[2];
	seen[0] = ts_xcalloc(v->nr_blocks, sizeof(*seen[0]));
	seen[1] = ts_xcalloc(v->nr_blocks, sizeof(*seen[1]));

	struct loop_work {
		unsigned int bid;
		struct ts_range_set range;
		bool tested;
	};
	struct loop_work *wl = NULL;
	unsigned int sp = 0, cap = 0;

	wl = ts_xmalloc(16 * sizeof(*wl));
	cap = 16;
	struct ts_range_set full = ts_rs_full(&dom);
	seen[0][start_bid] = ts_rs_clone(&full);
	wl[sp++] = (struct loop_work){ .bid = start_bid, .range = full, .tested = false };

	bool clean = true;
	unsigned int steps = 0;
	while (sp > 0 && clean) {
		if (++steps > 256) {
			clean = false;
			break;
		}
		struct loop_work cur = wl[--sp];
		const struct ts_cfg_block *ub = v->cfg->blocks[cur.bid];
		const struct ts_loop_block_cond *bc = &bconds[cur.bid];
		bool matches_call = bc->valid && bc->call_key == ck &&
				    ts_domain_eq(&bc->cond.dom, &dom);

		for (unsigned int si = 0; si < ub->nr_succs; si++) {
			struct ts_cfg_block *s = ub->succs[si];
			if (!s || !in_loop[s->id])
				continue;
			struct ts_range_set edge_r;
			bool next_tested = cur.tested;
			if (matches_call) {
				struct ts_range_set es;
				ts_rs_init(&es);
				if (bc->tbl) {
					struct ts_range_set sw = ts_get_switch_edge_set(bc->tbl, ub, s);
					struct expression *casts_tmp[8];
					unsigned int nc = bc->ncasts <= 8 ? bc->ncasts : 8;
					if (nc)
						memcpy(casts_tmp, bc->casts,
						       nc * sizeof(casts_tmp[0]));
					es = ts_map_backward_bijective(&sw, casts_tmp, nc, &dom);
					ts_rs_free(&sw);
					next_tested = true;
				} else {
					bool is_t = false, is_f = false;
					ts_get_branch_edge_kinds(ub, s, &is_t, &is_f);
					if (is_t) {
						struct ts_range_set u = ts_rs_union(&es, &bc->cond.true_set);
						ts_rs_free(&es);
						es = u;
					}
					if (is_f) {
						struct ts_range_set u = ts_rs_union(&es, &bc->cond.false_set);
						ts_rs_free(&es);
						es = u;
					}
					if (is_t || is_f)
						next_tested = true;
					else
						es = ts_rs_clone(&cur.range);
				}
				edge_r = ts_rs_intersect(&cur.range, &es);
				ts_rs_free(&es);
			} else {
				edge_r = ts_rs_clone(&cur.range);
			}

			if (ts_rs_empty(&edge_r)) {
				ts_rs_free(&edge_r);
				continue;
			}
			if (next_tested && loop_range_is_clean(&edge_r, succs, nsucc)) {
				ts_rs_free(&edge_r);
				continue;
			}
			if (s->id == v->cur_bid) {
				ts_rs_free(&edge_r);
				clean = false;
				break;
			}
			struct ts_range_set *sr = &seen[next_tested ? 1 : 0][s->id];
			if (ts_rs_subset_of_set(&edge_r, sr)) {
				ts_rs_free(&edge_r);
				continue;
			}
			struct ts_range_set u = ts_rs_union(sr, &edge_r);
			ts_rs_widen(&u, TS_MAX_STATE_RANGE_INTERVALS);
			ts_rs_free(sr);
			*sr = u;
			if (sp == cap) {
				cap *= 2;
				wl = ts_xrealloc(wl, cap * sizeof(*wl));
			}
			wl[sp++] = (struct loop_work){
				.bid = s->id,
				.range = edge_r,
				.tested = next_tested,
			};
		}
		ts_rs_free(&cur.range);
	}

	while (sp > 0)
		ts_rs_free(&wl[--sp].range);
	free(wl);
	for (int t = 0; t < 2; t++) {
		for (unsigned int i = 0; i < v->nr_blocks; i++)
			ts_rs_free(&seen[t][i]);
		free(seen[t]);
	}
	for (unsigned int i = 0; i < nsucc; i++)
		ts_rs_free(&succs[i]);
	free(succs);
	return clean;
}

static void add_loop_pending_trylocks(struct ts_verifier *v, const bool *in_loop)
{
	if (v->cur_state.infeasible)
		return;

	struct expression **loop_calls = NULL;
	unsigned int nr_loop_calls = 0;
	for (unsigned int bid = 0; bid < v->nr_blocks; bid++) {
		if (!in_loop[bid])
			continue;
		struct ts_cfg_block *b = v->cfg->blocks[bid];
		for (unsigned int ei = 0; ei < b->nr_elems; ei++) {
			const struct ts_cfg_elem *el = &b->elems[ei];
			const void *k = elem_key(el);
			if (k && !elem_is_unevaluated(v->cfg, el) &&
			    el->kind == TS_ELEM_EXPR && el->expr &&
			    el->expr->type == EXPR_CALL && ts_get_trylock_callee(el->expr))
				expr_vec_add_uniq(&loop_calls, &nr_loop_calls,
						  ts_strip_noop_wrappers(el->expr));
		}
	}
	if (nr_loop_calls == 0)
		return;

	/* Precompute terminator trylock conditions for blocks inside the loop */
	struct ts_loop_block_cond *bconds = ts_xcalloc(v->nr_blocks, sizeof(*bconds));

	for (unsigned int bid = 0; bid < v->nr_blocks; bid++) {
		if (!in_loop[bid])
			continue;
		struct ts_cfg_block *b = v->cfg->blocks[bid];
		v->a->inline_expansion_count = 0;
		if (ts_get_terminator_trylock_cond(v->a, b, &bconds[bid].cond,
						   &bconds[bid].tbl, bconds[bid].casts,
						   &bconds[bid].ncasts)) {
			bconds[bid].valid = true;
			bconds[bid].call_key = ts_strip_noop_wrappers(bconds[bid].cond.call);
		}
	}

	/* Pass 1: discarded calls and untested local-assigned trylocks */
	struct expression **local_calls = NULL;
	unsigned int nr_local_calls = 0;

	for (unsigned int bid = 0; bid < v->nr_blocks; bid++) {
		if (!in_loop[bid])
			continue;
		struct ts_cfg_block *b = v->cfg->blocks[bid];
		unsigned int ctx = v->a->vmap.block_entry_ctx[bid];
		unsigned int upd = v->a->vmap.block_entry_upd[bid];

		for (unsigned int ei = 0; ei < b->nr_elems; ei++) {
			const struct ts_cfg_elem *el = &b->elems[ei];
			const void *k = elem_key(el);
			if (k && !elem_is_unevaluated(v->cfg, el)) {
				struct symbol *lhs_vd = NULL;
				struct expression *rhs = NULL;

				if (el->kind == TS_ELEM_EXPR && el->expr &&
				    el->expr->type == EXPR_CALL &&
				    expr_in_vec(v->discarded_calls, v->nr_discarded_calls, el->expr)) {
					ts_val_state_add_discarded(&v->cur_state, el->expr);
					ts_verifier_record_call_ctx(v, el->expr, ctx);
					struct ts_overwritten_def od = {
						.def_expr = el->expr,
						.def_ctx = ctx,
						.type = el->expr->ctype,
						.has_allowed = false,
						.from_earlier_iter = true,
					};
					ts_val_state_add_overwritten(&v->cur_state, od, true);
				} else if (el->kind == TS_ELEM_EXPR && el->expr &&
					   el->expr->type == EXPR_ASSIGNMENT && el->expr->op == '=') {
					if (ts_unwrap_direct_lval_sym(el->expr->left, &lhs_vd))
						rhs = el->expr->right;
				} else if (el->kind == TS_ELEM_DECL && el->decl && el->decl->initializer) {
					lhs_vd = el->decl;
					rhs = el->decl->initializer;
				}

				if (lhs_vd && rhs &&
				    ts_is_trackable_local_var(lhs_vd, v->escaped, v->nr_escaped)) {
					struct expression **dcalls = NULL;
					unsigned int ndc = 0;
					bool exhausted = false;
					expr_has_unmat_trylock(v, rhs, ctx, &v->cur_state,
							       false, true, &dcalls, &ndc,
							       &exhausted);

					bool any_in_loop = false;
					bool any_outside = false;
					for (unsigned int ci = 0; ci < ndc; ci++) {
						struct expression *ck =
							ts_strip_noop_wrappers(dcalls[ci]);
						if (expr_in_vec(loop_calls, nr_loop_calls, ck))
							any_in_loop = true;
						else
							any_outside = true;
					}

					bool tested = !exhausted;
					if (any_in_loop && !any_outside) {
						for (unsigned int ci = 0; ci < ndc; ci++) {
							struct expression *ck =
								ts_strip_noop_wrappers(dcalls[ci]);
							expr_vec_add_uniq(&local_calls,
									  &nr_local_calls, ck);
							if (tested &&
							    !call_cleanly_tested_in_loop(
								    v, in_loop, bconds, bid,
								    dcalls[ci], ctx))
								tested = false;
						}
					}
					free(dcalls);

					if ((exhausted || (any_in_loop && !any_outside && !tested)) &&
					    expr_has_unmat_trylock(v, rhs, ctx, &v->cur_state,
								   false, false, NULL, NULL,
								   NULL)) {
						struct ts_overwritten_def od = {
							.def_expr = rhs,
							.def_ctx = ctx,
							.type = ts_canonical_sym(lhs_vd),
							.has_allowed = false,
							.from_earlier_iter = true,
						};
						ts_val_state_add_overwritten(&v->cur_state, od, true);
					}
				}
			}
			ctx = ts_vmap_next_ctx(v->a, bid, &upd, k, ctx);
		}
	}

	/* Pass 2: inline trylock calls not cleanly partitioned on every path back to header */
	for (unsigned int bid = 0; bid < v->nr_blocks; bid++) {
		if (!in_loop[bid])
			continue;
		struct ts_cfg_block *b = v->cfg->blocks[bid];
		unsigned int ctx = v->a->vmap.block_entry_ctx[bid];
		unsigned int upd = v->a->vmap.block_entry_upd[bid];

		for (unsigned int ei = 0; ei < b->nr_elems; ei++) {
			const struct ts_cfg_elem *el = &b->elems[ei];
			const void *k = elem_key(el);
			if (k && !elem_is_unevaluated(v->cfg, el) &&
			    el->kind == TS_ELEM_EXPR && el->expr &&
			    el->expr->type == EXPR_CALL && ts_get_trylock_callee(el->expr)) {
				struct expression *ck = ts_strip_noop_wrappers(el->expr);
				if (!expr_in_vec(v->discarded_calls, v->nr_discarded_calls, el->expr) &&
				    !expr_in_vec(local_calls, nr_local_calls, ck) &&
				    !call_cleanly_tested_in_loop(v, in_loop, bconds,
								 bid, el->expr, ctx)) {
					ts_verifier_record_call_ctx(v, el->expr, ctx);
					struct ts_overwritten_def od = {
						.def_expr = el->expr,
						.def_ctx = ctx,
						.type = el->expr->ctype,
						.has_allowed = false,
						.from_earlier_iter = true,
					};
					ts_val_state_add_overwritten(&v->cur_state, od, true);
				}
			}
			ctx = ts_vmap_next_ctx(v->a, bid, &upd, k, ctx);
		}
	}

	free(loop_calls);
	free(local_calls);
	for (unsigned int bid = 0; bid < v->nr_blocks; bid++) {
		if (bconds[bid].valid) {
			ts_rs_free(&bconds[bid].cond.true_set);
			ts_rs_free(&bconds[bid].cond.false_set);
			ts_rs_free(&bconds[bid].cond.short_circuit_true);
			ts_rs_free(&bconds[bid].cond.short_circuit_false);
		}
	}
	free(bconds);
}

static void retire_irred_entry_state(struct ts_verifier *v, struct ts_val_state *dst,
				     const struct ts_val_state *es, bool use_ranges,
				     struct ts_val_state *common_attrs)
{
	if (es->infeasible)
		return;
	for (unsigned int k = 0; k < es->nr_discarded_calls; k++)
		ts_val_state_add_discarded(dst, es->discarded_calls[k]);
	for (unsigned int k = 0; k < es->nr_overwritten_defs; k++) {
		struct ts_overwritten_def cp = es->overwritten_defs[k];
		if (cp.has_allowed)
			cp.allowed = ts_rs_clone(&cp.allowed);
		ts_val_state_add_overwritten(dst, cp, true);
	}
	struct ts_val_state attr_st;
	if (use_ranges && common_attrs)
		attr_st = ts_val_state_clone(es);
	for (unsigned int k = 0; k < es->nr_unmat_defs; k++) {
		struct symbol *vd = es->unmat_defs[k].var;
		struct expression *def_expr = es->unmat_defs[k].def_expr;
		unsigned int def_ctx = es->unmat_defs[k].def_ctx;
		if (use_ranges) {
			const struct ts_range_set *vr = ts_val_state_find_var_const(es, vd);
			if (!trylock_def_may_acquire(v, es, def_expr, def_ctx, vd, vr,
						     common_attrs ? &attr_st : NULL))
				continue;
			struct ts_overwritten_def od = {
				.def_expr = def_expr,
				.def_ctx = def_ctx,
				.type = vd,
				.has_allowed = false,
				.from_earlier_iter = false,
			};
			if (vr) {
				od.has_allowed = true;
				od.allowed = ts_rs_clone(vr);
			} else {
				struct expression *dk = ts_strip_noop_wrappers(def_expr);
				const struct ts_range_set *er =
					dk ? ts_val_state_find_expr_const(es, dk) : NULL;
				struct ts_domain vdom;
				if (er && ts_domain_for_scalar(vd, &vdom)) {
					od.has_allowed = true;
					od.allowed = ts_rs_reproject(er, &vdom);
				}
			}
			ts_val_state_add_overwritten(dst, od, true);
		} else {
			struct ts_overwritten_def od = {
				.def_expr = def_expr,
				.def_ctx = def_ctx,
				.type = vd,
				.has_allowed = false,
				.from_earlier_iter = false,
			};
			ts_val_state_add_overwritten(dst, od, true);
		}
	}
	if (use_ranges && common_attrs) {
		ts_val_state_union(common_attrs, &attr_st);
		ts_val_state_free(&attr_st);
	}
}

static void enter_loop_header(struct ts_verifier *v, const bool *visited)
{
	bool *in_loop = ts_xcalloc(v->nr_blocks, sizeof(bool));
	unsigned int *wl = ts_xmalloc(v->nr_blocks * sizeof(*wl));
	unsigned int sp = 0;

	in_loop[v->cur_bid] = true;
	for (unsigned int i = 0; i < v->nr_back_preds; i++) {
		unsigned int id = v->back_preds[i]->id;
		if (!in_loop[id]) {
			in_loop[id] = true;
			wl[sp++] = id;
		}
	}

	bool irreducible = false;
	while (sp > 0) {
		unsigned int id = wl[--sp];
		if (id == v->cfg->entry->id) {
			irreducible = true;
			break;
		}
		struct ts_cfg_block *lb = v->cfg->blocks[id];
		for (unsigned int pi = 0; pi < lb->nr_preds; pi++) {
			struct ts_cfg_block *p = lb->preds[pi];
			if (!p || v->cfg->rpo_idx[p->id] == UINT_MAX)
				continue;
			if (!in_loop[p->id]) {
				in_loop[p->id] = true;
				wl[sp++] = p->id;
			}
		}
	}
	free(wl);

	if (irreducible) {
		bool *cycle = ts_xcalloc(v->nr_blocks, sizeof(bool));
		compute_scc_for_header(v->cfg, v->cur_bid, cycle);

		/*
		 * Irreducible cycle: secondary entries can bypass primary-entry
		 * guards/assignments. Under DFS reverse postorder, every block
		 * outside the cycle that reaches it has a strictly smaller RPO
		 * index and is already visited, so preserve per-entry narrowed
		 * ranges and common acquired/consumed attrs when retiring
		 * unmat_defs.
		 */
		struct ts_val_state clean, common_attrs;
		ts_val_state_init(&clean);
		ts_val_state_init(&common_attrs);
		common_attrs.infeasible = true;

		retire_irred_entry_state(v, &clean, &v->cur_state, true, &common_attrs);
		ts_val_state_free(&v->cur_state);
		v->cur_state = clean;

		for (unsigned int ri = 0; ri < v->cfg->nr_rpo; ri++) {
			struct ts_cfg_block *b = v->cfg->rpo[ri];
			if (!cycle[b->id] || b->id == v->cur_bid)
				continue;
			for (unsigned int pi = 0; pi < b->nr_preds; pi++) {
				struct ts_cfg_block *p = b->preds[pi];
				if (!p || cycle[p->id] || p->never_returns ||
				    v->cfg->rpo_idx[p->id] == UINT_MAX)
					continue;
				if (visited[p->id] && v->a->binfo[p->id].reachable &&
				    !v->block_exit_state[p->id].infeasible) {
					struct ts_fact_set els = { 0 };
					struct ts_val_state est =
						get_edge_state(v, p, b, &els);
					retire_irred_entry_state(v, &v->cur_state, &est,
								 true, &common_attrs);
					ts_fset_free(&els);
					ts_val_state_free(&est);
				}
			}
		}
		if (!common_attrs.infeasible) {
			for (unsigned int k = 0; k < common_attrs.nr_acquired_attrs; k++)
				ts_val_state_add_acquired(&v->cur_state,
							  common_attrs.acquired_attrs[k].call,
							  common_attrs.acquired_attrs[k].attr);
			for (unsigned int k = 0; k < common_attrs.nr_consumed_attrs; k++)
				ts_val_state_add_consumed_cap(
					&v->cur_state, common_attrs.consumed_attrs[k].call,
					common_attrs.consumed_attrs[k].attr,
					common_attrs.consumed_attrs[k].cap_idx);
		}
		ts_val_state_free(&common_attrs);

		add_loop_pending_trylocks(v, cycle);
		free(cycle);
	} else {
		/* Natural loop: save pre-loop ranges of modified vars, erase, then simulate 1 iter */
		struct ts_var_range_entry *pre_ranges = NULL;
		unsigned int nr_pre = 0;

		for (unsigned int bid = 0; bid < v->nr_blocks; bid++) {
			if (!in_loop[bid])
				continue;
			struct symbol *mv;
			FOR_EACH_PTR(v->a->vmap.block_mod_vars[bid], mv) {
				if (!find_unmat_def(&v->cur_state, mv)) {
					struct ts_range_set *vr = ts_val_state_find_var(&v->cur_state, mv);
					if (vr) {
						bool dup = false;
						for (unsigned int k = 0; k < nr_pre; k++) {
							if (pre_ranges[k].var == mv) {
								dup = true;
								break;
							}
						}
						if (!dup) {
							pre_ranges = ts_pow2_grow_buf(pre_ranges, nr_pre,
										      sizeof(*pre_ranges));
							pre_ranges[nr_pre].var = mv;
							pre_ranges[nr_pre].range = ts_rs_clone(vr);
							nr_pre++;
						}
					}
				}
				erase_modified_var(v, mv);
			} END_FOR_EACH_PTR(mv);
		}

		add_loop_pending_trylocks(v, in_loop);
		for (unsigned int i = 0; i < v->cur_state.nr_expr_ranges; i++)
			ts_rs_free(&v->cur_state.expr_ranges[i].range);
		v->cur_state.nr_expr_ranges = 0;
		v->cur_state.nr_sc_ops = 0;

		/* Skip 1-iter sim if inner back edge exists or infeasible or no pre_ranges */
		bool can_sim = !v->cur_state.infeasible && nr_pre > 0;
		for (unsigned int bid = 0; bid < v->nr_blocks && can_sim; bid++) {
			if (!in_loop[bid] || bid == v->cur_bid)
				continue;
			struct ts_cfg_block *lb = v->cfg->blocks[bid];
			for (unsigned int pi = 0; pi < lb->nr_preds; pi++) {
				struct ts_cfg_block *p = lb->preds[pi];
				if (p && in_loop[p->id] &&
				    v->cfg->rpo_idx[p->id] >= v->cfg->rpo_idx[bid]) {
					can_sim = false;
					break;
				}
			}
		}

		if (can_sim) {
			struct ts_val_state *sim = ts_xcalloc(v->nr_blocks, sizeof(*sim));
			bool *sim_valid = ts_xcalloc(v->nr_blocks, sizeof(bool));

			for (unsigned int ri = 0; ri < v->cfg->nr_rpo; ri++) {
				struct ts_cfg_block *lb = v->cfg->rpo[ri];
				unsigned int bid = lb->id;
				if (!in_loop[bid])
					continue;
				struct ts_val_state bs;
				if (bid == v->cur_bid) {
					bs = ts_val_state_clone(&v->cur_state);
				} else {
					ts_val_state_init(&bs);
					bs.infeasible = true;
					for (unsigned int pi = 0; pi < lb->nr_preds; pi++) {
						struct ts_cfg_block *p = lb->preds[pi];
						if (!p || !in_loop[p->id] || p->never_returns ||
						    !sim_valid[p->id] || sim[p->id].infeasible)
							continue;
						struct ts_val_state es = ts_val_state_clone(&sim[p->id]);
						constrain_val_state_on_edge(v, &es, p, lb);
						ts_val_state_union(&bs, &es);
						ts_val_state_free(&es);
					}
					prune_out_of_scope_vars(v, &bs, lb);
				}
				if (!bs.infeasible) {
					unsigned int ctx = v->a->vmap.block_entry_ctx[bid];
					unsigned int upd = v->a->vmap.block_entry_upd[bid];
					for (unsigned int ei = 0; ei < lb->nr_elems; ei++) {
						const struct ts_cfg_elem *el = &lb->elems[ei];
						const void *k = elem_key(el);
						if (el->kind == TS_ELEM_EXPR && el->expr &&
						    el->expr->type == EXPR_CALL &&
						    ts_get_trylock_callee(el->expr))
							ts_verifier_record_call_ctx(v, el->expr, ctx);
						update_val_state_for_elem(v, &bs, el, ctx);
						ctx = ts_vmap_next_ctx(v->a, bid, &upd, k, ctx);
					}
				}
				sim[bid] = bs;
				sim_valid[bid] = true;
			}

			struct ts_val_state back_st;
			ts_val_state_init(&back_st);
			back_st.infeasible = true;
			for (unsigned int i = 0; i < v->nr_back_preds; i++) {
				const struct ts_cfg_block *bp = v->back_preds[i];
				if (bp->never_returns || !sim_valid[bp->id] || sim[bp->id].infeasible)
					continue;
				struct ts_val_state es = ts_val_state_clone(&sim[bp->id]);
				constrain_val_state_on_edge(v, &es, bp, v->cur_bb);
				ts_val_state_union(&back_st, &es);
				ts_val_state_free(&es);
			}

			for (unsigned int i = 0; i < nr_pre; i++) {
				struct symbol *vd = pre_ranges[i].var;
				if (back_st.infeasible) {
					ts_val_state_set_var(&v->cur_state, vd,
							     ts_rs_clone(&pre_ranges[i].range));
				} else {
					struct ts_range_set *br = ts_val_state_find_var(&back_st, vd);
					struct ts_domain vdom;
					if (br && ts_domain_for_scalar(vd, &vdom)) {
						struct ts_range_set j = ts_rs_union(&pre_ranges[i].range, br);
						ts_rs_widen(&j, TS_MAX_STATE_RANGE_INTERVALS);
						struct ts_range_set full = ts_rs_full(&vdom);
						if (!ts_rs_subset_of_set(&full, &j))
							ts_val_state_set_var(&v->cur_state, vd, j);
						else
							ts_rs_free(&j);
						ts_rs_free(&full);
					}
				}
			}

			ts_val_state_free(&back_st);
			for (unsigned int bid = 0; bid < v->nr_blocks; bid++)
				if (sim_valid[bid])
					ts_val_state_free(&sim[bid]);
			free(sim);
			free(sim_valid);
		}

		for (unsigned int i = 0; i < nr_pre; i++)
			ts_rs_free(&pre_ranges[i].range);
		free(pre_ranges);
	}

	free(in_loop);
	for (unsigned int i = 0; i < v->cur_state.nr_expr_ranges; i++)
		ts_rs_free(&v->cur_state.expr_ranges[i].range);
	v->cur_state.nr_expr_ranges = 0;
	v->cur_state.nr_sc_ops = 0;
}

void ts_verifier_enter_block(struct ts_verifier *v, struct ts_block_info *binfo,
			     const bool *visited)
{
	free_joined_preds(v);
	if (v->cur_is_pure && !v->bundle_overflow[v->cur_bid]) {
		struct ts_bundle_list *bl = &v->pure_bundles[v->cur_bid];
		for (unsigned int i = 0; i < bl->nr; i++)
			prune_out_of_scope_vars(v, &bl->items[i].val_state, v->cur_bb);
	} else {
		prune_out_of_scope_vars(v, &v->cur_state, v->cur_bb);
	}

	if (v->nr_back_preds > 0)
		enter_loop_header(v, visited);

	if (v->cur_is_pure && !v->bundle_overflow[v->cur_bid] &&
	    v->pure_bundles[v->cur_bid].nr > 0) {
		struct ts_bundle_list *bl = &v->pure_bundles[v->cur_bid];
		struct ts_fact_set entry = ts_fset_clone(&bl->items[0].lockset);
		for (unsigned int i = 1; i < bl->nr; i++)
			intersect_fsets_quietly(v->a, &entry, &bl->items[i].lockset);
		ts_fset_free(&binfo->entry_set);
		binfo->entry_set = entry;
	}
	v->val_upd_idx = v->a->vmap.block_entry_upd[v->cur_bid];
	v->val_stmt_ctx = v->a->vmap.block_entry_ctx[v->cur_bid];
}

struct ts_live_unmat_item {
	struct expression *call;
	const struct ts_attr *attr;
	int cap_idx;
	unsigned int ncaps;
	struct ts_cap_expr cap;
	enum ts_lock_kind lk;
	struct position loc;
	bool from_earlier_iter;
};

static void live_unmat_add(struct ts_live_unmat_item **arr, unsigned int *nr,
			   struct ts_live_unmat_item it)
{
	for (unsigned int i = 0; i < *nr; i++) {
		if ((*arr)[i].call == it.call && (*arr)[i].attr == it.attr &&
		    (*arr)[i].cap_idx == it.cap_idx &&
		    (*arr)[i].from_earlier_iter == it.from_earlier_iter &&
		    ts_cap_equals(&(*arr)[i].cap, &it.cap))
			return;
	}
	*arr = ts_pow2_grow_buf(*arr, *nr, sizeof(**arr));
	(*arr)[(*nr)++] = it;
}

static void collect_live_unmat_expr(struct ts_verifier *v, struct expression *e,
				    unsigned int ctx_id, const struct ts_val_state *state,
				    bool use_state_defs, bool from_earlier_iter,
				    struct ts_live_unmat_item **out, unsigned int *nr_out,
				    struct ts_work_vis_set *vis)
{
	if (!e)
		return;
	unsigned int cap = 16, sp = 0;
	unsigned int steps = TS_MAX_TRYLOCK_SCAN_STEPS;
	struct ts_work_item *wl = ts_xmalloc(cap * sizeof(*wl));
	struct ts_range_eval_ctx fec = {
		.escaped = v->escaped,
		.nr_escaped = v->nr_escaped,
		.assume_deref_valid = true,
	};
	wl[sp++] = (struct ts_work_item){ e, ctx_id, use_state_defs };

	while (sp > 0) {
		if (steps-- == 0)
			break;
		struct ts_work_item it = wl[--sp];
		if (!it.e || ts_cfg_is_unevaluated(v->cfg, it.e))
			continue;
		struct expression *cur = ts_strip_noop_wrappers(it.e);
		if (!cur || ts_cfg_is_unevaluated(v->cfg, cur) ||
		    !work_vis_insert(vis, cur, it.ctx, it.use_state))
			continue;

		#define PUSH_L(SUB, C, US) do { \
			if (SUB) { \
				if (sp == cap) { cap *= 2; wl = ts_xrealloc(wl, cap * sizeof(*wl)); } \
				wl[sp++] = (struct ts_work_item){ (SUB), (C), (US) }; \
			} \
		} while (0)

		if (is_logical_op(cur)) {
			if (it.use_state && find_sc_op(state, cur) >= 0) {
				PUSH_L(cur->left, it.ctx, it.use_state);
				continue;
			}
			bool skip_rhs = false;
			struct ts_range_set lr;
			if (ts_eval_pure_expr_range(v->a, cur->left, state, &fec, 0, &lr)) {
				if (cur->op == SPECIAL_LOGICAL_AND && !ts_rs_may_be_nonzero(&lr))
					skip_rhs = true;
				else if (cur->op == SPECIAL_LOGICAL_OR && !ts_rs_may_be_zero(&lr))
					skip_rhs = true;
				ts_rs_free(&lr);
			}
			PUSH_L(cur->left, it.ctx, it.use_state);
			if (!skip_rhs)
				PUSH_L(cur->right, it.ctx, it.use_state);
			continue;
		}
		if (cur->type == EXPR_CALL) {
			if (ts_is_unevaluated_builtin_call(cur))
				continue;
			struct symbol *callee = ts_get_trylock_callee(cur);
			if (callee) {
				struct ts_analyzer *a = v->a;
				bool su = a->use_var_lookup;
				unsigned int sc = a->lookup_ctx;
				unsigned int *sp2 = a->lookup_ctx_ptr;
				a->use_var_lookup = true;
				a->lookup_ctx = lookup_call_ctx(v, cur, it.ctx);
				a->lookup_ctx_ptr = NULL;

				const struct ts_range_set *er =
					ts_val_state_find_expr_const(state, cur);
				struct ts_domain cdom = ts_get_trylock_call_domain(cur);

				for (struct ts_attr *at = ts_get_decl_attrs(callee); at;
				     at = at->next) {
					if (!ts_is_trylock_attr(at) ||
					    !ts_trylock_attr_applies_to(at, cur->ctype) ||
					    ts_val_state_has_acquired(state, cur, at) ||
					    ts_val_state_has_consumed(state, cur, at))
						continue;
					struct ts_range_set active;
					bool has_active =
						ts_get_trylock_success_set(at, &cdom, &active);
					if (er && has_active) {
						struct ts_range_set proj =
							ts_rs_reproject(er, &cdom);
						struct ts_range_set inter =
							ts_rs_intersect(&proj, &active);
						ts_rs_free(&proj);
						ts_rs_free(&active);
						active = inter;
						if (ts_rs_empty(&active)) {
							ts_rs_free(&active);
							continue;
						}
					}
					struct ts_cap_expr *caps = NULL;
					unsigned int ncaps = 0;
					ts_get_attr_caps(a, at, cur, callee, &caps, &ncaps);
					for (unsigned int k = 0; k < ncaps; k++) {
						if (!ts_cap_should_ignore(&caps[k]) &&
						    !caps[k].neg &&
						    !ts_val_state_has_consumed_cap(
							    state, cur, at, (int)k) &&
						    !cap_handled_by_other_state_attr(
							    v, cur, callee, at, &caps[k], state,
							    &cdom, has_active ? &active : NULL)) {
							live_unmat_add(out, nr_out,
								(struct ts_live_unmat_item){
									.call = cur,
									.attr = at,
									.cap_idx = (int)k,
									.ncaps = ncaps,
									.cap = caps[k],
									.lk = at->is_shared
										? TS_LK_SHARED
										: TS_LK_EXCLUSIVE,
									.loc = cur->pos,
									.from_earlier_iter =
										from_earlier_iter,
								});
						}
					}
					free(caps);
					if (has_active)
						ts_rs_free(&active);
				}

				a->use_var_lookup = su;
				a->lookup_ctx = sc;
				a->lookup_ctx_ptr = sp2;
			}
			PUSH_L(cur->fn, it.ctx, it.use_state);
			struct expression *arg;
			FOR_EACH_PTR(cur->args, arg) {
				PUSH_L(arg, it.ctx, it.use_state);
			} END_FOR_EACH_PTR(arg);
			continue;
		}
		struct expression *cl_init = get_compound_literal_init(cur);
		if (cl_init) {
			PUSH_L(cl_init, it.ctx, it.use_state);
			continue;
		}
		struct symbol *sym = NULL;
		if (ts_unwrap_direct_lval_sym(cur, &sym)) {
			struct symbol *canon = ts_canonical_sym(sym);
			if (it.use_state && canon) {
				const struct ts_unmat_def_entry *ud =
					find_unmat_def_const(state, canon);
				if (ud) {
					const struct ts_range_set *vr =
						ts_val_state_find_var_const(state, canon);
					if (trylock_def_may_acquire(v, state, ud->def_expr,
								    ud->def_ctx, canon, vr, NULL))
						PUSH_L(ud->def_expr, ud->def_ctx, false);
					continue;
				}
			}
			unsigned int sub_ctx = it.ctx;
			struct expression *def_e = ts_vmap_lookup_value_expr(v->a, sym, &sub_ctx);
			if (def_e) {
				const struct ts_range_set *vr =
					canon ? ts_val_state_find_var_const(state, canon) : NULL;
				if (!vr || trylock_def_may_acquire(v, state, def_e, sub_ctx,
								   canon, vr, NULL))
					PUSH_L(def_e, sub_ctx, false);
			}
			continue;
		}
		if (cur->type == EXPR_STATEMENT) {
			PUSH_L(get_stmt_expr_last(cur), it.ctx, it.use_state);
			continue;
		}
		if (cur->type == EXPR_VALUE) {
			if (expr_ts_orig_index(cur))
				PUSH_L(expr_ts_orig_index(cur), it.ctx, it.use_state);
			if (expr_ts_orig_base(cur))
				PUSH_L(expr_ts_orig_base(cur), it.ctx, it.use_state);
			continue;
		}
		if ((cur->ts_is_member_deref || cur->ts_is_addrof ||
		     cur->ts_is_array_decay || cur->ts_is_fn_decay) &&
		    expr_ts_orig_base(cur)) {
			PUSH_L(expr_ts_orig_base(cur), it.ctx, it.use_state);
			continue;
		}
		switch (cur->type) {
		case EXPR_PREOP:
		case EXPR_POSTOP:
			PUSH_L(cur->unop, it.ctx, it.use_state);
			break;
		case EXPR_BINOP:
		case EXPR_ASSIGNMENT:
		case EXPR_COMPARE:
		case EXPR_LOGICAL:
		case EXPR_COMMA:
			PUSH_L(cur->left, it.ctx, it.use_state);
			PUSH_L(cur->right, it.ctx, it.use_state);
			break;
		case EXPR_CAST:
		case EXPR_FORCE_CAST:
		case EXPR_IMPLIED_CAST:
			PUSH_L(cur->cast_expression, it.ctx, it.use_state);
			break;
		case EXPR_CONDITIONAL:
		case EXPR_SELECT: {
			bool may_t = true, may_f = true;
			struct ts_range_set cr;
			if (ts_eval_pure_expr_range(v->a, cur->conditional, state, &fec, 0, &cr)) {
				may_t = ts_rs_may_be_nonzero(&cr);
				may_f = ts_rs_may_be_zero(&cr);
				ts_rs_free(&cr);
			}
			PUSH_L(cur->conditional, it.ctx, it.use_state);
			if (may_t && cur->cond_true)
				PUSH_L(cur->cond_true, it.ctx, it.use_state);
			if (may_f)
				PUSH_L(cur->cond_false, it.ctx, it.use_state);
			break;
		}
		case EXPR_SLICE:
			PUSH_L(cur->base, it.ctx, it.use_state);
			break;
		case EXPR_INITIALIZER: {
			struct expression *sub;
			FOR_EACH_PTR(cur->expr_list, sub) {
				PUSH_L(sub, it.ctx, it.use_state);
			} END_FOR_EACH_PTR(sub);
			break;
		}
		case EXPR_POS:
			PUSH_L(cur->init_expr, it.ctx, it.use_state);
			break;
		case EXPR_IDENTIFIER:
			PUSH_L(cur->ident_expression, it.ctx, it.use_state);
			break;
		case EXPR_INDEX:
			PUSH_L(cur->idx_expression, it.ctx, it.use_state);
			break;
		default:
			break;
		}
		#undef PUSH_L
	}
	free(wl);
}

struct ts_call_caps {
	const struct ts_cap_expr *caps[4];
	unsigned int nr[4];
};

/*
 * Can the trylocks under @e interact with the capabilities a call names at
 * all? This is a cheap test done before trylock_def_may_acquire(), which
 * forks the definition's outcomes: a call that only names unrelated
 * capabilities does not need that answer.
 */
static bool live_unmat_expr_touches(struct ts_verifier *v, struct expression *e,
				    unsigned int ctx_id, const struct ts_val_state *state,
				    const struct ts_call_caps *cc)
{
	struct ts_live_unmat_item *items = NULL;
	unsigned int nitems = 0;
	struct ts_work_vis_set vis = { 0 };
	bool ret = false;

	collect_live_unmat_expr(v, e, ctx_id, state, false, false, &items, &nitems, &vis);
	work_vis_free(&vis);
	for (unsigned int k = 0; k < nitems && !ret; k++) {
		for (unsigned int g = 0; g < 4 && !ret; g++) {
			for (unsigned int j = 0; j < cc->nr[g] && !ret; j++)
				ret = ts_cap_matches(&items[k].cap, &cc->caps[g][j]);
		}
	}
	free(items);
	return ret;
}

static void apply_intervening_call_to_state(struct ts_verifier *v, struct ts_val_state *state,
					    const struct ts_fact_set *fset, struct symbol *callee,
					    struct position loc, unsigned int stmt_ctx,
					    struct expression *extra_root,
					    const struct ts_cap_expr *excl_caps,
					    unsigned int n_excl,
					    const struct ts_cap_expr *rel_caps,
					    unsigned int n_rel,
					    const struct ts_cap_expr *ea_caps,
					    unsigned int n_ea,
					    const struct ts_cap_expr *sa_caps,
					    unsigned int n_sa,
					    struct ts_diag_list *dl)
{
	if (state->infeasible)
		return;
	if (state->nr_unmat_defs == 0 && state->nr_overwritten_defs == 0 &&
	    state->nr_discarded_calls == 0 && v->nr_cur_block_trylocks == 0 && !extra_root)
		return;

	struct ts_live_unmat_item *items = NULL;
	unsigned int nitems = 0;
	struct ts_work_vis_set vis = { 0 };
	struct ts_work_vis_set earlier_vis = { 0 };
	const struct ts_val_state empty_st = { 0 };
	const struct ts_call_caps cc = {
		.caps = { excl_caps, rel_caps, ea_caps, sa_caps },
		.nr = { n_excl, n_rel, n_ea, n_sa },
	};

	for (unsigned int i = 0; i < state->nr_unmat_defs; i++) {
		struct symbol *vd = state->unmat_defs[i].var;
		const struct ts_range_set *vr = ts_val_state_find_var_const(state, vd);
		if (!live_unmat_expr_touches(v, state->unmat_defs[i].def_expr,
					     state->unmat_defs[i].def_ctx, state, &cc))
			continue;
		if (trylock_def_may_acquire(v, state, state->unmat_defs[i].def_expr,
					    state->unmat_defs[i].def_ctx, vd, vr, NULL))
			collect_live_unmat_expr(v, state->unmat_defs[i].def_expr,
						state->unmat_defs[i].def_ctx, state, false,
						false, &items, &nitems, &vis);
	}
	for (unsigned int i = 0; i < state->nr_overwritten_defs; i++) {
		const struct ts_overwritten_def *od = &state->overwritten_defs[i];
		const struct ts_range_set *al = od->has_allowed ? &od->allowed : NULL;
		const struct ts_val_state *ods = od->from_earlier_iter ? &empty_st : state;
		struct ts_work_vis_set *odv = od->from_earlier_iter ? &earlier_vis : &vis;
		if (!live_unmat_expr_touches(v, od->def_expr, od->def_ctx, ods, &cc))
			continue;
		if (trylock_def_may_acquire(v, ods, od->def_expr, od->def_ctx,
					    od->type, al, NULL))
			collect_live_unmat_expr(v, od->def_expr, od->def_ctx, ods, false,
						od->from_earlier_iter, &items, &nitems, odv);
	}
	for (unsigned int i = 0; i < state->nr_discarded_calls; i++) {
		struct expression *ce = state->discarded_calls[i];
		collect_live_unmat_expr(v, ce, lookup_call_ctx(v, ce, stmt_ctx), state, false,
					false, &items, &nitems, &vis);
	}
	for (unsigned int i = 0; i < v->nr_cur_block_trylocks; i++) {
		struct expression *ce = v->cur_block_trylocks[i];
		collect_live_unmat_expr(v, ce, lookup_call_ctx(v, ce, stmt_ctx), state, false,
					false, &items, &nitems, &vis);
	}
	if (extra_root)
		collect_live_unmat_expr(v, extra_root, stmt_ctx, state, true,
					false, &items, &nitems, &vis);
	work_vis_free(&vis);
	work_vis_free(&earlier_vis);

	if (nitems == 0)
		return;

	struct ts_analyzer *a = v->a;

	/* 1. locks_excluded */
	if (fset) {
		for (unsigned int j = 0; j < n_excl; j++) {
			if (ts_cap_should_ignore(&excl_caps[j]) || excl_caps[j].neg)
				continue;
			int idx = ts_fset_find(a, fset, &excl_caps[j]);
			if (idx >= 0 && !a->facts[fset->ids[idx]].cap.neg)
				continue;
			for (unsigned int k = 0; k < nitems; k++) {
				if (ts_cap_matches(&items[k].cap, &excl_caps[j])) {
					char name[256];
					ts_cap_to_string(&excl_caps[j], name, sizeof(name));
					ts_warn_fun_excludes_lock(a, excl_caps[j].cap_kind,
						callee->ident ? callee->ident->name : "",
						name, loc, dl);
					break;
				}
			}
		}
	}

	/* 2. release_capability / release_shared_capability / release_generic_capability */
	for (unsigned int j = 0; j < n_rel; j++) {
		if (ts_cap_should_ignore(&rel_caps[j]) || rel_caps[j].neg)
			continue;
		int idx = fset ? ts_fset_find(a, fset, &rel_caps[j]) : -1;
		bool held = (idx >= 0 && !a->facts[fset->ids[idx]].cap.neg);
		struct expression **warned_calls = NULL;
		unsigned int nr_warned = 0;
		for (unsigned int k = 0; k < nitems; k++) {
			if (!ts_cap_matches(&items[k].cap, &rel_caps[j]) ||
			    (!items[k].from_earlier_iter &&
			     ts_val_state_has_consumed_cap(state, items[k].call, items[k].attr,
							   items[k].cap_idx)))
				continue;
			if (held) {
				struct ts_fact ef = a->facts[fset->ids[idx]];
				if (ef.cap.reentrant && ef.kind == items[k].lk)
					continue;
				if (!expr_in_vec(warned_calls, nr_warned, items[k].call)) {
					struct ts_fact_set tmp = { 0 };
					ts_fset_add_id(&tmp, fset->ids[idx]);
					unsigned int fid = ts_fact_create(a, items[k].cap,
									  items[k].lk,
									  items[k].loc,
									  TS_FS_ACQUIRED, 0);
					ts_add_lock(a, &tmp, fid, true, dl);
					ts_fset_free(&tmp);
					expr_vec_add_uniq(&warned_calls, &nr_warned,
							  items[k].call);
				}
				if (!items[k].from_earlier_iter && !rel_caps[j].reentrant)
					ts_val_state_add_consumed_cap_n(
						state, items[k].call, items[k].attr,
						items[k].cap_idx, items[k].ncaps);
			} else if (!items[k].from_earlier_iter &&
				   (fset || !rel_caps[j].reentrant)) {
				ts_val_state_add_consumed_cap_n(state, items[k].call,
								items[k].attr, items[k].cap_idx,
								items[k].ncaps);
			}
		}
		free(warned_calls);
	}

	/* 3. acquire_capability / acquire_shared_capability */
	if (fset) {
		const struct ts_cap_expr *acq_arrs[2] = { ea_caps, sa_caps };
		unsigned int acq_cnts[2] = { n_ea, n_sa };
		enum ts_lock_kind acq_lks[2] = { TS_LK_EXCLUSIVE, TS_LK_SHARED };
		for (int pass = 0; pass < 2; pass++) {
			const struct ts_cap_expr *arr = acq_arrs[pass];
			unsigned int n = acq_cnts[pass];
			enum ts_lock_kind acq_lk = acq_lks[pass];
			for (unsigned int j = 0; j < n; j++) {
				if (ts_cap_should_ignore(&arr[j]) || arr[j].neg)
					continue;
				int idx = ts_fset_find(a, fset, &arr[j]);
				if (idx >= 0 && !a->facts[fset->ids[idx]].cap.neg)
					continue;
				bool warned = false;
				for (unsigned int k = 0; k < nitems; k++) {
					if (!ts_cap_matches(&items[k].cap, &arr[j]) ||
					    (!items[k].from_earlier_iter &&
					     ts_val_state_has_consumed_cap(state, items[k].call,
									   items[k].attr,
									   items[k].cap_idx)))
						continue;
					if (arr[j].reentrant && items[k].lk == acq_lk)
						continue;
					if (!warned) {
						struct ts_fact_set tmp = { 0 };
						unsigned int prev_id =
							ts_fact_create(a, items[k].cap,
								       items[k].lk, items[k].loc,
								       TS_FS_ACQUIRED, 0);
						ts_fset_add_id(&tmp, prev_id);
						unsigned int acq_id =
							ts_fact_create(a, arr[j], acq_lk, loc,
								       TS_FS_ACQUIRED, 0);
						ts_add_lock(a, &tmp, acq_id, true, dl);
						ts_fset_free(&tmp);
						warned = true;
					}
					if (!items[k].from_earlier_iter && !arr[j].reentrant)
						ts_val_state_add_consumed_cap_n(
							state, items[k].call, items[k].attr,
							items[k].cap_idx, items[k].ncaps);
				}
			}
		}
	}

	free(items);
}

static void handle_intervening_call_effects_impl(struct ts_verifier *v,
						 struct ts_val_state *single_state,
						 const struct ts_fact_set *fset,
						 struct symbol *callee,
						 struct expression *call_exp,
						 struct ts_sexpr *self_se, struct position loc,
						 unsigned int stmt_ctx,
						 struct expression *extra_root,
						 struct ts_diag_list *single_dl)
{
	if (!callee)
		return;
	struct ts_attr *attrs = ts_get_decl_attrs(callee);
	if (!attrs)
		return;

	bool has_rel = false, has_other = false;
	for (struct ts_attr *at = attrs; at; at = at->next) {
		switch (at->kind) {
		case TS_ATTR_RELEASE_CAPABILITY:
		case TS_ATTR_RELEASE_SHARED_CAPABILITY:
		case TS_ATTR_RELEASE_GENERIC_CAPABILITY:
			has_rel = true;
			break;
		case TS_ATTR_ACQUIRE_CAPABILITY:
		case TS_ATTR_ACQUIRE_SHARED_CAPABILITY:
		case TS_ATTR_LOCKS_EXCLUDED:
			has_other = true;
			break;
		default:
			break;
		}
	}
	if (!has_rel && (!fset || !has_other))
		return;

	struct ts_analyzer *a = v->a;
	bool su = a->use_var_lookup;
	unsigned int sc = a->lookup_ctx;
	unsigned int *sp = a->lookup_ctx_ptr;
	a->use_var_lookup = true;
	a->lookup_ctx = stmt_ctx;
	a->lookup_ctx_ptr = NULL;

	struct ts_cap_expr *excl_caps = NULL, *rel_caps = NULL;
	struct ts_cap_expr *ea_caps = NULL, *sa_caps = NULL;
	unsigned int n_excl = 0, n_rel = 0, n_ea = 0, n_sa = 0;

	for (struct ts_attr *at = attrs; at; at = at->next) {
		switch (at->kind) {
		case TS_ATTR_LOCKS_EXCLUDED:
			if (fset)
				ts_get_attr_caps_self(a, at, call_exp, callee, self_se,
						      &excl_caps, &n_excl);
			break;
		case TS_ATTR_RELEASE_CAPABILITY:
		case TS_ATTR_RELEASE_SHARED_CAPABILITY:
		case TS_ATTR_RELEASE_GENERIC_CAPABILITY:
			ts_get_attr_caps_self(a, at, call_exp, callee, self_se,
					      &rel_caps, &n_rel);
			break;
		case TS_ATTR_ACQUIRE_CAPABILITY:
		case TS_ATTR_ACQUIRE_SHARED_CAPABILITY:
			if (fset) {
				if (at->is_shared)
					ts_get_attr_caps_self(a, at, call_exp, callee, self_se,
							      &sa_caps, &n_sa);
				else
					ts_get_attr_caps_self(a, at, call_exp, callee, self_se,
							      &ea_caps, &n_ea);
			}
			break;
		default:
			break;
		}
	}

	a->use_var_lookup = su;
	a->lookup_ctx = sc;
	a->lookup_ctx_ptr = sp;

	if (n_excl || n_rel || n_ea || n_sa) {
		if (single_state) {
			apply_intervening_call_to_state(v, single_state, fset, callee, loc,
							stmt_ctx, extra_root,
							excl_caps, n_excl, rel_caps, n_rel,
							ea_caps, n_ea, sa_caps, n_sa, single_dl);
		} else if (!v->cur_is_pure || v->bundle_overflow[v->cur_bid]) {
			apply_intervening_call_to_state(v, &v->cur_state, fset, callee, loc,
							stmt_ctx, extra_root,
							excl_caps, n_excl, rel_caps, n_rel,
							ea_caps, n_ea, sa_caps, n_sa, NULL);
		} else {
			struct ts_diag_list dl;
			ts_diag_list_init(&dl, true);
			struct ts_bundle_list *bl = &v->pure_bundles[v->cur_bid];
			for (unsigned int i = 0; i < bl->nr; i++)
				apply_intervening_call_to_state(v, &bl->items[i].val_state,
								fset ? &bl->items[i].lockset
								     : NULL,
								callee, loc, stmt_ctx, extra_root,
								excl_caps, n_excl, rel_caps, n_rel,
								ea_caps, n_ea, sa_caps, n_sa, &dl);
			ts_diag_merge_into(&a->diags, &dl);
			ts_diag_list_free(&dl);
		}
	}

	free(excl_caps);
	free(rel_caps);
	free(ea_caps);
	free(sa_caps);
}

static void handle_intervening_call_effects(struct ts_verifier *v, const struct ts_fact_set *fset,
					    struct symbol *callee, struct expression *call_exp,
					    struct ts_sexpr *self_se, struct position loc,
					    unsigned int stmt_ctx, struct expression *extra_root)
{
	handle_intervening_call_effects_impl(v, NULL, fset, callee, call_exp, self_se, loc,
					     stmt_ctx, extra_root, NULL);
}

static struct expression *cleanup_extra_root(struct ts_verifier *v, struct symbol *decl)
{
	bool sc_is_expr = false;
	void *scope = ts_cfg_get_var_scope(v->cfg, decl, &sc_is_expr);
	return (sc_is_expr && scope &&
		((struct expression *)scope)->type == EXPR_STATEMENT)
		       ? get_stmt_expr_last((struct expression *)scope)
		       : NULL;
}

void ts_verifier_handle_elem(struct ts_verifier *v, const struct ts_cfg_elem *elem,
			     const struct ts_fact_set *fset)
{
	if (elem->kind == TS_ELEM_STMT && elem->stmt && elem->stmt->type == STMT_RETURN) {
		v->cur_seen_ret = true;
		v->pre_ret_ctx[v->cur_bid] = v->val_stmt_ctx;
		if (!v->cur_is_pure || v->bundle_overflow[v->cur_bid]) {
			ts_fset_free(&v->pre_ret_lockset[v->cur_bid]);
			v->pre_ret_lockset[v->cur_bid] = ts_fset_clone(fset);
			ts_val_state_free(&v->pre_ret_state[v->cur_bid]);
			v->pre_ret_state[v->cur_bid] = ts_val_state_clone(&v->cur_state);
		}
	}

	const void *k = elem_key(elem);
	if (!k || elem_is_unevaluated(v->cfg, elem)) {
		v->val_stmt_ctx = ts_vmap_next_ctx(v->a, v->cur_bid, &v->val_upd_idx,
						   k, v->val_stmt_ctx);
		return;
	}

	if (elem->kind == TS_ELEM_EXPR && elem->expr && elem->expr->type == EXPR_CALL) {
		struct symbol *callee = ts_get_call_decl(elem->expr);
		if (callee)
			handle_intervening_call_effects(v, fset, callee, elem->expr, NULL,
							elem->expr->pos, v->val_stmt_ctx, NULL);
		if (ts_get_trylock_callee(elem->expr)) {
			ts_verifier_record_call_ctx(v, elem->expr, v->val_stmt_ctx);
			expr_vec_add_uniq(&v->cur_block_trylocks, &v->nr_cur_block_trylocks,
					  elem->expr);
		}
	}

	if (!v->cur_is_pure || v->bundle_overflow[v->cur_bid]) {
		update_val_state_for_elem(v, &v->cur_state, elem, v->val_stmt_ctx);
	} else {
		struct ts_bundle_list *bl = &v->pure_bundles[v->cur_bid];
		for (unsigned int i = 0; i < bl->nr; i++)
			update_val_state_for_elem(v, &bl->items[i].val_state, elem, v->val_stmt_ctx);
	}

	v->val_stmt_ctx = ts_vmap_next_ctx(v->a, v->cur_bid, &v->val_upd_idx, k, v->val_stmt_ctx);
}

void ts_verifier_handle_cleanup(struct ts_verifier *v, const struct ts_cfg_elem *elem,
				const struct ts_fact_set *fset)
{
	if (!v || !elem || v->cur_seen_ret || elem->kind != TS_ELEM_CLEANUP || !elem->decl ||
	    elem_is_unevaluated(v->cfg, elem))
		return;
	struct symbol *callee = cleanup_callee_of(elem->expr);
	if (!callee)
		return;
	struct expression *call_exp =
		(elem->expr && elem->expr->type == EXPR_CALL) ? elem->expr : NULL;
	struct ts_sexpr *self_se = call_exp ? NULL : ts_translate_var_sexpr(v->a, elem->decl);
	struct expression *extra_root = cleanup_extra_root(v, elem->decl);
	handle_intervening_call_effects(v, fset, callee, call_exp, self_se,
					elem->decl->pos, v->val_stmt_ctx, extra_root);
}

void ts_verifier_advance_ctx(struct ts_verifier *v, const struct ts_cfg_elem *elem)
{
	if (!v || !elem)
		return;
	v->val_stmt_ctx = ts_vmap_next_ctx(v->a, v->cur_bid, &v->val_upd_idx,
					   elem_key(elem), v->val_stmt_ctx);
}

void ts_verifier_add_returned_trylock_caps(struct ts_verifier *v, struct statement *ret_stmt,
					   struct symbol *cleanup_callee, struct symbol *cleanup_var,
					   struct ts_fact_set *fset)
{
	if (!ret_stmt || !ret_stmt->ret_value || !cleanup_callee)
		return;
	struct ts_cap_expr *released = NULL;
	unsigned int nr_rel = 0;
	struct expression *cl_call = (cleanup_var && cleanup_var->cleanup &&
				      cleanup_var->cleanup->type == EXPR_CALL)
					     ? cleanup_var->cleanup : NULL;
	struct ts_sexpr *self_se = cl_call ? NULL : ts_translate_var_sexpr(v->a, cleanup_var);

	for (struct ts_attr *at = ts_get_decl_attrs(cleanup_callee); at; at = at->next) {
		if (at->kind == TS_ATTR_RELEASE_CAPABILITY ||
		    at->kind == TS_ATTR_RELEASE_SHARED_CAPABILITY ||
		    at->kind == TS_ATTR_RELEASE_GENERIC_CAPABILITY)
			ts_get_attr_caps_self(v->a, at, cl_call, cleanup_callee, self_se,
					      &released, &nr_rel);
	}
	if (nr_rel == 0) {
		free(released);
		return;
	}

	struct ts_pending_acq *acqs = NULL;
	unsigned int nr_acqs = 0;
	if (v->cur_is_pure && !v->bundle_overflow[v->cur_bid]) {
		struct ts_bundle_list *bl = &v->pure_bundles[v->cur_bid];
		for (unsigned int bi = 0; bi < bl->nr; bi++) {
			struct ts_work_vis_set vis = { 0 };
			collect_trylock_acquires(v, ret_stmt->ret_value, v->pre_ret_ctx[v->cur_bid],
						 &bl->items[bi].val_state, true, true,
						 &acqs, &nr_acqs, &vis);
			work_vis_free(&vis);
		}
	} else {
		struct ts_work_vis_set vis = { 0 };
		collect_trylock_acquires(v, ret_stmt->ret_value, v->pre_ret_ctx[v->cur_bid],
					 &v->cur_state, true, true, &acqs, &nr_acqs, &vis);
		work_vis_free(&vis);
	}

	for (unsigned int i = 0; i < nr_acqs; i++) {
		if (ts_fset_find(v->a, fset, &acqs[i].cap) >= 0)
			continue;
		bool matches_rel = false;
		for (unsigned int j = 0; j < nr_rel; j++) {
			if (ts_cap_matches(&released[j], &acqs[i].cap)) {
				matches_rel = true;
				break;
			}
		}
		if (!matches_rel)
			continue;
		struct ts_cap_expr neg_c = ts_cap_negate(acqs[i].cap);
		ts_fset_remove(v->a, fset, &neg_c);
		unsigned int fid = ts_fact_create(v->a, acqs[i].cap, acqs[i].lk,
						  acqs[i].loc, TS_FS_ACQUIRED, 0);
		ts_fset_add_id(fset, fid);
		v->injected_cleanups = ts_pow2_grow_buf(v->injected_cleanups,
							v->nr_injected_cleanups,
							sizeof(*v->injected_cleanups));
		v->injected_cleanups[v->nr_injected_cleanups++] = (struct ts_injected_cleanup_cap){
			.bid = v->cur_bid,
			.cleanup_var = cleanup_var,
			.cap = acqs[i].cap,
			.lk = acqs[i].lk,
		};
	}

	free(acqs);
	free(released);
}

static const struct ts_injected_cleanup_cap *
find_injected_cleanup_cap(const struct ts_verifier *v, unsigned int bid,
			  struct symbol *cleanup_var, const struct ts_cap_expr *cap)
{
	for (unsigned int i = 0; i < v->nr_injected_cleanups; i++) {
		if (v->injected_cleanups[i].bid == bid &&
		    v->injected_cleanups[i].cleanup_var == cleanup_var &&
		    ts_cap_matches(&v->injected_cleanups[i].cap, cap))
			return &v->injected_cleanups[i];
	}
	return NULL;
}

static void apply_scope_exit_cleanups(struct ts_verifier *v, struct ts_fact_set *state_set,
				      const struct ts_cfg_block *b, bool only_after_ret,
				      const struct ts_fact_set *pre_ret_set,
				      struct ts_diag_list *dl)
{
	struct ts_analyzer *a = v->a;
	bool seen_ret = false;
	unsigned int upd = a->vmap.block_entry_upd[b->id];
	unsigned int stmt_ctx = a->vmap.block_entry_ctx[b->id];

	bool saved_use = a->use_var_lookup;
	unsigned int saved_ctx = a->lookup_ctx;
	unsigned int *saved_ptr = a->lookup_ctx_ptr;
	a->use_var_lookup = true;
	a->lookup_ctx_ptr = &stmt_ctx;

	for (unsigned int ei = 0; ei < b->nr_elems; ei++) {
		const struct ts_cfg_elem *el = &b->elems[ei];
		const void *k = elem_key(el);
		if (elem_is_unevaluated(v->cfg, el))
			continue;

		unsigned int pre_ctx = stmt_ctx;
		a->lookup_ctx_ptr = &pre_ctx;

		struct symbol *callee = NULL;
		struct expression *call_exp = NULL;
		struct ts_sexpr *self_se = NULL;
		struct position loc = { 0 };
		bool apply = false;

		if (el->kind == TS_ELEM_CLEANUP) {
			if ((only_after_ret && !seen_ret) || (!only_after_ret && seen_ret)) {
				stmt_ctx = ts_vmap_next_ctx(a, b->id, &upd, k, stmt_ctx);
				continue;
			}
			callee = cleanup_callee_of(el->expr);
			if (callee && el->decl) {
				call_exp = (el->expr && el->expr->type == EXPR_CALL) ? el->expr : NULL;
				self_se = call_exp ? NULL : ts_translate_var_sexpr(a, el->decl);
				loc = el->decl->pos;
				apply = true;
			}
		} else {
			if (el->kind == TS_ELEM_STMT && el->stmt && el->stmt->type == STMT_RETURN) {
				seen_ret = true;
			} else if (!only_after_ret && !seen_ret &&
				   el->kind == TS_ELEM_EXPR && el->expr &&
				   el->expr->type == EXPR_CALL) {
				callee = ts_get_call_decl(el->expr);
				call_exp = el->expr;
				loc = el->expr->pos;
				apply = (callee != NULL);
			}
		}

		stmt_ctx = ts_vmap_next_ctx(a, b->id, &upd, k, stmt_ctx);
		if (!apply || !callee || !ts_get_decl_attrs(callee))
			continue;

		struct ts_cap_expr *ea = NULL, *sa = NULL;
		struct ts_cap_expr *excl_rem = NULL, *sh_rem = NULL, *gen_rem = NULL;
		unsigned int n_ea = 0, n_sa = 0;
		unsigned int n_excl_rem = 0, n_sh_rem = 0, n_gen_rem = 0;

		for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
			switch (at->kind) {
			case TS_ATTR_ACQUIRE_CAPABILITY:
			case TS_ATTR_ACQUIRE_SHARED_CAPABILITY:
				if (at->is_shared)
					ts_get_attr_caps_self(a, at, call_exp, callee, self_se, &sa, &n_sa);
				else
					ts_get_attr_caps_self(a, at, call_exp, callee, self_se, &ea, &n_ea);
				break;
			case TS_ATTR_RELEASE_CAPABILITY:
				ts_get_attr_caps_self(a, at, call_exp, callee, self_se,
						      &excl_rem, &n_excl_rem);
				break;
			case TS_ATTR_RELEASE_SHARED_CAPABILITY:
				ts_get_attr_caps_self(a, at, call_exp, callee, self_se,
						      &sh_rem, &n_sh_rem);
				break;
			case TS_ATTR_RELEASE_GENERIC_CAPABILITY:
				ts_get_attr_caps_self(a, at, call_exp, callee, self_se,
						      &gen_rem, &n_gen_rem);
				break;
			case TS_ATTR_LOCKS_EXCLUDED:
				if (dl && pre_ret_set) {
					struct ts_cap_expr *ex = NULL;
					unsigned int nex = 0;
					ts_get_attr_caps_self(a, at, call_exp, callee, self_se, &ex, &nex);
					for (unsigned int j = 0; j < nex; j++) {
						if (!ts_cap_should_ignore(&ex[j]) &&
						    ts_fset_find(a, pre_ret_set, &ex[j]) < 0 &&
						    ts_fset_find(a, state_set, &ex[j]) >= 0) {
							char name[256];
							ts_cap_to_string(&ex[j], name, sizeof(name));
							ts_warn_fun_excludes_lock(a, ex[j].cap_kind,
								callee->ident ? callee->ident->name : "",
								name, loc, dl);
						}
					}
					free(ex);
				}
				break;
			case TS_ATTR_ASSERT_CAPABILITY:
			case TS_ATTR_ASSERT_SHARED_CAPABILITY: {
				struct ts_cap_expr *al = NULL;
				unsigned int nal = 0;
				ts_get_attr_caps_self(a, at, call_exp, callee, self_se, &al, &nal);
				for (unsigned int j = 0; j < nal; j++) {
					if (!ts_cap_should_ignore(&al[j]) &&
					    ts_fset_find(a, state_set, &al[j]) < 0) {
						struct ts_cap_expr neg_c = ts_cap_negate(al[j]);
						ts_fset_remove(a, state_set, &neg_c);
						unsigned int fid = ts_fact_create(a, al[j],
							at->is_shared ? TS_LK_SHARED : TS_LK_EXCLUSIVE,
							loc, TS_FS_ASSERTED, 0);
						ts_fset_add_id(state_set, fid);
					}
				}
				free(al);
				break;
			}
			default:
				break;
			}
		}

		/* Unlock (diagnose per-outcome failures/mismatches suppressed on lb->fset) */
		struct ts_cap_expr *rem_arrs[3] = { excl_rem, sh_rem, gen_rem };
		unsigned int rem_cnts[3] = { n_excl_rem, n_sh_rem, n_gen_rem };
		enum ts_lock_kind rem_kinds[3] = {
			TS_LK_EXCLUSIVE, TS_LK_SHARED, TS_LK_GENERIC
		};
		for (int pass = 0; pass < 3; pass++) {
			struct ts_cap_expr *rem = rem_arrs[pass];
			unsigned int n_rem = rem_cnts[pass];
			enum ts_lock_kind rel_kind = rem_kinds[pass];
			for (unsigned int j = 0; j < n_rem; j++) {
				int idx = ts_fset_find(a, state_set, &rem[j]);
				if (only_after_ret && dl && el->kind == TS_ELEM_CLEANUP) {
					const struct ts_injected_cleanup_cap *inj =
						find_injected_cleanup_cap(v, b->id, el->decl,
									  &rem[j]);
					if (inj &&
					    (idx < 0 ||
					     (rel_kind != TS_LK_GENERIC &&
					      a->facts[state_set->ids[idx]].kind != rel_kind &&
					      inj->lk == rel_kind))) {
						ts_remove_lock(a, state_set, &rem[j], rel_kind,
							       loc, dl);
						continue;
					}
				}
				if (idx < 0)
					continue;
				struct ts_fact lf = a->facts[state_set->ids[idx]];
				ts_fset_remove(a, state_set, &rem[j]);
				if (lf.depth > 0) {
					unsigned int nid = ts_fact_create(a, lf.cap, lf.kind,
									  lf.loc, lf.source,
									  lf.depth - 1);
					ts_fset_add_id(state_set, nid);
				} else if (!rem[j].neg) {
					unsigned int nid = ts_fact_create(a, ts_cap_negate(rem[j]),
									  TS_LK_EXCLUSIVE, loc,
									  TS_FS_ACQUIRED, 0);
					ts_fset_add_id(state_set, nid);
				}
			}
		}

		/* Quiet add (diagnose double-lock only if newly acquired by return expr) */
		for (int pass = 0; pass < 2; pass++) {
			struct ts_cap_expr *arr = pass == 0 ? ea : sa;
			unsigned int n = pass == 0 ? n_ea : n_sa;
			enum ts_lock_kind lk = pass == 0 ? TS_LK_EXCLUSIVE : TS_LK_SHARED;
			for (unsigned int j = 0; j < n; j++) {
				unsigned int fid = ts_fact_create(a, arr[j], lk, loc,
								  TS_FS_ACQUIRED, 0);
				int idx = ts_fset_find(a, state_set, &arr[j]);
				if (idx >= 0) {
					struct ts_fact ex = a->facts[state_set->ids[idx]];
					if (ex.cap.reentrant && ex.kind == lk) {
						unsigned int nid = ts_fact_create(a, ex.cap, ex.kind,
										  ex.loc, ex.source,
										  ex.depth + 1);
						ts_fset_replace(state_set, idx, nid);
					} else if (dl && pre_ret_set &&
						   ts_fset_find(a, pre_ret_set, &arr[j]) < 0) {
						ts_add_lock(a, state_set, fid, false, dl);
					}
				} else {
					struct ts_cap_expr neg_c = ts_cap_negate(arr[j]);
					ts_fset_remove(a, state_set, &neg_c);
					ts_fset_add_id(state_set, fid);
				}
			}
		}

		free(ea);
		free(sa);
		free(excl_rem);
		free(sh_rem);
		free(gen_rem);
	}

	a->use_var_lookup = saved_use;
	a->lookup_ctx = saved_ctx;
	a->lookup_ctx_ptr = saved_ptr;
}

/* Facts of @entry that are no longer (as the very same fact) in @exit. */
static unsigned int fset_released_ids(const struct ts_fact_set *entry,
				      const struct ts_fact_set *exit,
				      unsigned int **ids_out)
{
	unsigned int *ids = NULL;
	unsigned int nr = 0, i = 0;

	/* Common case: @exit is @entry plus facts appended at the end. */
	while (i < entry->nr && i < exit->nr && entry->ids[i] == exit->ids[i])
		i++;
	for (; i < entry->nr; i++) {
		unsigned int j;

		for (j = 0; j < exit->nr; j++) {
			if (exit->ids[j] == entry->ids[i])
				break;
		}
		if (j < exit->nr)
			continue;
		if (!ids)
			ids = ts_xmalloc(entry->nr * sizeof(*ids));
		ids[nr++] = entry->ids[i];
	}
	*ids_out = ids;
	return nr;
}

static size_t acq_key_hash(const struct expression *call, const struct ts_attr *attr,
			   unsigned int ctx)
{
	uint64_t x = (uintptr_t)call ^ ((uint64_t)(uintptr_t)attr * 0x9e3779b97f4a7c15ULL) ^ ctx;

	x ^= x >> 31;
	x *= 0xbf58476d1ce4e5b9ULL;
	x ^= x >> 29;
	return (size_t)x;
}

/*
 * The capabilities named by @attr at @call, translated in context @ctx.
 * The translation only depends on those three, so it is done once.
 */
static const struct ts_acq_caps_entry *acq_caps_get(struct ts_verifier *v,
						    struct expression *call,
						    const struct ts_attr *attr,
						    struct symbol *callee,
						    unsigned int ctx)
{
	struct ts_analyzer *a = v->a;
	struct ts_acq_caps_entry *e;
	size_t mask, h;

	if (v->nr_acq_caps * 2 >= v->cap_acq_caps) {
		unsigned int ncap = v->cap_acq_caps ? v->cap_acq_caps * 2 : 64;
		struct ts_acq_caps_entry *nt = ts_xcalloc(ncap, sizeof(*nt));

		for (unsigned int i = 0; i < v->cap_acq_caps; i++) {
			e = &v->acq_caps[i];
			if (!e->call)
				continue;
			h = acq_key_hash(e->call, e->attr, e->ctx) & (ncap - 1);
			while (nt[h].call)
				h = (h + 1) & (ncap - 1);
			nt[h] = *e;
		}
		free(v->acq_caps);
		v->acq_caps = nt;
		v->cap_acq_caps = ncap;
	}
	mask = v->cap_acq_caps - 1;
	for (h = acq_key_hash(call, attr, ctx) & mask; v->acq_caps[h].call; h = (h + 1) & mask) {
		e = &v->acq_caps[h];
		if (e->call == call && e->attr == attr && e->ctx == ctx)
			return e;
	}
	e = &v->acq_caps[h];
	e->call = call;
	e->attr = attr;
	e->ctx = ctx;
	v->nr_acq_caps++;

	bool su = a->use_var_lookup;
	unsigned int sc = a->lookup_ctx;
	unsigned int *sp = a->lookup_ctx_ptr;

	a->use_var_lookup = (ctx != 0);
	a->lookup_ctx = ctx;
	a->lookup_ctx_ptr = NULL;
	ts_get_attr_caps(a, attr, call, callee, &e->caps, &e->ncaps);
	a->use_var_lookup = su;
	a->lookup_ctx = sc;
	a->lookup_ctx_ptr = sp;
	return e;
}

void ts_verifier_exit_block(struct ts_verifier *v, const struct ts_block_info *binfo,
			    const bool *visited)
{
	bool need_exit_state = true;
	if (v->cur_is_pure && !v->bundle_overflow[v->cur_bid]) {
		struct ts_bundle_list *bl = &v->pure_bundles[v->cur_bid];
		for (unsigned int i = 0; i < bl->nr; i++)
			apply_scope_exit_cleanups(v, &bl->items[i].lockset, v->cur_bb,
						  false, NULL, NULL);
		need_exit_state = false;
		for (unsigned int si = 0; si < v->cur_bb->nr_succs; si++) {
			struct ts_cfg_block *s = v->cur_bb->succs[si];
			if (s && s != v->cfg->exit && v->cfg->rpo_idx[s->id] != UINT_MAX) {
				need_exit_state = true;
				break;
			}
		}
		if (need_exit_state) {
			ts_val_state_free(&v->cur_state);
			ts_val_state_init(&v->cur_state);
			v->cur_state.infeasible = true;
			for (unsigned int i = 0; i < bl->nr; i++)
				ts_val_state_union(&v->cur_state, &bl->items[i].val_state);
		}
	}

	if (need_exit_state) {
		/*
		 * Mark the acquisitions whose capability this block released:
		 * held on entry, not held on exit. Such a capability matches
		 * an entry fact that is gone on exit, so only those facts
		 * need to be compared, and nothing at all when every entry
		 * fact is still held. This runs for every block over all
		 * acquisitions seen so far and has to stay cheap.
		 */
		struct ts_analyzer *a = v->a;
		unsigned int *rel = NULL;
		unsigned int nr_rel = fset_released_ids(&binfo->entry_set, &binfo->exit_set, &rel);
		/* Acquisitions that are consumed as a whole (hash set of keys) */
		struct ts_acquired_key *done = NULL;
		size_t done_mask = 0;

		if (nr_rel) {
			size_t cap = 64;

			/* Room for what is consumed already and for what the loop adds. */
			while (cap < 2 * ((size_t)v->cur_state.nr_consumed_attrs +
					  v->cur_state.nr_acquired_attrs) + 2)
				cap *= 2;
			done = ts_xcalloc(cap, sizeof(*done));
			done_mask = cap - 1;
			for (unsigned int i = 0; i < v->cur_state.nr_consumed_attrs; i++) {
				const struct ts_consumed_key *ck = &v->cur_state.consumed_attrs[i];
				size_t h;

				if (ck->cap_idx != TS_CONSUMED_ALL_CAPS)
					continue;
				for (h = acq_key_hash(ck->call, ck->attr, 0) & done_mask;
				     done[h].call; h = (h + 1) & done_mask) {
					if (done[h].call == ck->call && done[h].attr == ck->attr)
						break;
				}
				done[h].call = ck->call;
				done[h].attr = ck->attr;
			}
		}

		for (unsigned int i = 0; nr_rel && i < v->cur_state.nr_acquired_attrs; i++) {
			struct ts_acquired_key k = v->cur_state.acquired_attrs[i];
			const struct ts_acq_caps_entry *ce;
			struct symbol *callee = ts_get_call_decl(k.call);

			if (!callee)
				continue;
			ce = acq_caps_get(v, k.call, k.attr, callee, lookup_call_ctx(v, k.call, 0));
			for (unsigned int j = 0; j < ce->ncaps; j++) {
				bool hit = false;

				for (unsigned int r = 0; r < nr_rel && !hit; r++)
					hit = ts_cap_matches(&a->facts[rel[r]].cap, &ce->caps[j]);
				if (!hit)
					continue;
				size_t h;

				for (h = acq_key_hash(k.call, k.attr, 0) & done_mask;
				     done[h].call; h = (h + 1) & done_mask) {
					if (done[h].call == k.call && done[h].attr == k.attr)
						break;
				}
				if (done[h].call)
					break;
				if (ts_fset_find(a, &binfo->entry_set, &ce->caps[j]) < 0 ||
				    ts_fset_find(a, &binfo->exit_set, &ce->caps[j]) >= 0)
					continue;
				ts_val_state_add_consumed_cap_n(&v->cur_state, k.call,
								k.attr, (int)j, ce->ncaps);
				if (ts_val_state_has_consumed(&v->cur_state, k.call, k.attr)) {
					/* Free slot: at most one key is added per acquisition. */
					done[h] = k;
					break;
				}
			}
		}
		free(done);
		free(rel);
		ts_val_state_free(&v->block_exit_state[v->cur_bid]);
		v->block_exit_state[v->cur_bid] = v->cur_state;
		ts_val_state_init(&v->cur_state);
	}

	/* Free predecessor states once all their successors are visited */
	for (unsigned int pi = 0; pi < v->cur_bb->nr_preds; pi++) {
		struct ts_cfg_block *p = v->cur_bb->preds[pi];
		if (!p || p == v->cur_bb || !visited[p->id] || v->keep_state_for_exit[p->id])
			continue;
		bool all_done = true;
		for (unsigned int si = 0; si < p->nr_succs; si++) {
			if (p->succs[si] && !visited[p->succs[si]->id]) {
				all_done = false;
				break;
			}
		}
		if (all_done) {
			ts_val_state_free(&v->block_exit_state[p->id]);
			bundle_list_free(&v->pure_bundles[p->id]);
		}
	}
}

/* ========================================================================
 * Exit Verification & Returned Pointer Checking
 * ======================================================================== */

static bool same_pending_list(const struct ts_pending_acq *a, unsigned int na,
			      const struct ts_pending_acq *b, unsigned int nb)
{
	if (na != nb)
		return false;
	for (unsigned int i = 0; i < na; i++) {
		if (a[i].lk != b[i].lk || a[i].may_only != b[i].may_only ||
		    a[i].incremental != b[i].incremental ||
		    a[i].depth != b[i].depth ||
		    ts_cmp_pos(a[i].loc, b[i].loc) != 0 || !ts_cap_equals(&a[i].cap, &b[i].cap))
			return false;
	}
	return true;
}

static void eval_return_with_pending(struct ts_verifier *v, struct expression *ret_val,
				     const struct ts_fact_set *in_lockset,
				     const struct ts_val_state *state, unsigned int ctx_id,
				     struct ts_ret_outcome **out, unsigned int *nr_out)
{
	if (state->infeasible)
		return;

	v->ret_eval_steps = TS_MAX_RETURN_EVAL_STEPS;
	v->ret_scan_steps = TS_MAX_TRYLOCK_SCAN_STEPS;
	v->in_ret_eval = true;
	v->cur_ret_ctx = ctx_id;
	v->ret_eval_exhausted = false;

	struct expression *ret_e = ts_strip_noop_wrappers(ret_val);
	int sc_val = (ret_e && is_logical_op(ret_e)) ? find_sc_op(state, ret_e) : -1;
	struct expression *eval_ret_e = (sc_val >= 0 && ret_e) ? ret_e->left : ret_e;

	struct ts_forker fk = {
		.v = v,
		.a = v->a,
		.state = state,
		.root_expr = eval_ret_e,
		.root_ctx = ctx_id,
	};
	struct ts_fork_list forks = { 0 };
	struct ts_fork init_f = { .lockset = ts_fset_clone(in_lockset) };
	fork_list_push(&forks, init_f);

	/* Earlier-iteration overwritten defs first (clear bindings afterward) */
	const struct ts_val_state empty_st = { 0 };
	for (unsigned int i = 0; i < state->nr_overwritten_defs && !v->ret_eval_exhausted; i++) {
		const struct ts_overwritten_def *d = &state->overwritten_defs[i];
		if (d->from_earlier_iter) {
			fk.state = &empty_st;
			forker_fork_pending_def(&fk, d->def_expr, d->def_ctx, d->type,
						d->has_allowed ? &d->allowed : NULL, &forks, true);
			fk.state = state;
		}
	}
	for (unsigned int i = 0; i < state->nr_overwritten_defs && !v->ret_eval_exhausted; i++) {
		const struct ts_overwritten_def *d = &state->overwritten_defs[i];
		if (!d->from_earlier_iter)
			forker_fork_pending_def(&fk, d->def_expr, d->def_ctx, d->type,
						d->has_allowed ? &d->allowed : NULL, &forks, false);
	}
	for (unsigned int i = 0; i < state->nr_unmat_defs && !v->ret_eval_exhausted; i++) {
		struct symbol *vd = state->unmat_defs[i].var;
		const struct ts_range_set *vr = ts_val_state_find_var_const(state, vd);
		forker_fork_pending_def(&fk, state->unmat_defs[i].def_expr,
					state->unmat_defs[i].def_ctx, vd, vr, &forks, false);
	}
	for (unsigned int i = 0; i < state->nr_discarded_calls && !v->ret_eval_exhausted; i++) {
		struct expression *ce = state->discarded_calls[i];
		forker_fork_pending_def(&fk, ce, lookup_call_ctx(v, ce, ctx_id),
					ce->ctype, NULL, &forks, false);
	}

	if (!v->ret_eval_exhausted && eval_ret_e)
		forker_fork(&fk, eval_ret_e, ctx_id, true, &forks, 0);

	if (!v->ret_eval_exhausted) {
		const struct ts_range_set *er = ret_e
			? ts_val_state_find_expr_const(state, ret_e) : NULL;
		struct ts_range_set allowed_ret;
		bool has_allowed = false;
		if (er) {
			allowed_ret = ts_rs_reproject(er, &v->ret_dom);
			has_allowed = true;
		}

		for (unsigned int i = 0; i < forks.nr; i++) {
			struct ts_range_set vals;
			if (sc_val >= 0) {
				vals = ts_rs_single(&v->ret_dom, ts_int_from_u64(sc_val ? 1 : 0));
			} else if (ret_e) {
				struct ts_range_set ev;
				if (forker_eval(&fk, ret_e, &forks.items[i], true, &ev)) {
					vals = ts_rs_reproject(&ev, &v->ret_dom);
					ts_rs_free(&ev);
				} else {
					vals = ts_rs_full(&v->ret_dom);
				}
			} else {
				vals = ts_rs_full(&v->ret_dom);
			}
			if (has_allowed) {
				struct ts_range_set inter = ts_rs_intersect(&vals, &allowed_ret);
				ts_rs_free(&vals);
				vals = inter;
			}
			if (ts_rs_empty(&vals)) {
				ts_rs_free(&vals);
				continue;
			}

			bool merged = false;
			for (unsigned int k = 0; k < *nr_out; k++) {
				if (same_pending_list((*out)[k].pending, (*out)[k].nr_pending,
						      forks.items[i].pending, forks.items[i].nr_pending) &&
				    fact_sets_equiv(v->a, &(*out)[k].lockset, &forks.items[i].lockset)) {
					struct ts_range_set u = ts_rs_union(&(*out)[k].values, &vals);
					ts_rs_free(&vals);
					ts_rs_free(&(*out)[k].values);
					(*out)[k].values = u;
					merged = true;
					break;
				}
			}
			if (!merged) {
				*out = ts_pow2_grow_buf(*out, *nr_out, sizeof(**out));
				struct ts_ret_outcome *o = &(*out)[(*nr_out)++];
				o->values = vals;
				o->lockset = ts_fset_clone(&forks.items[i].lockset);
				o->nr_pending = forks.items[i].nr_pending;
				if (o->nr_pending) {
					o->pending = ts_xmalloc(o->nr_pending * sizeof(*o->pending));
					memcpy(o->pending, forks.items[i].pending,
					       o->nr_pending * sizeof(*o->pending));
				} else {
					o->pending = NULL;
				}
			}
		}
		if (has_allowed)
			ts_rs_free(&allowed_ret);
	} else {
		/* Conservative fallback */
		struct ts_ret_outcome cons = { 0 };
		cons.values = ts_rs_full(&v->ret_dom);
		if (ret_val) {
			struct ts_range_eval_ctx rec = {
				.escaped = v->escaped,
				.nr_escaped = v->nr_escaped,
				.assume_deref_valid = true,
			};
			struct ts_range_set r;
			if (ts_eval_pure_expr_range(v->a, ret_val, state, &rec, 0, &r)) {
				struct ts_range_set m = ts_rs_reproject(&r, &v->ret_dom);
				ts_rs_free(&r);
				if (!ts_rs_empty(&m)) {
					ts_rs_free(&cons.values);
					cons.values = m;
				} else {
					ts_rs_free(&m);
				}
			}
		}
		cons.lockset = ts_fset_clone(in_lockset);
		struct ts_work_vis_set vis = { 0 };
		collect_trylock_acquires(v, ret_val, ctx_id, state, true, false,
					 &cons.pending, &cons.nr_pending, &vis);
		for (unsigned int i = 0; i < state->nr_unmat_defs; i++)
			collect_trylock_acquires(v, state->unmat_defs[i].def_expr,
						 state->unmat_defs[i].def_ctx, state, false, false,
						 &cons.pending, &cons.nr_pending, &vis);
		struct ts_work_vis_set earlier_vis = { 0 };
		for (unsigned int i = 0; i < state->nr_overwritten_defs; i++) {
			const struct ts_overwritten_def *d = &state->overwritten_defs[i];
			const struct ts_val_state *ods = d->from_earlier_iter ? &empty_st : state;
			struct ts_work_vis_set *odv = d->from_earlier_iter ? &earlier_vis : &vis;
			collect_trylock_acquires(v, d->def_expr, d->def_ctx, ods, false, false,
						 &cons.pending, &cons.nr_pending, odv);
		}
		work_vis_free(&earlier_vis);
		for (unsigned int i = 0; i < state->nr_discarded_calls; i++) {
			struct expression *ce = state->discarded_calls[i];
			collect_trylock_acquires(v, ce, lookup_call_ctx(v, ce, ctx_id), state, false, false,
						 &cons.pending, &cons.nr_pending, &vis);
		}
		work_vis_free(&vis);
		for (unsigned int i = 0; i < cons.nr_pending; i++) {
			cons.pending[i].may_only = true;
			cons.pending[i].incremental = true;
		}
		*out = ts_pow2_grow_buf(*out, *nr_out, sizeof(**out));
		(*out)[(*nr_out)++] = cons;
	}

	fork_list_free(&forks);
	free(fk.shadowed);
	free(fk.bind_log);
	free(fk.dead);
	free(fk.def_vars);
	v->ret_eval_steps = 0;
	v->ret_scan_steps = 0;
	v->in_ret_eval = false;
	v->cur_ret_ctx = 0;
	v->ret_eval_exhausted = false;
}

static bool fset_satisfies_expected(const struct ts_analyzer *a,
				    const struct ts_fact_set *fs,
				    const struct ts_fact *ef)
{
	int idx = ts_fset_find(a, fs, &ef->cap);
	if (idx < 0)
		return false;
	const struct ts_fact *f = &a->facts[fs->ids[idx]];
	if (f->cap.neg)
		return false;
	if (ef->kind == TS_LK_EXCLUSIVE && f->kind != TS_LK_EXCLUSIVE)
		return false;
	return f->depth >= ef->depth;
}

static void check_trylock_exit_outcome(struct ts_verifier *v,
				       const struct ts_fact_set *base_expected,
				       const struct ts_ret_outcome *outcome,
				       struct position diag_loc,
				       struct ts_diag_list *dedup_dl,
				       struct ts_pt_ret_entry *pt_entry,
				       const struct ts_fact_set *exit_set,
				       bool has_may)
{
	if (ts_rs_empty(&outcome->values))
		return;

	struct exit_part {
		struct ts_range_set vals;
		struct ts_fact_set expected;
	};
	unsigned int nparts = 1;
	struct exit_part *parts = ts_xmalloc(sizeof(*parts));
	parts[0].vals = ts_rs_clone(&outcome->values);
	parts[0].expected = ts_fset_clone(base_expected);

	const unsigned int max_exit_parts = 256;
	for (unsigned int si = 0; si < v->nr_exit_specs; si++) {
		const struct ts_trylock_exit_spec *sp = &v->exit_specs[si];
		struct ts_range_set comp = ts_rs_complement(&sp->success_set, &v->ret_dom);
		struct exit_part *next = NULL;
		unsigned int nnext = 0;
		for (unsigned int pi = 0; pi < nparts; pi++) {
			struct ts_range_set in = ts_rs_intersect(&parts[pi].vals, &sp->success_set);
			struct ts_range_set out = ts_rs_intersect(&parts[pi].vals, &comp);
			if (!ts_rs_empty(&in) && !ts_rs_empty(&out) &&
			    nnext + 2 + (nparts - 1 - pi) > max_exit_parts) {
				/*
				 * Partition cap reached: check sp's requirement fail-closed
				 * against exit_set (on the non-empty 'in' subset) while
				 * keeping parts[pi] unsplit without sp so the final check
				 * also catches leaks on the non-empty 'out' subset.
				 */
				struct ts_fact_set req = ts_fset_clone(&parts[pi].expected);
				add_lock_to_expected(v->a, &req, sp->cap, sp->kind, sp->loc);
				int ridx = ts_fset_find(v->a, &req, &sp->cap);
				int eidx = ts_fset_find(v->a, exit_set, &sp->cap);
				if (has_may && ridx >= 0) {
					const struct ts_fact *ef = &v->a->facts[req.ids[ridx]];
					if (!ef->cap.neg &&
					    !fset_satisfies_expected(v->a, &outcome->lockset, ef) &&
					    fset_satisfies_expected(v->a, exit_set, ef) &&
					    !ef->asserted && !ts_cap_is_universal(&ef->cap)) {
						char name[256];
						int oidx = ts_fset_find(v->a, &outcome->lockset,
									&ef->cap);
						bool reent_mm =
							(oidx >= 0 &&
							 v->a->facts[outcome->lockset.ids[oidx]].depth <
								 ef->depth);
						ts_cap_to_string(&ef->cap, name, sizeof(name));
						ts_warn_mutex_held_end_of_scope(v->a, ef->cap.cap_kind, name,
										ef->loc, diag_loc,
										TS_LEK_NOT_LOCKED_AT_END_OF_FUNCTION,
										reent_mm, dedup_dl);
					}
				}
				struct ts_fact_set req_one = { 0 }, exit_one = { 0 };
				if (ridx >= 0)
					ts_fset_add_id(&req_one, req.ids[ridx]);
				if (eidx >= 0)
					ts_fset_add_id(&exit_one, exit_set->ids[eidx]);
				ts_intersect_and_warn(v->a, &req_one, &exit_one, diag_loc,
						      TS_LEK_LOCKED_AT_END_OF_FUNCTION,
						      TS_LEK_NOT_LOCKED_AT_END_OF_FUNCTION,
						      NULL, 0, false, true, dedup_dl);
				ts_fset_free(&req_one);
				ts_fset_free(&exit_one);
				ts_fset_free(&req);
				ts_rs_free(&in);
				ts_rs_free(&out);
				next = ts_pow2_grow_buf(next, nnext, sizeof(*next));
				next[nnext].vals = parts[pi].vals;
				next[nnext].expected = parts[pi].expected;
				nnext++;
				continue;
			}
			if (!ts_rs_empty(&in)) {
				struct ts_fact_set ws = ts_fset_clone(&parts[pi].expected);
				add_lock_to_expected(v->a, &ws, sp->cap, sp->kind, sp->loc);
				next = ts_pow2_grow_buf(next, nnext, sizeof(*next));
				next[nnext].vals = in;
				next[nnext].expected = ws;
				nnext++;
			} else {
				ts_rs_free(&in);
			}
			if (!ts_rs_empty(&out)) {
				next = ts_pow2_grow_buf(next, nnext, sizeof(*next));
				next[nnext].vals = out;
				next[nnext].expected = ts_fset_clone(&parts[pi].expected);
				nnext++;
			} else {
				ts_rs_free(&out);
			}
			ts_rs_free(&parts[pi].vals);
			ts_fset_free(&parts[pi].expected);
		}
		free(parts);
		ts_rs_free(&comp);
		parts = next;
		nparts = nnext;
	}

	struct ts_range_set valid_addrs;
	ts_rs_init(&valid_addrs);
	if (pt_entry) {
		if (v->ret_dom.is_unsigned && v->ret_dom.bits > 12) {
			struct ts_int lo = ts_int_from_u64(1);
			struct ts_int hi = ts_int_sub_u64(v->ret_dom.hi, 4095);
			valid_addrs = ts_rs_closed(&v->ret_dom, lo, hi);
		} else {
			valid_addrs = ts_rs_truth(&v->ret_dom, true);
		}
	}

	for (unsigned int pi = 0; pi < nparts; pi++) {
		if (pt_entry && ts_rs_intersects_set(&parts[pi].vals, &valid_addrs)) {
			if (!pt_entry->has_expected) {
				pt_entry->expected = ts_fset_clone(&parts[pi].expected);
				pt_entry->has_expected = true;
			} else {
				intersect_expected_sets(v->a, &pt_entry->expected, &parts[pi].expected);
			}
		}

		if (has_may) {
			for (unsigned int i = 0; i < parts[pi].expected.nr; i++) {
				const struct ts_fact *ef = &v->a->facts[parts[pi].expected.ids[i]];
				if (ef->cap.neg ||
				    fset_satisfies_expected(v->a, &outcome->lockset, ef) ||
				    !fset_satisfies_expected(v->a, exit_set, ef))
					continue;
				if (!ef->asserted && !ts_cap_is_universal(&ef->cap)) {
					char name[256];
					int oidx = ts_fset_find(v->a, &outcome->lockset, &ef->cap);
					bool reent_mm = (oidx >= 0 &&
							 v->a->facts[outcome->lockset.ids[oidx]].depth < ef->depth);
					ts_cap_to_string(&ef->cap, name, sizeof(name));
					ts_warn_mutex_held_end_of_scope(v->a, ef->cap.cap_kind, name,
									ef->loc, diag_loc,
									TS_LEK_NOT_LOCKED_AT_END_OF_FUNCTION,
									reent_mm, dedup_dl);
				}
			}
		}

		ts_intersect_and_warn(v->a, &parts[pi].expected, exit_set, diag_loc,
				      TS_LEK_LOCKED_AT_END_OF_FUNCTION,
				      TS_LEK_NOT_LOCKED_AT_END_OF_FUNCTION,
				      NULL, 0, false, true, dedup_dl);
		ts_rs_free(&parts[pi].vals);
		ts_fset_free(&parts[pi].expected);
	}
	free(parts);
	ts_rs_free(&valid_addrs);
}

static struct ts_pt_ret_entry *get_or_create_pt_ret(struct ts_pt_ret_entry **entries,
						    unsigned int *nr, struct statement *rs,
						    unsigned int ctx)
{
	for (unsigned int i = 0; i < *nr; i++) {
		if ((*entries)[i].ret_stmt == rs)
			return &(*entries)[i];
	}
	*entries = ts_pow2_grow_buf(*entries, *nr, sizeof(**entries));
	struct ts_pt_ret_entry *e = &(*entries)[(*nr)++];
	memset(e, 0, sizeof(*e));
	e->ret_stmt = rs;
	e->ctx_id = ctx;
	return e;
}

static void verify_return(struct ts_verifier *v, const struct ts_cfg_block *pred_bb,
			  struct statement *rs, struct expression *ret_val,
			  struct position diag_loc, unsigned int eval_ctx,
			  const struct ts_fact_set *base_expected, bool returns_ptr,
			  struct ts_pt_ret_entry **pt_entries, unsigned int *nr_pt_entries,
			  struct ts_diag_list *dedup_dl,
			  const struct ts_fact_set *lockset, struct ts_val_state state)
{
	if (!rs) {
		constrain_val_state_on_edge(v, &state, pred_bb, v->cfg->exit);
		if (state.infeasible) {
			ts_val_state_free(&state);
			return;
		}
	}

	v->a->inline_expansion_count = 0;
	struct ts_ret_outcome *outcomes = NULL;
	unsigned int nr_outcomes = 0;
	eval_return_with_pending(v, ret_val, lockset, &state, eval_ctx, &outcomes, &nr_outcomes);
	ts_val_state_free(&state);

	for (unsigned int i = 0; i < nr_outcomes; i++) {
		struct ts_ret_outcome *o = &outcomes[i];
		bool has_may = false;
		for (unsigned int pi = 0; pi < o->nr_pending; pi++) {
			struct ts_pending_acq *pa = &o->pending[pi];
			if (pa->may_only) {
				has_may = true;
				continue;
			}
			unsigned int fid = ts_fact_create(v->a, pa->cap, pa->lk, pa->loc,
							  TS_FS_ACQUIRED, pa->depth);
			ts_add_lock(v->a, &o->lockset, fid, false, dedup_dl);
		}

		struct ts_fact_set exit_set = ts_fset_clone(&o->lockset);
		if (has_may) {
			for (unsigned int pi = 0; pi < o->nr_pending; pi++) {
				struct ts_pending_acq *pa = &o->pending[pi];
				if (!pa->may_only || pa->incremental)
					continue;
				fork_apply_abs_may_acq(v->a, &exit_set, pa);
			}
			for (unsigned int pi = 0; pi < o->nr_pending; pi++) {
				struct ts_pending_acq *pa = &o->pending[pi];
				if (!pa->may_only || !pa->incremental)
					continue;
				unsigned int fid = ts_fact_create(v->a, pa->cap, pa->lk, pa->loc,
								  TS_FS_ACQUIRED, pa->depth);
				ts_add_lock(v->a, &exit_set, fid, false, dedup_dl);
			}
		}

		apply_scope_exit_cleanups(v, &o->lockset, pred_bb, true, lockset, dedup_dl);
		apply_scope_exit_cleanups(v, &exit_set, pred_bb, true,
					  has_may ? lockset : NULL,
					  has_may ? dedup_dl : NULL);

		struct ts_pt_ret_entry *pte = NULL;
		if (returns_ptr && ret_val && rs)
			pte = get_or_create_pt_ret(pt_entries, nr_pt_entries, rs, eval_ctx);

		check_trylock_exit_outcome(v, base_expected, o, diag_loc, dedup_dl, pte,
					   &exit_set, has_may);

		ts_fset_free(&exit_set);
		ts_rs_free(&o->values);
		ts_fset_free(&o->lockset);
		free(o->pending);
	}
	free(outcomes);
}

/* Returned pointer tracing for -Wthread-safety-pointer */

static struct expression *get_accessed_lval_ptr_for_ret(struct expression *lv)
{
	while (lv) {
		if (lv->type == EXPR_PREOP && lv->op == '(') {
			lv = lv->unop;
			continue;
		}
		if (lv->type == EXPR_CAST || lv->type == EXPR_FORCE_CAST ||
		    lv->type == EXPR_IMPLIED_CAST) {
			lv = lv->cast_expression;
			continue;
		}
		break;
	}
	if (!lv)
		return NULL;
	if (lv->type == EXPR_PREOP && lv->op == '*' && lv->ts_is_subscript &&
	    lv->unop && lv->unop->type == EXPR_BINOP && lv->unop->op == '+') {
		struct expression *base = lv->unop->left;
		if (base && base->ts_is_array_decay && expr_ts_orig_base(base))
			return get_accessed_lval_ptr_for_ret(expr_ts_orig_base(base));
		return base;
	}
	if (lv->ts_is_member_deref && expr_ts_orig_base(lv))
		return lv->ts_is_arrow ? expr_ts_orig_base(lv)
				       : get_accessed_lval_ptr_for_ret(expr_ts_orig_base(lv));
	if (lv->type == EXPR_PREOP && lv->op == '*' && !lv->ts_is_lval_deref &&
	    !lv->ts_is_addrof && !lv->ts_is_array_decay && !lv->ts_is_fn_decay)
		return lv->unop;
	return NULL;
}

static struct expression *get_accessed_ptr_for_ret(struct expression *e)
{
	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if (e->ts_is_array_decay && expr_ts_orig_base(e))
			return get_accessed_lval_ptr_for_ret(expr_ts_orig_base(e));
		if (e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
		    e->type == EXPR_IMPLIED_CAST) {
			e = e->cast_expression;
			continue;
		}
		break;
	}
	if (!e)
		return NULL;
	if (e->ts_is_addrof && expr_ts_orig_base(e))
		return get_accessed_lval_ptr_for_ret(expr_ts_orig_base(e));
	if (e->type == EXPR_PREOP && e->op == '&')
		return get_accessed_lval_ptr_for_ret(e->unop);
	return NULL;
}

struct ts_ret_ptr_walk {
	struct {
		struct expression *e;
		unsigned int ctx;
	} *vis;
	unsigned int nvis;
	unsigned int cap;
	unsigned int steps_left;
};

static void check_returned_ptr_expr(struct ts_verifier *v, struct expression *e,
				    unsigned int cur_ctx, const struct ts_fact_set *expected,
				    enum ts_access_kind ak, struct ts_ret_ptr_walk *walk,
				    bool checked)
{
	if (!e || walk->steps_left == 0 || ts_is_null_pointer_const_expr(e))
		return;
	for (unsigned int i = 0; i < walk->nvis; i++) {
		if (walk->vis[i].e == e && walk->vis[i].ctx == cur_ctx)
			return;
	}
	if (walk->nvis == walk->cap) {
		walk->cap = walk->cap ? walk->cap * 2 : 16;
		walk->vis = ts_xrealloc(walk->vis, walk->cap * sizeof(*walk->vis));
	}
	walk->vis[walk->nvis].e = e;
	walk->vis[walk->nvis].ctx = cur_ctx;
	walk->nvis++;
	walk->steps_left--;

	if (!checked) {
		bool su = v->a->use_var_lookup;
		unsigned int sc = v->a->lookup_ctx;
		unsigned int *sp = v->a->lookup_ctx_ptr;
		v->a->use_var_lookup = true;
		v->a->lookup_ctx = cur_ctx;
		v->a->lookup_ctx_ptr = NULL;
		ts_check_pt_access(v->a, expected, e, ak, TS_POK_RETURN_PTR);
		v->a->use_var_lookup = su;
		v->a->lookup_ctx = sc;
		v->a->lookup_ctx_ptr = sp;
	}

	struct expression *p = get_accessed_ptr_for_ret(e);
	if (p) {
		check_returned_ptr_expr(v, p, cur_ctx, expected, ak, walk, true);
		return;
	}

	struct expression *st = e;
	while (st) {
		if (st->type == EXPR_PREOP && st->op == '(') {
			st = st->unop;
			continue;
		}
		if (st->type == EXPR_CAST || st->type == EXPR_FORCE_CAST ||
		    st->type == EXPR_IMPLIED_CAST) {
			st = st->cast_expression;
			continue;
		}
		break;
	}
	if (!st)
		return;

	if (st->type == EXPR_COMMA) {
		check_returned_ptr_expr(v, st->right, cur_ctx, expected, ak, walk, true);
		return;
	}
	if (st->type == EXPR_ASSIGNMENT && st->op == '=') {
		check_returned_ptr_expr(v, st->right, cur_ctx, expected, ak, walk, false);
		return;
	}
	if (st->type == EXPR_BINOP && (st->op == '+' || st->op == '-')) {
		if (st->left && is_ptr_sym(st->left->ctype))
			check_returned_ptr_expr(v, st->left, cur_ctx, expected, ak, walk, false);
		else if (st->right && is_ptr_sym(st->right->ctype))
			check_returned_ptr_expr(v, st->right, cur_ctx, expected, ak, walk, false);
		return;
	}
	if (st->type == EXPR_ASSIGNMENT &&
	    (st->op == SPECIAL_ADD_ASSIGN || st->op == SPECIAL_SUB_ASSIGN)) {
		check_returned_ptr_expr(v, st->left, cur_ctx, expected, ak, walk, false);
		return;
	}
	if ((st->type == EXPR_PREOP || st->type == EXPR_POSTOP) &&
	    (st->op == SPECIAL_INCREMENT || st->op == SPECIAL_DECREMENT)) {
		check_returned_ptr_expr(v, st->unop, cur_ctx, expected, ak, walk, false);
		return;
	}
	if (st->type == EXPR_CONDITIONAL || st->type == EXPR_SELECT) {
		check_returned_ptr_expr(v, st->cond_true ? st->cond_true : st->conditional,
					cur_ctx, expected, ak, walk, true);
		check_returned_ptr_expr(v, st->cond_false, cur_ctx, expected, ak, walk, true);
		return;
	}
	if (st->type == EXPR_STATEMENT) {
		struct expression *last = get_stmt_expr_last(st);
		if (last)
			check_returned_ptr_expr(v, last, cur_ctx, expected, ak, walk, false);
		return;
	}

	struct symbol *sym = NULL;
	if (ts_unwrap_direct_lval_sym(st, &sym)) {
		struct symbol *vd = ts_canonical_sym(sym);
		if (ts_is_local_var(vd) && is_ptr_sym(vd)) {
			unsigned int lctx = cur_ctx;
			struct expression *def_e = ts_vmap_lookup_expr(v->a, vd, &lctx);
			if (def_e) {
				check_returned_ptr_expr(v, def_e, lctx, expected, ak, walk, false);
			} else if (ts_is_trackable_local_var(vd, v->escaped, v->nr_escaped)) {
				struct expression **defs = NULL;
				unsigned int *ctxs = NULL;
				unsigned int ndefs = 0;
				ts_vmap_collect_defs(v->a, vd, cur_ctx, &defs, &ctxs, &ndefs);
				for (unsigned int i = 0; i < ndefs; i++)
					check_returned_ptr_expr(v, defs[i], ctxs[i], expected, ak,
								walk, false);
				free(defs);
				free(ctxs);
			}
		}
	}
}

static void add_overflowed_exit_bundle(struct ts_verifier *v,
				       struct ts_bundle_list *edge_bundles,
				       bool *eb_overflow,
				       struct ts_edge_bundle nb)
{
	if (*eb_overflow || nb.val_state.infeasible) {
		bundle_free(&nb);
		return;
	}
	merge_or_append_bundle(v, edge_bundles, nb, true);
	if (edge_bundles->nr > TS_MAX_BUNDLES_PER_BLOCK)
		*eb_overflow = true;
}

void ts_verifier_verify_exits(struct ts_verifier *v, const struct ts_fact_set *expected_exit,
			      const struct ts_block_info *final_info, const bool *visited)
{
	struct ts_diag_list dedup_dl;
	ts_diag_list_init(&dedup_dl, true);

	struct symbol *fn_t = ts_get_callable_fn(v->a->cur_fn);
	struct symbol *ret_t = fn_t ? fn_t->ctype.base_type : NULL;
	bool returns_ptr = ret_t && is_ptr_sym(ret_t);

	struct ts_pt_ret_entry *pt_entries = NULL;
	unsigned int nr_pt_entries = 0;

	for (unsigned int pi = 0; pi < v->cfg->exit->nr_preds; pi++) {
		struct ts_cfg_block *pred_bb = v->cfg->exit->preds[pi];
		if (!pred_bb || !visited[pred_bb->id])
			continue;
		unsigned int pbid = pred_bb->id;
		const struct ts_block_info *pinfo = &v->a->binfo[pbid];
		if (pred_bb->never_returns || !pinfo->reachable)
			continue;

		struct statement *rs = NULL;
		for (int ei = (int)pred_bb->nr_elems - 1; ei >= 0; ei--) {
			if (pred_bb->elems[ei].kind == TS_ELEM_STMT &&
			    pred_bb->elems[ei].stmt &&
			    pred_bb->elems[ei].stmt->type == STMT_RETURN) {
				rs = pred_bb->elems[ei].stmt;
				break;
			}
		}
		struct position diag_loc = rs ? rs->pos : final_info->exit_pos;
		struct expression *ret_val = rs ? rs->ret_value : NULL;
		unsigned int eval_ctx = rs ? v->pre_ret_ctx[pbid] : v->a->vmap.block_exit_ctx[pbid];

		if (v->pure_blocks[pbid] && v->bundle_overflow[pbid]) {
			struct ts_bundle_list edge_bundles = { 0 };
			bool eb_overflow = false;
			for (unsigned int qi = 0; qi < pred_bb->nr_preds && !eb_overflow; qi++) {
				struct ts_cfg_block *q = pred_bb->preds[qi];
				if (!q || !visited[q->id] || q->never_returns ||
				    !v->a->binfo[q->id].reachable)
					continue;
				if (v->pure_blocks[q->id] && !v->bundle_overflow[q->id] &&
				    (v->pure_bundles[q->id].nr <= 1 ||
				     edge_bundles.nr + v->pure_bundles[q->id].nr <=
					     TS_MAX_BUNDLES_PER_BLOCK)) {
					struct ts_bundle_list *qbl = &v->pure_bundles[q->id];
					for (unsigned int bi = 0; bi < qbl->nr && !eb_overflow; bi++) {
						struct ts_edge_bundle nb = {
							.lockset = ts_fset_clone(&qbl->items[bi].lockset),
							.val_state = ts_val_state_clone(&qbl->items[bi].val_state),
						};
						constrain_val_state_on_edge(v, &nb.val_state, q, pred_bb);
						if (nb.val_state.infeasible) {
							bundle_free(&nb);
							continue;
						}
						materialize_narrowed_trylocks(v, &nb.lockset, &nb.val_state);
						if (nb.val_state.infeasible) {
							bundle_free(&nb);
							continue;
						}
						add_overflowed_exit_bundle(v, &edge_bundles,
									   &eb_overflow, nb);
					}
					continue;
				}
				struct ts_fact_set els = { 0 };
				struct ts_val_state est = get_edge_state(v, q, pred_bb, &els);
				if (!est.infeasible) {
					struct ts_edge_bundle nb = { .lockset = els, .val_state = est };
					add_overflowed_exit_bundle(v, &edge_bundles,
								   &eb_overflow, nb);
				} else {
					ts_fset_free(&els);
					ts_val_state_free(&est);
				}
			}
			if (eb_overflow) {
				bundle_list_free(&edge_bundles);
				if (rs) {
					verify_return(v, pred_bb, rs, ret_val, diag_loc, eval_ctx,
						      expected_exit, returns_ptr,
						      &pt_entries, &nr_pt_entries, &dedup_dl,
						      &v->pre_ret_lockset[pbid],
						      ts_val_state_clone(&v->pre_ret_state[pbid]));
				} else {
					verify_return(v, pred_bb, NULL, NULL, diag_loc, eval_ctx,
						      expected_exit, returns_ptr,
						      &pt_entries, &nr_pt_entries, &dedup_dl,
						      &pinfo->exit_set,
						      ts_val_state_clone(&v->block_exit_state[pbid]));
				}
				continue;
			}
			struct expression **saved_cbt = v->cur_block_trylocks;
			unsigned int saved_ncbt = v->nr_cur_block_trylocks;
			v->cur_block_trylocks = NULL;
			v->nr_cur_block_trylocks = 0;
			struct ts_diag_list discard_dl;
			ts_diag_list_init(&discard_dl, false);
			for (unsigned int bi = 0; bi < edge_bundles.nr; bi++) {
				struct ts_edge_bundle *b = &edge_bundles.items[bi];
				prune_out_of_scope_vars(v, &b->val_state, pred_bb);
				v->nr_cur_block_trylocks = 0;
				unsigned int upd = v->a->vmap.block_entry_upd[pbid];
				unsigned int ctx = v->a->vmap.block_entry_ctx[pbid];
				for (unsigned int ei = 0; ei < pred_bb->nr_elems; ei++) {
					const struct ts_cfg_elem *el = &pred_bb->elems[ei];
					if (el->kind == TS_ELEM_STMT && el->stmt == rs)
						break;
					const void *k = elem_key(el);
					if (k && !elem_is_unevaluated(v->cfg, el)) {
						if (el->kind == TS_ELEM_EXPR && el->expr &&
						    el->expr->type == EXPR_CALL) {
							struct symbol *callee =
								ts_get_call_decl(el->expr);
							if (callee)
								handle_intervening_call_effects_impl(
									v, &b->val_state,
									&b->lockset, callee,
									el->expr, NULL,
									el->expr->pos, ctx, NULL,
									&discard_dl);
							if (ts_get_trylock_callee(el->expr))
								expr_vec_add_uniq(
									&v->cur_block_trylocks,
									&v->nr_cur_block_trylocks,
									el->expr);
						} else if (el->kind == TS_ELEM_CLEANUP &&
							   el->decl) {
							struct symbol *callee =
								cleanup_callee_of(el->expr);
							if (callee) {
								struct expression *ce =
									(el->expr &&
									 el->expr->type == EXPR_CALL)
										? el->expr : NULL;
								struct ts_sexpr *self_se =
									ce ? NULL
									   : ts_translate_var_sexpr(
										     v->a, el->decl);
								struct expression *extra_root =
									cleanup_extra_root(
										v, el->decl);
								handle_intervening_call_effects_impl(
									v, &b->val_state,
									&b->lockset, callee, ce,
									self_se, el->decl->pos,
									ctx, extra_root,
									&discard_dl);
							}
						}
					}
					update_val_state_for_elem(v, &b->val_state, el, ctx);
					ctx = ts_vmap_next_ctx(v->a, pbid, &upd, k, ctx);
				}
				if (!b->val_state.infeasible) {
					apply_scope_exit_cleanups(v, &b->lockset, pred_bb, false, NULL, NULL);
					verify_return(v, pred_bb, rs, ret_val, diag_loc, eval_ctx,
						      expected_exit, returns_ptr,
						      &pt_entries, &nr_pt_entries, &dedup_dl,
						      &b->lockset, ts_val_state_clone(&b->val_state));
				}
			}
			ts_diag_list_free(&discard_dl);
			free(v->cur_block_trylocks);
			v->cur_block_trylocks = saved_cbt;
			v->nr_cur_block_trylocks = saved_ncbt;
			bundle_list_free(&edge_bundles);
		} else if (v->pure_blocks[pbid]) {
			struct ts_bundle_list *bl = &v->pure_bundles[pbid];
			for (unsigned int bi = 0; bi < bl->nr; bi++) {
				verify_return(v, pred_bb, rs, ret_val, diag_loc, eval_ctx,
					      expected_exit, returns_ptr,
					      &pt_entries, &nr_pt_entries, &dedup_dl,
					      &bl->items[bi].lockset,
					      ts_val_state_clone(&bl->items[bi].val_state));
			}
		} else if (rs) {
			verify_return(v, pred_bb, rs, ret_val, diag_loc, eval_ctx,
				      expected_exit, returns_ptr,
				      &pt_entries, &nr_pt_entries, &dedup_dl,
				      &v->pre_ret_lockset[pbid],
				      ts_val_state_clone(&v->pre_ret_state[pbid]));
		} else {
			verify_return(v, pred_bb, NULL, NULL, diag_loc, eval_ctx,
				      expected_exit, returns_ptr,
				      &pt_entries, &nr_pt_entries, &dedup_dl,
				      &pinfo->exit_set,
				      ts_val_state_clone(&v->block_exit_state[pbid]));
		}
	}

	/* Merge deduplicated exit diagnostics into main analyzer diagnostics */
	ts_diag_merge_into(&v->a->diags, &dedup_dl);
	ts_diag_list_free(&dedup_dl);

	/* Check returned pointers against NonNullExpectedSet */
	if (returns_ptr) {
		enum ts_access_kind ak = is_const_pointee_sym(ret_t) ? TS_AK_READ : TS_AK_WRITTEN;
		for (unsigned int i = 0; i < nr_pt_entries; i++) {
			if (!pt_entries[i].has_expected || !pt_entries[i].ret_stmt->ret_value)
				continue;
			struct ts_ret_ptr_walk walk = { .steps_left = 64 };
			check_returned_ptr_expr(v, pt_entries[i].ret_stmt->ret_value,
						pt_entries[i].ctx_id, &pt_entries[i].expected,
						ak, &walk, false);
			free(walk.vis);
		}
	}
	for (unsigned int i = 0; i < nr_pt_entries; i++)
		if (pt_entries[i].has_expected)
			ts_fset_free(&pt_entries[i].expected);
	free(pt_entries);
}
