// SPDX-License-Identifier: MIT
/*
 * Core C Thread-Safety Analysis:
 *   - Canonical capability SExpr translation, matching, and C-style printing
 *   - Local variable SSA/alias map (LocalVariableMap)
 *   - Lock ordering graph (BeforeSet) with cycle detection
 *   - FactManager / FactSet / Lockset join & intersection
 *   - CFG-based lockset construction (BuildLockset) and diagnostics
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bits.h"
#include "evaluate.h"
#include "expression.h"
#include "lib.h"
#include "options.h"
#include "parse.h"
#include "symbol.h"
#include "thread-safety-internal.h"

/* ========================================================================
 * Public enable check
 * ======================================================================== */

bool ts_analysis_enabled(void)
{
	return Wthread_safety_analysis || diag_ts_any_pragma_enabled();
}

/* ========================================================================
 * Expression, type, and declaration helpers
 * ======================================================================== */

static bool is_field_sym(struct symbol *sym)
{
	if (!sym || sym->type != SYM_NODE || !sym->ts_parent)
		return false;
	return sym->ts_parent->type == SYM_STRUCT ||
	       sym->ts_parent->type == SYM_UNION;
}

static bool sym_has_redecl_chain(const struct symbol *sym)
{
	return sym && sym->namespace == NS_SYMBOL &&
	       !(sym->ts_parent && (sym->ts_parent->type == SYM_STRUCT ||
				    sym->ts_parent->type == SYM_UNION));
}

static struct symbol *unwrap_node_type(struct symbol *t)
{
	while (t && t->type == SYM_NODE)
		t = t->ctype.base_type;
	return t;
}

bool ts_is_param_sym(struct symbol *sym)
{
	if (!sym || sym->type != SYM_NODE || !sym->ts_parent)
		return false;
	return sym->ts_parent->type == SYM_FN;
}

bool ts_is_local_var(struct symbol *sym)
{
	struct symbol *bt;

	if (!sym || sym->type != SYM_NODE)
		return false;
	if (sym->enum_member || is_field_sym(sym))
		return false;
	if (sym->namespace == NS_TYPEDEF)
		return false;
	if (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC | MOD_EXTERN | MOD_TLS))
		return false;
	bt = unwrap_node_type(sym);
	if (!bt || bt->type == SYM_FN)
		return false;
	return true;
}

bool ts_is_callback_param(struct symbol *param)
{
	struct symbol *bt;

	if (!param)
		return false;
	bt = unwrap_node_type(param);
	if (!bt)
		return false;
	if (bt->type == SYM_FN)
		return true;
	if (bt->type == SYM_PTR) {
		struct symbol *pt = unwrap_node_type(bt->ctype.base_type);
		return pt && pt->type == SYM_FN;
	}
	return false;
}

struct symbol *ts_get_callable_fn(struct symbol *sym)
{
	struct symbol *t = unwrap_node_type(sym);

	if (!t)
		return NULL;
	if (t->type == SYM_PTR)
		t = unwrap_node_type(t->ctype.base_type);
	if (t && t->type == SYM_FN)
		return t;
	return NULL;
}

static bool is_ptr_type_sym(struct symbol *t)
{
	t = unwrap_node_type(t);
	return t && t->type == SYM_PTR;
}

static bool is_array_type_sym(struct symbol *t)
{
	t = unwrap_node_type(t);
	return t && t->type == SYM_ARRAY;
}

static bool is_void_type_sym(struct symbol *t)
{
	t = unwrap_node_type(t);
	return t == &void_ctype;
}

static bool is_trivial_c_type(struct symbol *t)
{
	/* In C all object types except void/fn are trivial. */
	t = unwrap_node_type(t);
	return t && t != &void_ctype && t != &bad_ctype && t->type != SYM_FN;
}

static const char *sym_name(struct symbol *sym)
{
	if (sym && sym->ident)
		return sym->ident->name;
	return "";
}

struct expression *ts_strip_noop_wrappers(struct expression *e)
{
	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if (e->type == EXPR_IMPLIED_CAST && e->cast_expression &&
		    e->ctype && e->cast_expression->ctype) {
			struct symbol *dst = unwrap_node_type(e->ctype);
			struct symbol *src = unwrap_node_type(e->cast_expression->ctype);
			if (dst == src && dst && dst->type != SYM_BITFIELD) {
				e = e->cast_expression;
				continue;
			}
		}
		break;
	}
	return e;
}

struct expression *ts_unwrap_direct_lval_sym(struct expression *e, struct symbol **sym_out)
{
	if (sym_out)
		*sym_out = NULL;
	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if (e->type == EXPR_PREOP && e->op == '*' && e->ts_is_lval_deref &&
		    e->unop && e->unop->type == EXPR_SYMBOL && e->unop->symbol) {
			if (sym_out)
				*sym_out = e->unop->symbol;
			return e;
		}
		if (e->type == EXPR_SYMBOL && e->symbol && !e->ts_is_addrof &&
		    !e->ts_is_array_decay && !e->ts_is_fn_decay) {
			if (sym_out)
				*sym_out = e->symbol;
			return e;
		}
		break;
	}
	return NULL;
}

struct symbol *ts_get_direct_callee(struct expression *call)
{
	struct expression *fn;
	struct symbol *sym = NULL;

	if (!call || call->type != EXPR_CALL || !call->fn)
		return NULL;
	fn = ts_unwrap_callee_expr(call->fn);
	if (!fn)
		return NULL;
	if (fn->type == EXPR_SYMBOL && fn->symbol)
		sym = fn->symbol;
	else if (fn->type == EXPR_PREOP && fn->op == '*' && fn->ts_is_lval_deref &&
		 fn->unop && fn->unop->type == EXPR_SYMBOL)
		sym = fn->unop->symbol;
	if (!sym)
		return NULL;
	if (unwrap_node_type(sym) && unwrap_node_type(sym)->type == SYM_FN)
		return sym;
	return NULL;
}

static struct expression *get_fun_ptr_field_base(struct expression *call, struct symbol *decl)
{
	struct expression *fn;

	if (!call || call->type != EXPR_CALL || !is_field_sym(decl))
		return NULL;
	fn = ts_unwrap_callee_expr(call->fn);
	if (fn && fn->ts_is_member_deref && expr_ts_orig_base(fn))
		return expr_ts_orig_base(fn);
	return NULL;
}

struct symbol *ts_get_trylock_callee(struct expression *call)
{
	struct symbol *decl;

	if (!call || call->type != EXPR_CALL || !call->ctype)
		return NULL;
	if (!ts_is_try_return_type(call->ctype))
		return NULL;
	decl = ts_get_call_decl(call);
	if (!decl)
		return NULL;
	for (struct ts_attr *a = ts_get_decl_attrs(decl); a; a = a->next) {
		if (ts_is_trylock_attr(a) && ts_trylock_attr_applies_to(a, call->ctype))
			return decl;
	}
	return NULL;
}

struct ts_domain ts_get_trylock_call_domain(struct expression *call)
{
	struct ts_domain dom;

	if (call && call->ctype && ts_domain_for_scalar(call->ctype, &dom))
		return dom;
	ts_domain_for_type(&bool_ctype, &dom);
	return dom;
}

bool ts_refers_to_bitfield(struct expression *e, unsigned int *width_out)
{
	struct symbol *t;

	e = ts_strip_noop_wrappers(e);
	if (!e)
		return false;
	if (e->ts_is_member_deref && expr_ts_member_sym(e)) {
		t = unwrap_node_type(expr_ts_member_sym(e));
		if (t && t->type == SYM_BITFIELD) {
			if (width_out)
				*width_out = (unsigned int)t->bit_size;
			return true;
		}
	}
	t = unwrap_node_type(e->ctype);
	if (t && t->type == SYM_BITFIELD) {
		if (width_out)
			*width_out = (unsigned int)t->bit_size;
		return true;
	}
	return false;
}

bool ts_is_null_pointer_const_expr(struct expression *e)
{
	struct ts_int v;

	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if ((e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
		     e->type == EXPR_IMPLIED_CAST) && is_ptr_type_sym(e->ctype)) {
			e = e->cast_expression;
			continue;
		}
		break;
	}
	if (!e)
		return false;
	if (unwrap_node_type(e->ctype) == &nullptr_ctype)
		return true;
	if (ts_eval_ice(e, &v, NULL) && ts_int_is_zero(v))
		return true;
	return false;
}

/* ========================================================================
 * Diagnostics Buffer & Clang-Compatible Formatting
 * ======================================================================== */

void ts_diag_list_init(struct ts_diag_list *dl, bool dedup)
{
	memset(dl, 0, sizeof(*dl));
	dl->dedup = dedup;
}

void ts_diag_list_free(struct ts_diag_list *dl)
{
	if (!dl)
		return;
	for (unsigned int i = 0; i < dl->nr; i++) {
		free(dl->items[i].msg);
		for (unsigned int j = 0; j < dl->items[i].nr_notes; j++)
			free(dl->items[i].notes[j].msg);
		free(dl->items[i].notes);
	}
	free(dl->items);
	memset(dl, 0, sizeof(*dl));
}

static char *ts_asprintf(const char *fmt, ...) FORMAT_ATTR(1);
static char *ts_asprintf(const char *fmt, ...)
{
	char stack[256];
	va_list ap, ap2;
	int n;

	va_start(ap, fmt);
	va_copy(ap2, ap);
	n = vsnprintf(stack, sizeof(stack), fmt, ap);
	va_end(ap);

	if (n < 0) {
		va_end(ap2);
		return ts_xstrdup("");
	}
	if ((size_t)n < sizeof(stack)) {
		va_end(ap2);
		return ts_xstrdup(stack);
	}
	char *buf = ts_xmalloc((size_t)n + 1);
	vsnprintf(buf, (size_t)n + 1, fmt, ap2);
	va_end(ap2);
	return buf;
}

static void diag_add_note(struct ts_diag *d, struct position pos, char *msg)
{
	d->notes = ts_xrealloc(d->notes, (d->nr_notes + 1) * sizeof(*d->notes));
	d->notes[d->nr_notes].pos = pos;
	d->notes[d->nr_notes].msg = msg;
	d->nr_notes++;
}

static void diag_append_verbose_fn(struct ts_analyzer *a, struct ts_diag *d)
{
	if (!d || !a->cur_fn ||
	    !diag_is_enabled(d->pos, DIAG_TS_VERBOSE, Wthread_safety_verbose))
		return;
	struct position pos = a->cur_fn->pos;
	struct symbol *fn_t = unwrap_node_type(a->cur_fn);
	if (fn_t && fn_t->stmt && fn_t->stmt->pos.line)
		pos = fn_t->stmt->pos;
	diag_add_note(d, pos, ts_asprintf("thread warning in function '%s'", sym_name(a->cur_fn)));
}

static struct ts_diag *diag_push(struct ts_analyzer *a, struct ts_diag_list *dl,
				 struct position pos, enum diag_action action,
				 char *msg, bool dedup_ignore_notes)
{
	if (!dl)
		dl = &a->diags;
	if (!pos.line && a->cur_fn)
		pos = a->cur_fn->pos;

	if (dl->dedup) {
		for (unsigned int i = 0; i < dl->nr; i++) {
			if (ts_cmp_pos(dl->items[i].pos, pos) == 0 &&
			    dl->items[i].action == action &&
			    strcmp(dl->items[i].msg, msg) == 0 &&
			    dedup_ignore_notes) {
				free(msg);
				return NULL;
			}
		}
	}

	if (dl->nr == dl->cap) {
		dl->cap = dl->cap ? dl->cap * 2 : 8;
		dl->items = ts_xrealloc(dl->items, dl->cap * sizeof(*dl->items));
	}
	struct ts_diag *d = &dl->items[dl->nr++];
	memset(d, 0, sizeof(*d));
	d->pos = pos;
	d->msg = msg;
	d->seq = dl->nr - 1;
	d->action = action;
	return d;
}

static bool diag_is_exact_dup(const struct ts_diag_list *dl, const struct ts_diag *cand)
{
	for (unsigned int i = 0; i < dl->nr; i++) {
		const struct ts_diag *e = &dl->items[i];
		if (ts_cmp_pos(e->pos, cand->pos) != 0)
			continue;
		if (e->action != cand->action)
			continue;
		if (strcmp(e->msg, cand->msg) != 0)
			continue;
		if (e->nr_notes != cand->nr_notes)
			continue;
		bool same = true;
		for (unsigned int j = 0; j < e->nr_notes; j++) {
			if (ts_cmp_pos(e->notes[j].pos, cand->notes[j].pos) != 0 ||
			    strcmp(e->notes[j].msg, cand->notes[j].msg) != 0) {
				same = false;
				break;
			}
		}
		if (same)
			return true;
	}
	return false;
}

void ts_diag_merge_into(struct ts_diag_list *dst, struct ts_diag_list *src)
{
	if (!dst || !src)
		return;
	for (unsigned int i = 0; i < src->nr; i++) {
		if (dst->dedup && diag_is_exact_dup(dst, &src->items[i])) {
			free(src->items[i].msg);
			for (unsigned int j = 0; j < src->items[i].nr_notes; j++)
				free(src->items[i].notes[j].msg);
			free(src->items[i].notes);
			continue;
		}
		if (dst->nr == dst->cap) {
			dst->cap = dst->cap ? dst->cap * 2 : 8;
			dst->items = ts_xrealloc(dst->items, dst->cap * sizeof(*dst->items));
		}
		dst->items[dst->nr] = src->items[i];
		dst->items[dst->nr].seq = dst->nr;
		dst->nr++;
	}
	free(src->items);
	src->items = NULL;
	src->nr = 0;
	src->cap = 0;
}

static int cmp_diag(const void *pa, const void *pb)
{
	const struct ts_diag *a = pa;
	const struct ts_diag *b = pb;
	int c = ts_cmp_pos(a->pos, b->pos);
	if (c != 0)
		return c;
	return a->seq < b->seq ? -1 : (a->seq > b->seq ? 1 : 0);
}

static void emit_diagnostics(struct ts_diag_list *dl)
{
	if (!dl || !dl->nr)
		return;
	qsort(dl->items, dl->nr, sizeof(*dl->items), cmp_diag);
	for (unsigned int i = 0; i < dl->nr; i++) {
		struct ts_diag *d = &dl->items[i];
		if (d->action == DIAG_IGNORED)
			continue;
		diag_emit(d->pos, d->action, "%s", d->msg);
		for (unsigned int j = 0; j < d->nr_notes; j++)
			info(d->notes[j].pos, "note: %s", d->notes[j].msg);
	}
}

static const char *lock_kind_str(enum ts_lock_kind lk)
{
	return lk == TS_LK_SHARED ? "shared" : "exclusive";
}

static const char *cap_kind_str(const char *kind)
{
	return kind ? kind : "";
}

static const char *cap_kind_sp(const char *kind)
{
	return (kind && kind[0]) ? " " : "";
}

static void diag_drop_if_exact_dup(struct ts_diag_list *dl, struct ts_diag *d)
{
	if (!dl || !dl->dedup || dl->nr <= 1)
		return;
	struct ts_diag saved = *d;
	dl->nr--;
	if (diag_is_exact_dup(dl, &saved)) {
		free(saved.msg);
		for (unsigned int j = 0; j < saved.nr_notes; j++)
			free(saved.notes[j].msg);
		free(saved.notes);
	} else {
		dl->items[dl->nr++] = saved;
	}
}

static inline struct position ts_diag_pos(const struct ts_analyzer *a, struct position pos)
{
	if (!pos.line && a->cur_fn)
		return a->cur_fn->pos;
	return pos;
}

static void warn_invalid_lock(struct ts_analyzer *a, struct position loc,
			      struct ts_diag_list *dl)
{
	struct ts_diag_list *target = dl ? dl : &a->diags;
	const char *msg = "cannot resolve lock expression";
	enum diag_action act;

	if (!loc.line)
		return;
	act = diag_resolve(loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis);
	if (act == DIAG_IGNORED)
		return;
	for (unsigned int i = 0; i < target->nr; i++) {
		if (ts_cmp_pos(target->items[i].pos, loc) == 0 &&
		    target->items[i].action == act &&
		    strcmp(target->items[i].msg, msg) == 0)
			return;
	}
	struct ts_diag *d = diag_push(a, dl, loc, act, ts_xstrdup(msg), true);
	if (d)
		diag_append_verbose_fn(a, d);
}

static void warn_unmatched_unlock(struct ts_analyzer *a, const char *kind, const char *name,
				  struct position loc, struct position prev_loc,
				  struct ts_diag_list *dl)
{
	loc = ts_diag_pos(a, loc);
	enum diag_action act = diag_resolve(loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis);

	if (act == DIAG_IGNORED)
		return;
	struct ts_diag *d = diag_push(a, dl, loc, act,
				      ts_asprintf("releasing %s%s'%s' that was not held",
						  cap_kind_str(kind), cap_kind_sp(kind), name),
				      false);
	if (!d)
		return;
	if (prev_loc.line)
		diag_add_note(d, prev_loc,
			      (kind && kind[0]) ? ts_asprintf("%s released here", kind)
						: ts_xstrdup("released here"));
	diag_append_verbose_fn(a, d);
	diag_drop_if_exact_dup(dl ? dl : &a->diags, d);
}

static void warn_incorrect_unlock_kind(struct ts_analyzer *a, const char *kind, const char *name,
				       enum ts_lock_kind expected, enum ts_lock_kind received,
				       struct position lock_loc, struct position unlock_loc,
				       struct ts_diag_list *dl)
{
	unlock_loc = ts_diag_pos(a, unlock_loc);
	enum diag_action act = diag_resolve(unlock_loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis);

	if (act == DIAG_IGNORED)
		return;
	struct ts_diag *d = diag_push(a, dl, unlock_loc, act,
		ts_asprintf("releasing %s%s'%s' using %s access, expected %s access",
			  cap_kind_str(kind), cap_kind_sp(kind), name,
			  lock_kind_str(received), lock_kind_str(expected)),
		false);
	if (!d)
		return;
	if (lock_loc.line)
		diag_add_note(d, lock_loc,
			      (kind && kind[0]) ? ts_asprintf("%s acquired here", kind)
						: ts_xstrdup("acquired here"));
	diag_append_verbose_fn(a, d);
	diag_drop_if_exact_dup(dl ? dl : &a->diags, d);
}

static void warn_double_lock(struct ts_analyzer *a, const char *kind, const char *name,
			     struct position lock_loc, struct position dbl_loc,
			     struct ts_diag_list *dl)
{
	dbl_loc = ts_diag_pos(a, dbl_loc);
	enum diag_action act = diag_resolve(dbl_loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis);

	if (act == DIAG_IGNORED)
		return;
	struct ts_diag *d = diag_push(a, dl, dbl_loc, act,
				      ts_asprintf("acquiring %s%s'%s' that is already held",
						  cap_kind_str(kind), cap_kind_sp(kind), name),
				      false);
	if (!d)
		return;
	if (lock_loc.line)
		diag_add_note(d, lock_loc,
			      (kind && kind[0]) ? ts_asprintf("%s acquired here", kind)
						: ts_xstrdup("acquired here"));
	diag_append_verbose_fn(a, d);
	diag_drop_if_exact_dup(dl ? dl : &a->diags, d);
}

void ts_warn_mutex_held_end_of_scope(struct ts_analyzer *a, const char *kind, const char *name,
				     struct position lock_loc, struct position end_loc,
				     enum ts_lek lek, bool reentrancy_mismatch,
				     struct ts_diag_list *dl)
{
	enum diag_action act;
	char *msg;

	if (!end_loc.line && a->cfg && a->cfg->exit)
		end_loc = a->cfg->exit->exit_pos;
	end_loc = ts_diag_pos(a, end_loc);
	act = diag_resolve(end_loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis);
	if (act == DIAG_IGNORED)
		return;
	switch (lek) {
	case TS_LEK_LOCKED_SOME_PREDECESSORS:
		msg = ts_asprintf("%s%s'%s' is not held on every path through here%s",
				cap_kind_str(kind), cap_kind_sp(kind), name,
				reentrancy_mismatch ? " with equal reentrancy depth" : "");
		break;
	case TS_LEK_LOCKED_SOME_LOOP_ITERATIONS:
		msg = ts_asprintf("expecting %s%s'%s' to be held at start of each loop%s",
				cap_kind_str(kind), cap_kind_sp(kind), name,
				reentrancy_mismatch ? " with equal reentrancy depth" : "");
		break;
	case TS_LEK_LOCKED_AT_END_OF_FUNCTION:
		msg = ts_asprintf("%s%s'%s' is still held at the end of function",
				cap_kind_str(kind), cap_kind_sp(kind), name);
		break;
	case TS_LEK_NOT_LOCKED_AT_END_OF_FUNCTION:
		msg = ts_asprintf("expecting %s%s'%s' to be held at the end of function",
				cap_kind_str(kind), cap_kind_sp(kind), name);
		break;
	default:
		return;
	}
	struct ts_diag *d = diag_push(a, dl, end_loc, act, msg, true);
	if (!d)
		return;
	if (lock_loc.line)
		diag_add_note(d, lock_loc,
			      (kind && kind[0]) ? ts_asprintf("%s acquired here", kind)
						: ts_xstrdup("acquired here"));
	diag_append_verbose_fn(a, d);
}

static void warn_exclusive_and_shared(struct ts_analyzer *a, const char *kind, const char *name,
				      struct position loc1, struct position loc2,
				      struct ts_diag_list *dl)
{
	loc1 = ts_diag_pos(a, loc1);
	enum diag_action act = diag_resolve(loc1, DIAG_TS_ANALYSIS, Wthread_safety_analysis);

	if (act == DIAG_IGNORED)
		return;
	struct ts_diag *d = diag_push(a, dl, loc1, act,
		ts_asprintf("%s%s'%s' is acquired exclusively and shared in the same scope",
			  cap_kind_str(kind), cap_kind_sp(kind), name),
		false);
	if (!d)
		return;
	if (loc2.line)
		diag_add_note(d, loc2,
			      ts_asprintf("the other acquisition of %s%s'%s' is here",
					  cap_kind_str(kind), cap_kind_sp(kind), name));
	diag_append_verbose_fn(a, d);
	diag_drop_if_exact_dup(dl ? dl : &a->diags, d);
}

static void warn_no_mutex_held(struct ts_analyzer *a, struct symbol *decl,
			       enum ts_pok pok, enum ts_access_kind ak,
			       struct position loc)
{
	bool is_deref;
	bool is_ptr_pok = (pok == TS_POK_PASS_PTR || pok == TS_POK_PT_PASS_PTR ||
			   pok == TS_POK_RETURN_PTR || pok == TS_POK_PT_RETURN_PTR);
	loc = ts_diag_pos(a, loc);
	if (is_ptr_pok && !diag_is_enabled(loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis))
		return;
	enum diag_action act = is_ptr_pok
		? diag_resolve(loc, DIAG_TS_POINTER, Wthread_safety_pointer)
		: diag_resolve(loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis);
	const char *rw = (ak == TS_AK_WRITTEN) ? "writing" : "reading";
	const char *excl = (ak == TS_AK_WRITTEN) ? " exclusively" : "";

	if (act == DIAG_IGNORED)
		return;
	switch (pok) {
	case TS_POK_VAR_ACCESS:
	case TS_POK_PASS_PTR:
	case TS_POK_RETURN_PTR:
		is_deref = false;
		break;
	case TS_POK_VAR_DEREF:
	case TS_POK_PT_PASS_PTR:
	case TS_POK_PT_RETURN_PTR:
		is_deref = true;
		break;
	default:
		return;
	}
	char *msg = is_deref
		? ts_asprintf("%s the value pointed to by '%s' requires holding any mutex%s",
			    rw, sym_name(decl), excl)
		: ts_asprintf("%s variable '%s' requires holding any mutex%s",
			    rw, sym_name(decl), excl);
	struct ts_diag *d = diag_push(a, NULL, loc, act, msg, false);
	if (d)
		diag_append_verbose_fn(a, d);
}

static void warn_guarded_by_any_read(struct ts_analyzer *a, struct symbol *decl,
				     enum ts_pok pok, char **names, unsigned int nr,
				     struct position loc)
{
	bool is_deref;
	bool is_ptr_pok = (pok == TS_POK_PASS_PTR || pok == TS_POK_PT_PASS_PTR ||
			   pok == TS_POK_RETURN_PTR || pok == TS_POK_PT_RETURN_PTR);
	loc = ts_diag_pos(a, loc);
	if (is_ptr_pok && !diag_is_enabled(loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis))
		return;
	enum diag_action act = is_ptr_pok
		? diag_resolve(loc, DIAG_TS_POINTER, Wthread_safety_pointer)
		: diag_resolve(loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis);

	if (act == DIAG_IGNORED || nr == 0)
		return;
	is_deref = (pok == TS_POK_VAR_DEREF || pok == TS_POK_PT_PASS_PTR ||
		    pok == TS_POK_PT_RETURN_PTR);

	size_t total = 1;
	for (unsigned int i = 0; i < nr; i++)
		total += strlen(names[i]) + 4;
	char *joined = ts_xmalloc(total);
	size_t off = 0;
	for (unsigned int i = 0; i < nr; i++) {
		if (i > 0) {
			joined[off++] = ',';
			joined[off++] = ' ';
		}
		joined[off++] = '\'';
		size_t l = strlen(names[i]);
		memcpy(joined + off, names[i], l);
		off += l;
		joined[off++] = '\'';
	}
	joined[off] = '\0';

	char *msg = ts_asprintf("reading %s '%s' requires holding at least one of %s",
			      is_deref ? "the value pointed to by" : "variable",
			      sym_name(decl), joined);
	free(joined);
	struct ts_diag *d = diag_push(a, NULL, loc, act, msg, false);
	if (d)
		diag_append_verbose_fn(a, d);
}

static void warn_mutex_not_held(struct ts_analyzer *a, const char *kind, struct symbol *decl,
				enum ts_pok pok, const char *lock_name, enum ts_lock_kind lk,
				struct position loc, const char *near_match)
{
	bool is_ptr_pok = (pok == TS_POK_PASS_PTR || pok == TS_POK_PT_PASS_PTR ||
			   pok == TS_POK_RETURN_PTR || pok == TS_POK_PT_RETURN_PTR);
	enum diag_action act;

	loc = ts_diag_pos(a, loc);
	if ((is_ptr_pok || near_match) &&
	    !diag_is_enabled(loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis))
		return;
	if (is_ptr_pok)
		act = diag_resolve(loc, DIAG_TS_POINTER, Wthread_safety_pointer);
	else if (near_match)
		act = diag_resolve(loc, DIAG_TS_PRECISE, Wthread_safety_precise);
	else
		act = diag_resolve(loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis);
	if (act == DIAG_IGNORED)
		return;

	const char *rw = (lk == TS_LK_EXCLUSIVE) ? "writing" : "reading";
	const char *excl = (lk == TS_LK_EXCLUSIVE) ? " exclusively" : "";
	const char *dname = sym_name(decl);
	const char *ks = cap_kind_str(kind);
	const char *ksp = cap_kind_sp(kind);
	char *msg = NULL;

	switch (pok) {
	case TS_POK_VAR_ACCESS:
		msg = ts_asprintf("%s variable '%s' requires holding %s%s'%s'%s",
				rw, dname, ks, ksp, lock_name, excl);
		break;
	case TS_POK_VAR_DEREF:
		msg = ts_asprintf("%s the value pointed to by '%s' requires holding %s%s'%s'%s",
				rw, dname, ks, ksp, lock_name, excl);
		break;
	case TS_POK_FUNC_CALL:
		msg = ts_asprintf("calling function '%s' requires holding %s%s'%s'%s",
				dname, ks, ksp, lock_name, excl);
		break;
	case TS_POK_PASS_PTR:
		msg = ts_asprintf("passing pointer to variable '%s' requires holding %s%s'%s'%s",
				dname, ks, ksp, lock_name, excl);
		break;
	case TS_POK_PT_PASS_PTR:
		msg = ts_asprintf("passing pointer '%s' requires holding %s%s'%s'%s",
				dname, ks, ksp, lock_name, excl);
		break;
	case TS_POK_RETURN_PTR:
		msg = ts_asprintf("returning pointer to variable '%s' requires holding %s%s'%s'%s",
				dname, ks, ksp, lock_name, excl);
		break;
	case TS_POK_PT_RETURN_PTR:
		msg = ts_asprintf("returning pointer '%s' requires holding %s%s'%s'%s",
				dname, ks, ksp, lock_name, excl);
		break;
	}

	struct ts_diag *d = diag_push(a, NULL, loc, act, msg, false);
	if (!d)
		return;
	if (near_match)
		diag_add_note(d, loc, ts_asprintf("found near match '%s'", near_match));
	if (diag_is_enabled(loc, DIAG_TS_VERBOSE, Wthread_safety_verbose) &&
	    pok == TS_POK_VAR_ACCESS && decl && decl->pos.line)
		diag_add_note(d, decl->pos, ts_xstrdup("guarded_by declared here"));
	diag_append_verbose_fn(a, d);
}

static void warn_acquire_negative(struct ts_analyzer *a, const char *kind, const char *lock_name,
				  const char *neg_name, struct position loc,
				  struct ts_diag_list *dl)
{
	loc = ts_diag_pos(a, loc);
	if (!diag_is_enabled(loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis))
		return;
	enum diag_action act = diag_resolve(loc, DIAG_TS_NEGATIVE, Wthread_safety_negative);

	if (act == DIAG_IGNORED)
		return;
	struct ts_diag *d = diag_push(a, dl, loc, act,
		ts_asprintf("acquiring %s%s'%s' requires negative capability '%s'",
			  cap_kind_str(kind), cap_kind_sp(kind), lock_name, neg_name),
		true);
	if (d)
		diag_append_verbose_fn(a, d);
}

static void warn_fun_negative(struct ts_analyzer *a, struct symbol *decl,
			      const char *neg_name, struct position loc)
{
	loc = ts_diag_pos(a, loc);
	enum diag_action act = diag_resolve(loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis);

	if (act == DIAG_IGNORED)
		return;
	struct ts_diag *d = diag_push(a, NULL, loc, act,
		ts_asprintf("calling function '%s' requires negative capability '%s'",
			  sym_name(decl), neg_name),
		false);
	if (d)
		diag_append_verbose_fn(a, d);
}

void ts_warn_fun_excludes_lock(struct ts_analyzer *a, const char *kind, const char *fn_name,
			       const char *lock_name, struct position loc,
			       struct ts_diag_list *dl)
{
	loc = ts_diag_pos(a, loc);
	enum diag_action act = diag_resolve(loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis);

	if (act == DIAG_IGNORED)
		return;
	struct ts_diag *d = diag_push(a, dl, loc, act,
		ts_asprintf("cannot call function '%s' while %s%s'%s' is held",
			  fn_name, cap_kind_str(kind), cap_kind_sp(kind), lock_name),
		true);
	if (d)
		diag_append_verbose_fn(a, d);
}

static void warn_acquired_before(struct ts_analyzer *a, const char *kind,
				 const char *l1, const char *l2, struct position loc,
				 struct ts_diag_list *dl)
{
	loc = ts_diag_pos(a, loc);
	enum diag_action act = diag_resolve(loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis);

	if (act == DIAG_IGNORED)
		return;
	struct ts_diag *d = diag_push(a, dl, loc, act,
		ts_asprintf("%s%s'%s' must be acquired before '%s'",
			  cap_kind_str(kind), cap_kind_sp(kind), l1, l2), true);
	if (d)
		diag_append_verbose_fn(a, d);
}

static void warn_before_after_cycle(struct ts_analyzer *a, const char *l1,
				    struct position loc, struct ts_diag_list *dl)
{
	loc = ts_diag_pos(a, loc);
	enum diag_action act = diag_resolve(loc, DIAG_TS_ANALYSIS, Wthread_safety_analysis);

	if (act == DIAG_IGNORED)
		return;
	struct ts_diag *d = diag_push(a, dl, loc, act,
		ts_asprintf("cycle in acquired_before/after dependencies, starting with '%s'", l1),
		true);
	if (d)
		diag_append_verbose_fn(a, d);
}

/* ========================================================================
 * Canonical Capability SExpr Pool, Comparison, and C-Style Printing
 * ======================================================================== */

static struct ts_sexpr *sexpr_alloc(struct ts_analyzer *a, enum ts_sexpr_kind kind)
{
	struct ts_sexpr *e = ts_xcalloc(1, sizeof(*e));
	e->kind = kind;
	if (a->nr_sexprs == a->cap_sexprs) {
		a->cap_sexprs = a->cap_sexprs ? a->cap_sexprs * 2 : 64;
		a->sexpr_pool = ts_xrealloc(a->sexpr_pool, a->cap_sexprs * sizeof(*a->sexpr_pool));
	}
	a->sexpr_pool[a->nr_sexprs++] = e;
	return e;
}

static void sexpr_pool_free(struct ts_analyzer *a)
{
	for (unsigned int i = 0; i < a->nr_sexprs; i++) {
		free(a->sexpr_pool[i]->args);
		free(a->sexpr_pool[i]);
	}
	free(a->sexpr_pool);
	a->sexpr_pool = NULL;
	a->nr_sexprs = 0;
	a->cap_sexprs = 0;
}

static bool sexpr_contains_undefined(const struct ts_sexpr *e)
{
	if (!e)
		return true;
	switch (e->kind) {
	case TS_SE_UNDEFINED:
		return true;
	case TS_SE_PROJECT:
	case TS_SE_CAST:
	case TS_SE_UNOP:
		return sexpr_contains_undefined(e->sub1);
	case TS_SE_ARRAY_INDEX:
	case TS_SE_BINOP:
		return sexpr_contains_undefined(e->sub1) ||
		       sexpr_contains_undefined(e->sub2);
	case TS_SE_COND:
		return sexpr_contains_undefined(e->sub1) ||
		       (e->sub2 != e->sub1 && sexpr_contains_undefined(e->sub2)) ||
		       sexpr_contains_undefined(e->sub3);
	case TS_SE_CALL:
		if (sexpr_contains_undefined(e->sub1))
			return true;
		for (unsigned int i = 0; i < e->nr_args; i++) {
			if (sexpr_contains_undefined(e->args[i]))
				return true;
		}
		return false;
	default:
		return false;
	}
}

static bool sexpr_compare(const struct ts_sexpr *e1, const struct ts_sexpr *e2, bool allow_wildcard)
{
	if (!e1 || !e2 || e1->kind == TS_SE_UNDEFINED || e2->kind == TS_SE_UNDEFINED)
		return false;
	if (e1 == e2)
		return !sexpr_contains_undefined(e1);
	if (allow_wildcard && (e1->kind == TS_SE_WILDCARD || e2->kind == TS_SE_WILDCARD))
		return !sexpr_contains_undefined(e1) && !sexpr_contains_undefined(e2);
	if (e1->kind != e2->kind)
		return false;

	switch (e1->kind) {
	case TS_SE_LIT_VAR:
		return e1->decl == e2->decl && e1->def_id == e2->def_id;
	case TS_SE_PROJECT:
		return e1->decl == e2->decl &&
		       sexpr_compare(e1->sub1, e2->sub1, allow_wildcard);
	case TS_SE_ARRAY_INDEX:
		return sexpr_compare(e1->sub1, e2->sub1, allow_wildcard) &&
		       sexpr_compare(e1->sub2, e2->sub2, allow_wildcard);
	case TS_SE_CALL:
		if (e1->nr_args != e2->nr_args)
			return false;
		if (!sexpr_compare(e1->sub1, e2->sub1, allow_wildcard))
			return false;
		for (unsigned int i = 0; i < e1->nr_args; i++) {
			if (!sexpr_compare(e1->args[i], e2->args[i], allow_wildcard))
				return false;
		}
		return true;
	case TS_SE_UNOP:
		return e1->op == e2->op &&
		       sexpr_compare(e1->sub1, e2->sub1, allow_wildcard);
	case TS_SE_BINOP:
		return e1->op == e2->op &&
		       sexpr_compare(e1->sub1, e2->sub1, allow_wildcard) &&
		       sexpr_compare(e1->sub2, e2->sub2, allow_wildcard);
	case TS_SE_CAST:
		return e1->is_obj_to_ptr == e2->is_obj_to_ptr &&
		       sexpr_compare(e1->sub1, e2->sub1, allow_wildcard);
	case TS_SE_COND:
		return sexpr_compare(e1->sub1, e2->sub1, allow_wildcard) &&
		       ((e1->sub2 == e1->sub1 && e2->sub2 == e2->sub1) ||
			sexpr_compare(e1->sub2, e2->sub2, allow_wildcard)) &&
		       sexpr_compare(e1->sub3, e2->sub3, allow_wildcard);
	case TS_SE_LIT_INT:
		return ts_int_eq(e1->ival, e2->ival);
	case TS_SE_LIT_STR:
		if (!e1->str || !e2->str)
			return e1->str == e2->str;
		return e1->str->length == e2->str->length &&
		       memcmp(e1->str->data, e2->str->data, e1->str->length) == 0;
	case TS_SE_WILDCARD:
	case TS_SE_UNIVERSAL:
		return true;
	case TS_SE_UNDEFINED:
		return false;
	}
	return false;
}

bool ts_cap_should_ignore(const struct ts_cap_expr *c)
{
	return !c || !c->sexpr;
}

bool ts_cap_is_invalid(const struct ts_cap_expr *c)
{
	return c && c->sexpr && sexpr_contains_undefined(c->sexpr);
}

bool ts_cap_is_universal(const struct ts_cap_expr *c)
{
	return c && c->sexpr && c->sexpr->kind == TS_SE_UNIVERSAL;
}

bool ts_cap_equals(const struct ts_cap_expr *a, const struct ts_cap_expr *b)
{
	if (!a || !b || !a->sexpr || !b->sexpr)
		return false;
	return a->neg == b->neg && sexpr_compare(a->sexpr, b->sexpr, false);
}

bool ts_cap_matches(const struct ts_cap_expr *a, const struct ts_cap_expr *b)
{
	if (!a || !b || !a->sexpr || !b->sexpr)
		return false;
	if (a->neg != b->neg)
		return false;
	if (a->sexpr->kind == TS_SE_UNIVERSAL || b->sexpr->kind == TS_SE_UNIVERSAL)
		return a->sexpr->kind == b->sexpr->kind;
	return sexpr_compare(a->sexpr, b->sexpr, true);
}

bool ts_cap_matches_univ(const struct ts_cap_expr *held, const struct ts_cap_expr *req)
{
	if (!held || !req || !held->sexpr || !req->sexpr)
		return false;
	if (held->neg != req->neg)
		return false;
	if (held->sexpr->kind == TS_SE_UNIVERSAL)
		return true;
	return ts_cap_matches(held, req);
}

bool ts_cap_partially_matches(const struct ts_cap_expr *a, const struct ts_cap_expr *b)
{
	if (!a || !b || !a->sexpr || !b->sexpr)
		return false;
	if (a->neg != b->neg)
		return false;
	if (a->sexpr->kind != TS_SE_PROJECT || b->sexpr->kind != TS_SE_PROJECT)
		return false;
	return a->sexpr->decl == b->sexpr->decl;
}

struct symbol *ts_cap_value_decl(const struct ts_cap_expr *c)
{
	if (!c || !c->sexpr)
		return NULL;
	if (c->sexpr->kind == TS_SE_LIT_VAR || c->sexpr->kind == TS_SE_PROJECT)
		return c->sexpr->decl;
	return NULL;
}

struct ts_cap_expr ts_cap_negate(struct ts_cap_expr c)
{
	c.neg = !c.neg;
	return c;
}

/* C-style SExpr printer matching Clang's PrettyPrinter (CStyle = true) */
struct ts_strbuf {
	char *buf;
	size_t len;
	size_t cap;
};

static void sb_append(struct ts_strbuf *sb, const char *s)
{
	if (!s || !*s)
		return;
	size_t n = strlen(s);
	if (sb->len >= sb->cap - 1)
		return;
	if (n > sb->cap - 1 - sb->len)
		n = sb->cap - 1 - sb->len;
	memcpy(sb->buf + sb->len, s, n);
	sb->len += n;
	sb->buf[sb->len] = '\0';
}

enum {
	PREC_ATOM = 0,
	PREC_POSTFIX = 1,
	PREC_UNARY = 2,
	PREC_BINARY = 3,
	PREC_OTHER = 4,
	PREC_MAX = 6,
};

static unsigned int sexpr_prec(const struct ts_sexpr *e)
{
	if (!e)
		return PREC_ATOM;
	switch (e->kind) {
	case TS_SE_LIT_VAR:
	case TS_SE_LIT_INT:
	case TS_SE_LIT_STR:
	case TS_SE_WILDCARD:
	case TS_SE_UNIVERSAL:
	case TS_SE_UNDEFINED:
	case TS_SE_CAST:
		return PREC_ATOM;
	case TS_SE_PROJECT:
	case TS_SE_ARRAY_INDEX:
	case TS_SE_CALL:
		return PREC_POSTFIX;
	case TS_SE_UNOP:
		return PREC_UNARY;
	case TS_SE_BINOP:
		return PREC_BINARY;
	case TS_SE_COND:
		return PREC_OTHER;
	}
	return PREC_MAX;
}

static const char *binop_str(int op)
{
	switch (op) {
	case '+': return "+";
	case '-': return "-";
	case '*': return "*";
	case '/': return "/";
	case '%': return "%";
	case '&': return "&";
	case '|': return "|";
	case '^': return "^";
	case SPECIAL_LEFTSHIFT: return "<<";
	case SPECIAL_RIGHTSHIFT: return ">>";
	case '<':
	case SPECIAL_UNSIGNED_LT: return "<";
	case '>':
	case SPECIAL_UNSIGNED_GT: return ">";
	case SPECIAL_LTE:
	case SPECIAL_UNSIGNED_LTE: return "<=";
	case SPECIAL_GTE:
	case SPECIAL_UNSIGNED_GTE: return ">=";
	case SPECIAL_EQUAL: return "==";
	case SPECIAL_NOTEQUAL: return "!=";
	case SPECIAL_LOGICAL_AND: return "&&";
	case SPECIAL_LOGICAL_OR: return "||";
	default: return "?";
	}
}

static void print_qualified_slot(const struct ts_sexpr *e, struct ts_strbuf *sb)
{
	struct symbol *rec = e->parent_record;
	if (!rec && e->decl && is_field_sym(e->decl))
		rec = e->decl->ts_parent;
	while (rec && !rec->ident && rec->ts_parent)
		rec = rec->ts_parent;
	if (rec && rec->ident) {
		sb_append(sb, rec->ident->name);
		sb_append(sb, "::");
	}
	sb_append(sb, sym_name(e->decl));
}

static bool is_anon_project(const struct ts_sexpr *e)
{
	return e && e->kind == TS_SE_PROJECT &&
	       (!e->decl || !e->decl->ident || !e->decl->ident->name[0]);
}

static void print_sexpr(const struct ts_sexpr *e, struct ts_strbuf *sb, unsigned int p)
{
	if (sb->len >= sb->cap - 1)
		return;
	if (!e) {
		sb_append(sb, "#null");
		return;
	}
	if (sexpr_prec(e) > p) {
		sb_append(sb, "(");
		print_sexpr(e, sb, PREC_MAX);
		sb_append(sb, ")");
		return;
	}
	switch (e->kind) {
	case TS_SE_UNDEFINED:
		sb_append(sb, "#undefined");
		return;
	case TS_SE_WILDCARD:
	case TS_SE_UNIVERSAL:
		sb_append(sb, "*");
		return;
	case TS_SE_LIT_INT: {
		char tmp[80];
		ts_int_format(e->ival, tmp, sizeof(tmp));
		sb_append(sb, tmp);
		return;
	}
	case TS_SE_LIT_STR: {
		sb_append(sb, "\"");
		if (e->str && e->str->length > 0) {
			unsigned int slen = e->str->length - 1;
			for (unsigned int i = 0; i < slen; i++) {
				char ch = e->str->data[i];
				char esc[3] = { ch, '\0', '\0' };
				if (ch == '"' || ch == '\\') {
					esc[0] = '\\';
					esc[1] = ch;
				}
				sb_append(sb, esc);
			}
		}
		sb_append(sb, "\"");
		return;
	}
	case TS_SE_LIT_VAR:
		if (e->decl && e->decl->ident)
			sb_append(sb, e->decl->ident->name);
		else
			sb_append(sb, "<temporary>");
		return;
	case TS_SE_PROJECT: {
		if (is_anon_project(e)) {
			print_sexpr(e->sub1, sb, PREC_POSTFIX);
			return;
		}
		bool arrow = e->is_arrow;
		const struct ts_sexpr *rec = e->sub1;
		while (rec && is_anon_project(rec)) {
			arrow |= rec->is_arrow;
			rec = rec->sub1;
		}
		if (rec && rec->kind == TS_SE_WILDCARD) {
			sb_append(sb, "&");
			print_qualified_slot(e, sb);
			return;
		}
		if (!rec || (rec->kind == TS_SE_LIT_VAR && (!rec->decl || !rec->decl->ident))) {
			if (e->is_qualified)
				print_qualified_slot(e, sb);
			else
				sb_append(sb, sym_name(e->decl));
			return;
		}
		print_sexpr(rec, sb, PREC_POSTFIX);
		sb_append(sb, arrow ? "->" : ".");
		if (e->is_qualified)
			print_qualified_slot(e, sb);
		else
			sb_append(sb, sym_name(e->decl));
		return;
	}
	case TS_SE_ARRAY_INDEX:
		print_sexpr(e->sub1, sb, PREC_POSTFIX);
		sb_append(sb, "[");
		print_sexpr(e->sub2, sb, PREC_MAX);
		sb_append(sb, "]");
		return;
	case TS_SE_CALL:
		print_sexpr(e->sub1, sb, PREC_POSTFIX);
		sb_append(sb, "(");
		for (unsigned int i = 0; i < e->nr_args; i++) {
			if (i > 0)
				sb_append(sb, ", ");
			print_sexpr(e->args[i], sb, PREC_MAX);
		}
		sb_append(sb, ")");
		return;
	case TS_SE_UNOP: {
		char op[2] = { (char)e->op, '\0' };
		sb_append(sb, op);
		print_sexpr(e->sub1, sb, PREC_UNARY);
		return;
	}
	case TS_SE_BINOP:
		print_sexpr(e->sub1, sb, PREC_BINARY - 1);
		sb_append(sb, " ");
		sb_append(sb, binop_str(e->op));
		sb_append(sb, " ");
		print_sexpr(e->sub2, sb, PREC_BINARY - 1);
		return;
	case TS_SE_CAST:
		print_sexpr(e->sub1, sb, PREC_UNARY);
		return;
	case TS_SE_COND:
		print_sexpr(e->sub1, sb, PREC_OTHER - 1);
		sb_append(sb, " ? ");
		print_sexpr(e->sub2, sb, PREC_OTHER - 1);
		sb_append(sb, " : ");
		print_sexpr(e->sub3, sb, PREC_OTHER - 1);
		return;
	}
}

void ts_cap_to_string(const struct ts_cap_expr *c, char *buf, size_t len)
{
	struct ts_strbuf sb = { .buf = buf, .len = 0, .cap = len };

	if (!len)
		return;
	buf[0] = '\0';
	if (!c || !c->sexpr)
		return;
	if (c->neg)
		sb_append(&sb, "!");
	print_sexpr(c->sexpr, &sb, PREC_MAX);
}

/* ========================================================================
 * SExprBuilder: AST -> Canonical Capability SExpr
 * ======================================================================== */

struct ts_call_ctx {
	struct ts_call_ctx *prev;
	struct symbol *attr_decl;
	struct symbol *attr_owner_fn;
	struct expression *self_expr;
	struct ts_sexpr *self_sexpr;
	struct expression **call_args;
	unsigned int nr_args;
	bool is_call;
	bool is_lock_returned;
};

struct ts_deref_ctx {
	struct ts_deref_ctx *prev;
	unsigned int ctx;
	bool use_var_lookup;
};

static struct symbol *get_sexpr_type(const struct ts_sexpr *e)
{
	if (!e)
		return NULL;
	switch (e->kind) {
	case TS_SE_LIT_VAR:
	case TS_SE_PROJECT:
		return e->decl ? e->decl->ctype.base_type : NULL;
	case TS_SE_CAST:
		return get_sexpr_type(e->sub1);
	case TS_SE_ARRAY_INDEX: {
		struct symbol *t = unwrap_node_type(get_sexpr_type(e->sub1));
		if (!t)
			return NULL;
		if (t->type == SYM_ARRAY || t->type == SYM_PTR)
			return t->ctype.base_type;
		return NULL;
	}
	case TS_SE_CALL:
		return e->call_expr ? e->call_expr->ctype : NULL;
	case TS_SE_COND: {
		struct symbol *t = get_sexpr_type(e->sub2);
		return t ? t : get_sexpr_type(e->sub3);
	}
	default:
		return NULL;
	}
}

static bool sexpr_has_ptr_type(const struct ts_sexpr *e)
{
	if (!e)
		return false;
	if (e->kind == TS_SE_CAST)
		return e->is_obj_to_ptr;
	if (e->kind == TS_SE_BINOP)
		return true;
	struct symbol *t = unwrap_node_type(get_sexpr_type(e));
	return t && t->type == SYM_PTR;
}

static struct ts_sexpr *make_project(struct ts_analyzer *a, struct ts_sexpr *be,
				     struct symbol *field)
{
	if (!be)
		be = sexpr_alloc(a, TS_SE_UNDEFINED);
	struct ts_sexpr *p = sexpr_alloc(a, TS_SE_PROJECT);
	p->sub1 = be;
	p->decl = field;
	p->parent_record = field ? field->ts_parent : NULL;
	p->is_arrow = sexpr_has_ptr_type(be);
	return p;
}

static struct expression *get_declaring_stmt_expr(struct ts_analyzer *a, struct symbol *sym)
{
	bool is_expr = false;
	void *scope;

	if (!a->cfg || !sym || !ts_is_local_var(sym) || ts_is_param_sym(sym))
		return NULL;
	scope = ts_cfg_get_var_scope(a->cfg, ts_canonical_sym(sym), &is_expr);
	while (scope) {
		if (is_expr && ((struct expression *)scope)->type == EXPR_STATEMENT)
			return (struct expression *)scope;
		bool p_is_stmt = false;
		void *p = ts_cfg_get_parent(a->cfg, scope, &p_is_stmt);
		scope = p;
		is_expr = !p_is_stmt;
	}
	return NULL;
}

static struct expression *get_enclosing_stmt_expr(struct ts_analyzer *a, struct expression *se)
{
	bool is_stmt = false;
	void *p;

	if (!a->cfg || !se)
		return NULL;
	p = ts_cfg_get_parent(a->cfg, se, &is_stmt);
	while (p) {
		if (!is_stmt && ((struct expression *)p)->type == EXPR_STATEMENT)
			return (struct expression *)p;
		p = ts_cfg_get_parent(a->cfg, p, &is_stmt);
	}
	return NULL;
}

static void push_ref_stmt_expr(struct ts_analyzer *a, struct expression *se)
{
	if (a->nr_ref_stmt_exprs == a->cap_ref_stmt_exprs) {
		a->cap_ref_stmt_exprs = a->cap_ref_stmt_exprs ? a->cap_ref_stmt_exprs * 2 : 8;
		a->ref_stmt_exprs = ts_xrealloc(a->ref_stmt_exprs,
					    a->cap_ref_stmt_exprs * sizeof(*a->ref_stmt_exprs));
	}
	a->ref_stmt_exprs[a->nr_ref_stmt_exprs++] = se;
}

static void mark_if_stmt_expr_local(struct ts_analyzer *a, struct symbol *sym)
{
	if (a->nr_vars_being_translated == 0)
		return;
	struct expression *se = get_declaring_stmt_expr(a, sym);
	if (se)
		push_ref_stmt_expr(a, se);
}

static struct ts_sexpr *translate_expr(struct ts_analyzer *a, struct expression *e,
				       struct ts_call_ctx *ctx);

static struct expression *active_lookup_local_var(struct ts_analyzer *a, struct symbol *var)
{
	if (!a->use_var_lookup)
		return NULL;
	unsigned int *ctx_p = a->lookup_ctx_ptr ? a->lookup_ctx_ptr : &a->lookup_ctx;
	return ts_vmap_lookup_expr(a, var, ctx_p);
}

static bool vmap_ctx_find(const struct ts_local_var_map *vm, unsigned int root,
			  struct symbol *var, unsigned int *def_id_out);
static unsigned int vmap_ssa_def_id(const struct ts_local_var_map *vm, unsigned int id);

static unsigned int active_lookup_def_id(const struct ts_analyzer *a, struct symbol *canon)
{
	unsigned int did = 0;

	if (!a->use_var_lookup || !canon || a->vmap.nr_ctx_nodes == 0)
		return 0;
	unsigned int ctx_id = a->lookup_ctx_ptr ? *a->lookup_ctx_ptr : a->lookup_ctx;
	if (!vmap_ctx_find(&a->vmap, ctx_id, canon, &did))
		return 0;
	return did;
}

struct ts_sexpr *ts_translate_var_sexpr(struct ts_analyzer *a, struct symbol *var)
{
	struct symbol *canon = ts_canonical_sym(var);

	if (!canon)
		return sexpr_alloc(a, TS_SE_UNDEFINED);

	unsigned int cur_def_id = active_lookup_def_id(a, canon);
	unsigned int ssa_def_id = (ts_is_local_var(canon) && is_ptr_type_sym(canon))
					  ? vmap_ssa_def_id(&a->vmap, cur_def_id)
					  : 0;

	/* Recursion guard for x = f(x) and bounded SSA chain depth */
	if (a->nr_vars_being_translated >= 32) {
		mark_if_stmt_expr_local(a, canon);
		struct ts_sexpr *lp = sexpr_alloc(a, TS_SE_LIT_VAR);
		lp->decl = canon;
		lp->def_id = ssa_def_id;
		return lp;
	}
	for (unsigned int i = 0; i < a->nr_vars_being_translated; i++) {
		if (a->vars_being_translated[i].sym == canon &&
		    a->vars_being_translated[i].def_id == cur_def_id) {
			mark_if_stmt_expr_local(a, canon);
			struct ts_sexpr *lp = sexpr_alloc(a, TS_SE_LIT_VAR);
			lp->decl = canon;
			lp->def_id = ssa_def_id;
			return lp;
		}
	}

	bool is_outermost = (a->nr_vars_being_translated == 0);
	bool saved_use = a->use_var_lookup;
	unsigned int saved_ctx = a->lookup_ctx;
	unsigned int *saved_ctx_ptr = a->lookup_ctx_ptr;

	if (is_outermost) {
		/* Snapshot lookup_ctx so chained alias lookups mutate a local copy */
		if (a->lookup_ctx_ptr) {
			a->lookup_ctx = *a->lookup_ctx_ptr;
			a->lookup_ctx_ptr = NULL;
		}
	}

	if (a->nr_vars_being_translated == a->cap_vars_being_translated) {
		a->cap_vars_being_translated = a->cap_vars_being_translated
						       ? a->cap_vars_being_translated * 2 : 8;
		a->vars_being_translated = ts_xrealloc(a->vars_being_translated,
						   a->cap_vars_being_translated *
							   sizeof(*a->vars_being_translated));
	}
	a->vars_being_translated[a->nr_vars_being_translated].sym = canon;
	a->vars_being_translated[a->nr_vars_being_translated].def_id = cur_def_id;
	a->nr_vars_being_translated++;

	struct ts_sexpr *res = NULL;
	if (ts_is_local_var(canon) && !ts_is_param_sym(canon) && is_ptr_type_sym(canon)) {
		struct expression *def = active_lookup_local_var(a, canon);
		if (def) {
			unsigned int prev_refs = a->nr_ref_stmt_exprs;
			struct ts_sexpr *tr = translate_expr(a, def, NULL);
			bool names_se_local = false;

			if (a->nr_ref_stmt_exprs > prev_refs) {
				struct expression *scope_se = get_declaring_stmt_expr(a, canon);
				for (unsigned int i = prev_refs; i < a->nr_ref_stmt_exprs; i++) {
					struct expression *se = a->ref_stmt_exprs[i];
					bool enclosed = false;
					if (se != NULL) {
						for (struct expression *cur = scope_se; cur;
						     cur = get_enclosing_stmt_expr(a, cur)) {
							if (cur == se) {
								enclosed = true;
								break;
							}
						}
					}
					if (!enclosed) {
						names_se_local = true;
						break;
					}
				}
			}

			if (tr && !sexpr_contains_undefined(tr) && !names_se_local)
				res = tr;
			else
				a->nr_ref_stmt_exprs = prev_refs;
		}
	}

	if (!res) {
		if (a->nr_vars_being_translated > 1)
			mark_if_stmt_expr_local(a, canon);
		res = sexpr_alloc(a, TS_SE_LIT_VAR);
		res->decl = canon;
		res->def_id = ssa_def_id;
	}

	a->nr_vars_being_translated--;
	a->use_var_lookup = saved_use;
	a->lookup_ctx = saved_ctx;
	a->lookup_ctx_ptr = saved_ctx_ptr;
	if (is_outermost)
		a->nr_ref_stmt_exprs = 0;
	return res;
}

static bool fn_belongs_to_decl(struct symbol *param_fn, struct symbol *decl)
{
	if (!param_fn || !decl)
		return false;
	for (struct symbol *d = decl; d; d = sym_has_redecl_chain(d) ? d->same_symbol : NULL) {
		if (!same_tu_pos(decl->pos, d->pos))
			continue;
		if (ts_get_callable_fn(d) == param_fn)
			return true;
		if (d->definition && same_tu_pos(decl->pos, d->definition->pos) &&
		    ts_get_callable_fn(d->definition) == param_fn)
			return true;
	}
	for (struct ts_attr *at = ts_get_decl_attrs(decl); at; at = at->next) {
		if (at->owner_fn == param_fn)
			return true;
	}
	return false;
}

static int find_param_index(struct symbol *param)
{
	struct symbol *fn = param ? param->ts_parent : NULL;
	struct symbol *p;
	int i = 0;

	if (!fn || fn->type != SYM_FN)
		return -1;
	FOR_EACH_PTR(fn->arguments, p) {
		if (p == param)
			return i;
		i++;
	} END_FOR_EACH_PTR(p);
	return -1;
}

static struct symbol *record_of_type(struct symbol *t, bool *is_ptr_out)
{
	t = unwrap_node_type(t);
	if (is_ptr_out)
		*is_ptr_out = false;
	if (!t)
		return NULL;
	if (t->type == SYM_PTR) {
		if (is_ptr_out)
			*is_ptr_out = true;
		t = unwrap_node_type(t->ctype.base_type);
	} else if (t->type == SYM_ARRAY) {
		t = unwrap_node_type(t->ctype.base_type);
	}
	if (t && (t->type == SYM_STRUCT || t->type == SYM_UNION))
		return t;
	return NULL;
}

static bool same_record(struct symbol *r1, struct symbol *r2)
{
	if (!r1 || !r2)
		return false;
	return ts_canonical_sym(r1) == ts_canonical_sym(r2);
}

static bool is_anon_member_of(struct symbol *child, struct symbol *parent)
{
	struct symbol *f;

	if (!child || !parent ||
	    (parent->type != SYM_STRUCT && parent->type != SYM_UNION))
		return false;
	FOR_EACH_PTR(parent->symbol_list, f) {
		if (!f || f->ident)
			continue;
		if (same_record(unwrap_node_type(f), child))
			return true;
	} END_FOR_EACH_PTR(f);
	return false;
}

static struct ts_sexpr *translate_field_owner(struct ts_analyzer *a, struct symbol *owner,
					      struct ts_call_ctx *ctx, bool *found_out)
{
	*found_out = true;
	if (!ctx || !ctx->self_expr) {
		if (ctx && ctx->self_sexpr)
			return ctx->self_sexpr;
		return sexpr_alloc(a, TS_SE_UNDEFINED);
	}

	struct expression *self_arg = ctx->self_expr;
	struct expression *e = self_arg;
	*found_out = false;

	for (int guard = 0; guard < 64 && e; guard++) {
		struct expression *inner = ts_strip_noop_wrappers(e);
		while (inner && inner->type == EXPR_IMPLIED_CAST)
			inner = inner->cast_expression;
		if (!inner)
			break;

		bool is_ptr = false;
		struct symbol *rd = NULL;
		if (inner->ts_is_array_decay && expr_ts_orig_base(inner)) {
			rd = record_of_type(expr_ts_orig_base(inner)->ctype, NULL);
			is_ptr = true;
		} else {
			rd = record_of_type(inner->ctype, &is_ptr);
		}
		if (rd && same_record(rd, owner)) {
			self_arg = e;
			*found_out = true;
			break;
		}
		/* Also handle anonymous enclosing structs/unions transparently */
		if (rd) {
			struct symbol *cur_owner = owner;
			while (cur_owner && !cur_owner->ident && cur_owner->ts_parent &&
			       is_anon_member_of(cur_owner, cur_owner->ts_parent)) {
				cur_owner = cur_owner->ts_parent;
				if (same_record(rd, cur_owner)) {
					self_arg = e;
					*found_out = true;
					break;
				}
			}
			if (*found_out)
				break;
		}

		if (is_ptr) {
			if (inner->ts_is_addrof && expr_ts_orig_base(inner)) {
				e = expr_ts_orig_base(inner);
				continue;
			}
			if (inner->type == EXPR_PREOP && inner->op == '&') {
				e = inner->unop;
				continue;
			}
			if (inner->ts_is_array_decay && expr_ts_orig_base(inner)) {
				e = expr_ts_orig_base(inner);
				continue;
			}
			break;
		}
		if (inner->ts_is_member_deref && expr_ts_orig_base(inner)) {
			e = expr_ts_orig_base(inner);
			continue;
		}
		if (inner->type == EXPR_PREOP && inner->op == '*' && inner->ts_is_subscript) {
			struct expression *sum = inner->unop;
			if (sum && sum->type == EXPR_BINOP && sum->op == '+') {
				e = (sum->left && is_ptr_type_sym(sum->left->ctype))
					? sum->left : sum->right;
				continue;
			}
			break;
		}
		if (inner->type == EXPR_PREOP && inner->op == '*' && !inner->ts_is_lval_deref) {
			e = inner->unop;
			continue;
		}
		break;
	}

	return translate_expr(a, self_arg, ctx->prev);
}

static struct ts_sexpr *translate_sym_ref(struct ts_analyzer *a, struct symbol *sym,
					  struct ts_call_ctx *ctx)
{
	if (!sym)
		return sexpr_alloc(a, TS_SE_UNDEFINED);

	/* Parameter substitution & canonicalization */
	if (ts_is_param_sym(sym)) {
		int idx = find_param_index(sym);
		if (idx >= 0 && ctx && (ctx->is_call || ctx->self_sexpr) &&
		    ((ctx->attr_owner_fn && sym->ts_parent == ctx->attr_owner_fn) ||
		     (ctx->attr_decl && fn_belongs_to_decl(sym->ts_parent, ctx->attr_decl)))) {
			if (ctx->is_call) {
				if (ctx->call_args && (unsigned int)idx < ctx->nr_args)
					return translate_expr(a, ctx->call_args[idx], ctx->prev);
				return sexpr_alloc(a, TS_SE_UNDEFINED);
			}
			if (idx == 0 && ctx->self_sexpr)
				return ctx->self_sexpr;
			return sexpr_alloc(a, TS_SE_UNDEFINED);
		}
		/* Canonicalize to cur_fn's parameter if this belongs to a redecl of cur_fn */
		if (idx >= 0 && a->cur_fn && fn_belongs_to_decl(sym->ts_parent, a->cur_fn)) {
			struct symbol *fn_t = ts_get_callable_fn(a->cur_fn);
			if (fn_t) {
				struct symbol *cur_p = ptr_list_nth(fn_t->arguments, idx);
				if (cur_p)
					sym = cur_p;
			}
		}
	}

	/* Bare field reference inside struct attribute */
	if (is_field_sym(sym)) {
		struct symbol *owner = sym->ts_parent;
		if (ctx && (ctx->self_expr || ctx->self_sexpr)) {
			bool found = false;
			struct ts_sexpr *be = translate_field_owner(a, owner, ctx, &found);
			struct ts_sexpr *p = make_project(a, be, sym);
			p->parent_record = owner;
			p->is_qualified = !found;
			return p;
		}
		/* No self object (e.g. inside struct or unresolved) */
		struct ts_sexpr *lp = sexpr_alloc(a, TS_SE_LIT_VAR);
		lp->decl = ts_canonical_sym(sym);
		return lp;
	}

	if (ts_is_local_var(sym))
		return ts_translate_var_sexpr(a, sym);

	mark_if_stmt_expr_local(a, sym);
	struct ts_sexpr *lp = sexpr_alloc(a, TS_SE_LIT_VAR);
	lp->decl = ts_canonical_sym(sym);
	return lp;
}

static struct ts_cap_expr translate_attr_expr_ctx(struct ts_analyzer *a,
						  struct expression *attr_expr,
						  struct ts_call_ctx *ctx);

#define TS_MAX_LOCK_RETURNED_DEPTH 32
#define TS_MAX_SEXPR_NODES 4096

static const struct string *extract_string_literal(struct expression *e)
{
	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if (e->ts_is_array_decay && expr_ts_orig_base(e)) {
			e = expr_ts_orig_base(e);
			continue;
		}
		break;
	}
	if (!e)
		return NULL;
	if (e->type == EXPR_STRING && e->string)
		return e->string;
	if (e->type == EXPR_SYMBOL && e->symbol && e->symbol->string &&
	    e->symbol->initializer && e->symbol->initializer->type == EXPR_STRING)
		return e->symbol->initializer->string;
	if (e->type == EXPR_PREOP && e->op == '*' && e->ts_is_lval_deref &&
	    e->unop && e->unop->type == EXPR_SYMBOL && e->unop->symbol &&
	    e->unop->symbol->string && e->unop->symbol->initializer &&
	    e->unop->symbol->initializer->type == EXPR_STRING)
		return e->unop->symbol->initializer->string;
	return NULL;
}

static struct ts_sexpr *translate_call_expr(struct ts_analyzer *a, struct expression *call,
					    struct ts_call_ctx *ctx)
{
	/* Handle LOCK_RETURNED on a function or function pointer (var/param/field) */
	struct symbol *callee = ts_get_call_decl(call);
	if (callee) {
		for (struct ts_attr *at = ts_get_decl_attrs(callee); at; at = at->next) {
			if (at->kind == TS_ATTR_LOCK_RETURNED && at->args) {
				struct symbol *canon_callee = ts_canonical_sym(callee);
				if (a->lock_returned_depth >= TS_MAX_LOCK_RETURNED_DEPTH)
					return sexpr_alloc(a, TS_SE_UNDEFINED);
				for (struct ts_call_ctx *c = ctx; c; c = c->prev) {
					if (c->is_lock_returned &&
					    ts_canonical_sym(c->attr_decl) == canon_callee)
						return sexpr_alloc(a, TS_SE_UNDEFINED);
				}

				struct expression *lr_arg = first_expression(at->args);
				unsigned int nr = expression_list_size(call->args);
				struct expression **argv = nr ? ts_xmalloc(nr * sizeof(*argv)) : NULL;
				unsigned int idx = 0;
				struct expression *arg;
				FOR_EACH_PTR(call->args, arg) {
					argv[idx++] = arg;
				} END_FOR_EACH_PTR(arg);

				struct ts_call_ctx lr_ctx = {
					.prev = ctx,
					.attr_decl = callee,
					.attr_owner_fn = at->owner_fn,
					.self_expr = get_fun_ptr_field_base(call, callee),
					.call_args = argv,
					.nr_args = nr,
					.is_call = true,
					.is_lock_returned = true,
				};
				a->lock_returned_depth++;
				struct ts_cap_expr cap = translate_attr_expr_ctx(a, lr_arg, &lr_ctx);
				a->lock_returned_depth--;
				free(argv);
				return cap.sexpr ? cap.sexpr : sexpr_alloc(a, TS_SE_UNDEFINED);
			}
		}
	}

	struct ts_deref_ctx *saved_deref = a->active_deref_ctx;
	a->active_deref_ctx = NULL;
	struct ts_sexpr *fn_se = translate_expr(a, call->fn, ctx);
	if (!fn_se || fn_se->kind == TS_SE_UNDEFINED) {
		a->active_deref_ctx = saved_deref;
		return fn_se ? fn_se : sexpr_alloc(a, TS_SE_UNDEFINED);
	}

	struct ts_sexpr *c = sexpr_alloc(a, TS_SE_CALL);
	c->sub1 = fn_se;
	c->call_expr = call;
	unsigned int nr = expression_list_size(call->args);
	if (nr > 0) {
		c->args = ts_xmalloc(nr * sizeof(*c->args));
		c->nr_args = nr;
		unsigned int i = 0;
		struct expression *arg;
		FOR_EACH_PTR(call->args, arg) {
			c->args[i++] = translate_expr(a, arg, ctx);
		} END_FOR_EACH_PTR(arg);
	}
	a->active_deref_ctx = saved_deref;
	return c;
}

static struct ts_sexpr *translate_expr_inner(struct ts_analyzer *a, struct expression *e,
					     struct ts_call_ctx *ctx);

static struct ts_sexpr *translate_expr(struct ts_analyzer *a, struct expression *e,
				       struct ts_call_ctx *ctx)
{
	if (!e)
		return NULL;
	if (a->translate_depth == 0)
		a->translate_nodes = 0;
	if (a->translate_depth >= 512 || ++a->translate_nodes > TS_MAX_SEXPR_NODES)
		return sexpr_alloc(a, TS_SE_UNDEFINED);
	a->translate_depth++;
	struct ts_sexpr *res = translate_expr_inner(a, e, ctx);
	a->translate_depth--;
	return res;
}

static struct ts_sexpr *translate_addrof_target(struct ts_analyzer *a,
						struct expression *target,
						struct ts_call_ctx *ctx)
{
	struct expression *sub = ts_strip_noop_wrappers(target);

	/* Bare &field inside struct => existential wildcard &Owner::field */
	if (sub && sub->type == EXPR_PREOP && sub->op == '*' &&
	    sub->ts_is_lval_deref && sub->unop && sub->unop->type == EXPR_SYMBOL &&
	    is_field_sym(sub->unop->symbol)) {
		struct symbol *fld = sub->unop->symbol;
		struct symbol *owner = fld->ts_parent;
		while (owner && !owner->ident && owner->ts_parent)
			owner = owner->ts_parent;
		struct ts_sexpr *w = sexpr_alloc(a, TS_SE_WILDCARD);
		struct ts_sexpr *p = sexpr_alloc(a, TS_SE_PROJECT);
		p->sub1 = w;
		p->decl = fld;
		p->parent_record = owner;
		return p;
	}

	/*
	 * Expanding a pointer variable `pp = &p` through `*pp` reads `p` at the
	 * matching dereference site's context, not at `pp`'s definition site or
	 * the outermost use site.
	 */
	struct ts_deref_ctx *d = a->active_deref_ctx;
	if (d) {
		if (!sub)
			return sexpr_alloc(a, TS_SE_UNDEFINED);
		if (sub->type == EXPR_PREOP && sub->op == '*' &&
		    !sub->ts_is_lval_deref && !sub->ts_is_subscript)
			return translate_expr(a, sub->unop, ctx);

		struct symbol *addr_sym = NULL;
		bool saved_use = a->use_var_lookup;
		unsigned int saved_ctx = a->lookup_ctx;
		unsigned int *saved_ptr = a->lookup_ctx_ptr;

		a->active_deref_ctx = d->prev;
		if (d->use_var_lookup && ts_unwrap_direct_lval_sym(sub, &addr_sym) &&
		    ts_is_local_var(addr_sym)) {
			a->use_var_lookup = true;
			a->lookup_ctx = d->ctx;
			a->lookup_ctx_ptr = NULL;
		}
		struct ts_sexpr *res = translate_expr(a, target, ctx);
		a->use_var_lookup = saved_use;
		a->lookup_ctx = saved_ctx;
		a->lookup_ctx_ptr = saved_ptr;
		a->active_deref_ctx = d;
		return res;
	}
	return translate_expr(a, target, ctx);
}

static struct ts_sexpr *translate_expr_inner(struct ts_analyzer *a, struct expression *e,
					     struct ts_call_ctx *ctx)
{
	if (!e)
		return NULL;

	/* Strip parens */
	while (e && e->type == EXPR_PREOP && e->op == '(')
		e = e->unop;
	if (!e)
		return sexpr_alloc(a, TS_SE_UNDEFINED);

	/* String literal (direct, decayed, or undecayed *sym) */
	{
		const struct string *slit = extract_string_literal(e);
		if (slit) {
			struct ts_sexpr *ls = sexpr_alloc(a, TS_SE_LIT_STR);
			ls->str = slit;
			return ls;
		}
	}

	/* Array-to-pointer decay: keep CAST_objToPtr so arr->mu prints as pointer access */
	if (e->ts_is_array_decay && expr_ts_orig_base(e)) {
		struct ts_deref_ctx *saved_deref = a->active_deref_ctx;
		a->active_deref_ctx = NULL;
		struct ts_sexpr *sub = translate_expr(a, expr_ts_orig_base(e), ctx);
		a->active_deref_ctx = saved_deref;
		struct ts_sexpr *cast = sexpr_alloc(a, TS_SE_CAST);
		cast->is_obj_to_ptr = true;
		cast->sub1 = sub;
		return cast;
	}

	/* Function-to-pointer decay: transparent */
	if (e->ts_is_fn_decay && expr_ts_orig_base(e))
		return translate_expr(a, expr_ts_orig_base(e), ctx);

	/* Address-of lowered by evaluate_addressof */
	if (e->ts_is_addrof && expr_ts_orig_base(e))
		return translate_addrof_target(a, expr_ts_orig_base(e), ctx);

	/* Member access (including bitfield slice) */
	if (e->ts_is_member_deref && expr_ts_member_sym(e) && expr_ts_orig_base(e)) {
		struct ts_deref_ctx *saved_deref = a->active_deref_ctx;
		a->active_deref_ctx = NULL;
		struct ts_sexpr *be = translate_expr(a, expr_ts_orig_base(e), ctx);
		a->active_deref_ctx = saved_deref;
		return make_project(a, be, expr_ts_member_sym(e));
	}

	switch (e->type) {
	case EXPR_SYMBOL:
		if (e->symbol)
			return translate_sym_ref(a, e->symbol, ctx);
		return sexpr_alloc(a, TS_SE_UNDEFINED);

	case EXPR_VALUE: {
		struct ts_sexpr *lit = sexpr_alloc(a, TS_SE_LIT_INT);
		struct symbol *ct = e->ctype;
		while (ct && (ct->type == SYM_NODE || ct->type == SYM_ENUM ||
			      ct->type == SYM_RESTRICT || ct->type == SYM_FOULED))
			ct = ct->ctype.base_type;
		bool is_u = (e->ctype && (e->ctype->ctype.modifiers & MOD_UNSIGNED)) ||
			    (ct && (ct->ctype.modifiers & MOD_UNSIGNED));
		int bits = e->ctype ? effective_int_width(e->ctype) : 0;
		if (bits <= 0 && ct)
			bits = effective_int_width(ct);
		if (bits <= 0)
			bits = 64;
		if (bits > 128)
			bits = 128;
		uint64_t lo = (uint64_t)e->value;
		uint64_t hi = (bits > 64)
			      ? ((e->value_neg && !e->value_hi && !is_u)
				 ? ~0ULL : (uint64_t)e->value_hi)
			      : 0ULL;
		lit->ival = ts_int_from_u128(lo, hi, !is_u, (unsigned int)bits);
		return lit;
	}

	case EXPR_STRING: {
		struct ts_sexpr *ls = sexpr_alloc(a, TS_SE_LIT_STR);
		ls->str = e->string;
		return ls;
	}

	case EXPR_PREOP:
		if (e->op == '*' && e->ts_is_lval_deref &&
		    e->unop && e->unop->type == EXPR_SYMBOL && e->unop->symbol)
			return translate_sym_ref(a, e->unop->symbol, ctx);
		if (e->op == '*' && e->ts_is_subscript && e->unop &&
		    e->unop->type == EXPR_BINOP && e->unop->op == '+') {
			struct expression *sum = e->unop;
			struct expression *base = sum->left;
			struct expression *idx = expr_ts_orig_index(sum) ? expr_ts_orig_index(sum) : sum->right;
			if ((!base || (!is_ptr_type_sym(base->ctype) && !is_array_type_sym(base->ctype))) &&
			    sum->right &&
			    (is_ptr_type_sym(sum->right->ctype) || is_array_type_sym(sum->right->ctype))) {
				base = sum->right;
				idx = expr_ts_orig_index(sum) ? expr_ts_orig_index(sum) : sum->left;
			}
			if (!base || !idx)
				return sexpr_alloc(a, TS_SE_UNDEFINED);
			/* Strip implicit array-to-pointer decay on base of a[i] so it prints as a[i] */
			if (base->ts_is_array_decay && expr_ts_orig_base(base))
				base = expr_ts_orig_base(base);
			struct ts_deref_ctx *saved_deref = a->active_deref_ctx;
			struct ts_deref_ctx sub_deref = {
				.prev = saved_deref,
				.ctx = a->lookup_ctx_ptr ? *a->lookup_ctx_ptr : a->lookup_ctx,
				.use_var_lookup = a->use_var_lookup,
			};
			a->active_deref_ctx = is_ptr_type_sym(base->ctype) ? &sub_deref : NULL;
			struct ts_sexpr *s1 = translate_expr(a, base, ctx);
			if (s1 && s1->kind == TS_SE_CAST && s1->is_obj_to_ptr)
				s1 = s1->sub1;
			a->active_deref_ctx = NULL;
			struct ts_sexpr *s2 = translate_expr(a, idx, ctx);
			a->active_deref_ctx = saved_deref;
			if (!s1 || !s2)
				return sexpr_alloc(a, TS_SE_UNDEFINED);
			struct ts_sexpr *ai = sexpr_alloc(a, TS_SE_ARRAY_INDEX);
			ai->sub1 = s1;
			ai->sub2 = s2;
			return ai;
		}
		if (e->op == '&')
			return translate_addrof_target(a, e->unop, ctx);
		if (e->op == '*') {
			struct ts_deref_ctx d = {
				.prev = a->active_deref_ctx,
				.ctx = a->lookup_ctx_ptr ? *a->lookup_ctx_ptr : a->lookup_ctx,
				.use_var_lookup = a->use_var_lookup,
			};
			a->active_deref_ctx = &d;
			struct ts_sexpr *res = translate_expr(a, e->unop, ctx);
			a->active_deref_ctx = d.prev;
			return res;
		}
		if (e->op == '+')
			return translate_expr(a, e->unop, ctx);
		if (e->op == '-' || e->op == '~' || e->op == '!') {
			struct ts_deref_ctx *saved_deref = a->active_deref_ctx;
			a->active_deref_ctx = NULL;
			struct ts_sexpr *u = sexpr_alloc(a, TS_SE_UNOP);
			u->op = e->op;
			u->sub1 = translate_expr(a, e->unop, ctx);
			a->active_deref_ctx = saved_deref;
			return u;
		}
		return sexpr_alloc(a, TS_SE_UNDEFINED);

	case EXPR_POSTOP:
		return sexpr_alloc(a, TS_SE_UNDEFINED);

	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		return translate_expr(a, e->cast_expression, ctx);

	case EXPR_BINOP:
	case EXPR_COMPARE:
	case EXPR_LOGICAL: {
		struct ts_deref_ctx *saved_deref = a->active_deref_ctx;
		if (e->type == EXPR_COMPARE && e->ts_is_bool_cast && e->left) {
			a->active_deref_ctx = NULL;
			struct ts_sexpr *res = translate_expr(a, e->left, ctx);
			a->active_deref_ctx = saved_deref;
			return res;
		}
		if (e->type == EXPR_BINOP && e->op == '/' && expr_ts_orig_base(e)) {
			a->active_deref_ctx = NULL;
			struct ts_sexpr *res = translate_expr(a, expr_ts_orig_base(e), ctx);
			a->active_deref_ctx = saved_deref;
			return res;
		}
		struct expression *lhs = e->left;
		struct expression *rhs = expr_ts_orig_index(e) ? expr_ts_orig_index(e) : e->right;
		int op = e->op;
		bool rev = false;

		if (op == '>') {
			op = '<';
			rev = true;
		} else if (op == SPECIAL_UNSIGNED_GT) {
			op = SPECIAL_UNSIGNED_LT;
			rev = true;
		} else if (op == SPECIAL_GTE) {
			op = SPECIAL_LTE;
			rev = true;
		} else if (op == SPECIAL_UNSIGNED_GTE) {
			op = SPECIAL_UNSIGNED_LTE;
			rev = true;
		}
		bool ptr_arith = (e->type == EXPR_BINOP && (op == '+' || op == '-'));
		bool lhs_ptr = ptr_arith && lhs && is_ptr_type_sym(lhs->ctype);
		bool rhs_ptr = ptr_arith && rhs && is_ptr_type_sym(rhs->ctype);
		struct ts_sexpr *b = sexpr_alloc(a, TS_SE_BINOP);
		b->op = op;
		a->active_deref_ctx = (!rev && lhs_ptr && !rhs_ptr) ? saved_deref : NULL;
		b->sub1 = translate_expr(a, rev ? rhs : lhs, ctx);
		a->active_deref_ctx = (!rev && op == '+' && rhs_ptr && !lhs_ptr) ? saved_deref : NULL;
		b->sub2 = translate_expr(a, rev ? lhs : rhs, ctx);
		a->active_deref_ctx = saved_deref;
		return b;
	}

	case EXPR_COMMA:
		return translate_expr(a, e->right, ctx);

	case EXPR_CONDITIONAL:
	case EXPR_SELECT: {
		struct ts_deref_ctx *saved_deref = a->active_deref_ctx;
		struct ts_sexpr *c = sexpr_alloc(a, TS_SE_COND);
		if (e->cond_true)
			a->active_deref_ctx = NULL;
		c->sub1 = translate_expr(a, e->conditional, ctx);
		a->active_deref_ctx = saved_deref;
		c->sub2 = e->cond_true ? translate_expr(a, e->cond_true, ctx) : c->sub1;
		c->sub3 = translate_expr(a, e->cond_false, ctx);
		return c;
	}

	case EXPR_CALL:
		return translate_call_expr(a, e, ctx);

	case EXPR_STATEMENT: {
		struct statement *cs = e->statement;
		if (cs && cs->type == STMT_COMPOUND && cs->stmts) {
			struct statement *last = last_ptr_list((struct ptr_list *)cs->stmts);
			if (last && last->type == STMT_EXPRESSION && last->expression)
				return translate_expr(a, last->expression, ctx);
		}
		return sexpr_alloc(a, TS_SE_UNDEFINED);
	}

	default:
		return sexpr_alloc(a, TS_SE_UNDEFINED);
	}
}

static struct ts_cap_expr make_cap_from_type(struct ts_sexpr *se, struct expression *attr_expr,
					     struct symbol *type, bool neg)
{
	struct ts_cap_expr res = {
		.sexpr = se,
		.cap_kind = "mutex",
		.neg = neg,
		.reentrant = false,
	};
	struct ts_capability *cap = attr_expr ? ts_get_expr_capability(attr_expr) : NULL;
	if (!cap && type)
		cap = ts_get_pointee_capability(type);
	if (cap) {
		if (cap->name)
			res.cap_kind = cap->name;
		res.reentrant = cap->is_reentrant;
	}
	return res;
}

static struct ts_cap_expr translate_attr_expr_ctx(struct ts_analyzer *a,
						  struct expression *attr_expr,
						  struct ts_call_ctx *ctx)
{
	struct ts_cap_expr empty = { 0 };

	if (!attr_expr)
		return empty;

	while (attr_expr && attr_expr->type == EXPR_PREOP && attr_expr->op == '(')
		attr_expr = attr_expr->unop;
	if (!attr_expr)
		return empty;

	/* Check string literal ("*" universal lock, "" or other string ignored) */
	{
		const struct string *s = extract_string_literal(attr_expr);
		if (s) {
			if (s->length == 2 && s->data[0] == '*') {
				struct ts_cap_expr u = {
					.sexpr = sexpr_alloc(a, TS_SE_UNIVERSAL),
					.cap_kind = "wildcard",
					.neg = false,
					.reentrant = false,
				};
				return u;
			}
			return empty;
		}
	}

	bool neg = false;
	if (attr_expr->type == EXPR_PREOP && attr_expr->op == '!') {
		neg = true;
		attr_expr = attr_expr->unop;
		while (attr_expr && attr_expr->type == EXPR_PREOP && attr_expr->op == '(')
			attr_expr = attr_expr->unop;
	}
	if (!attr_expr)
		return empty;

	/* 1-based integer parameter index in function attributes (e.g. EXCLUSIVE_LOCKS_REQUIRED(1)) */
	if (attr_expr->type == EXPR_VALUE && attr_expr->ts_is_param_idx &&
	    ctx && ctx->attr_decl) {
		struct symbol *fn_t = ts_get_callable_fn(ctx->attr_decl);
		if (fn_t) {
			int nparams = symbol_list_size(fn_t->arguments);
			long long v = (long long)attr_expr->value;
			if (v >= 1 && v <= nparams) {
				unsigned int p_idx = (unsigned int)(v - 1);
				struct symbol *param = ptr_list_nth(fn_t->arguments, (int)p_idx);
				if (ctx->is_call) {
					if (ctx->call_args && p_idx < ctx->nr_args) {
						struct expression *arg = ctx->call_args[p_idx];
						struct ts_sexpr *se = translate_expr(a, arg, ctx->prev);
						if (!se || se->kind == TS_SE_LIT_INT || se->kind == TS_SE_LIT_STR)
							return empty;
						if (se->kind == TS_SE_CAST && se->is_obj_to_ptr)
							se = se->sub1;
						return make_cap_from_type(se, arg, param, neg);
					}
					return make_cap_from_type(sexpr_alloc(a, TS_SE_UNDEFINED),
								  NULL, param, neg);
				}
				if (ctx->self_sexpr) {
					if (p_idx == 0)
						return make_cap_from_type(ctx->self_sexpr, NULL, param, neg);
					return make_cap_from_type(sexpr_alloc(a, TS_SE_UNDEFINED),
								  NULL, param, neg);
				}
				if (param) {
					struct ts_sexpr *se = translate_sym_ref(a, param, ctx);
					return make_cap_from_type(se, NULL, param, neg);
				}
			}
		}
	}

	struct ts_sexpr *se = translate_expr(a, attr_expr, ctx);
	if (!se || se->kind == TS_SE_LIT_INT || se->kind == TS_SE_LIT_STR)
		return empty;
	if (se->kind == TS_SE_CAST && se->is_obj_to_ptr)
		se = se->sub1;

	/* Preserve outer attr_expr type for capability kind & reentrant promotion via cast */
	return make_cap_from_type(se, attr_expr, attr_expr->ctype, neg);
}

struct ts_cap_expr ts_translate_attr_expr_self(struct ts_analyzer *a, struct expression *attr_expr,
					       struct symbol *decl, struct expression *decl_expr,
					       struct ts_sexpr *self_sexpr)
{
	if (!decl_expr && !self_sexpr) {
		struct ts_call_ctx ctx = { .attr_decl = decl };
		return translate_attr_expr_ctx(a, attr_expr, &ctx);
	}

	struct ts_call_ctx ctx = {
		.prev = NULL,
		.attr_decl = decl,
		.self_expr = NULL,
		.self_sexpr = self_sexpr,
		.call_args = NULL,
		.nr_args = 0,
	};
	struct expression **argv = NULL;

	if (decl_expr) {
		if (decl_expr->ts_is_member_deref && expr_ts_orig_base(decl_expr)) {
			ctx.self_expr = expr_ts_orig_base(decl_expr);
		} else if (decl_expr->type == EXPR_CALL) {
			ctx.is_call = true;
			ctx.self_expr = get_fun_ptr_field_base(decl_expr, decl);
			ctx.nr_args = expression_list_size(decl_expr->args);
			if (ctx.nr_args > 0) {
				argv = ts_xmalloc(ctx.nr_args * sizeof(*argv));
				unsigned int i = 0;
				struct expression *arg;
				FOR_EACH_PTR(decl_expr->args, arg) {
					argv[i++] = arg;
				} END_FOR_EACH_PTR(arg);
				ctx.call_args = argv;
			}
		}
	}

	struct ts_cap_expr res;
	if (!attr_expr) {
		if (ctx.self_expr)
			res = translate_attr_expr_ctx(a, ctx.self_expr, NULL);
		else
			res = (struct ts_cap_expr){ 0 };
	} else {
		res = translate_attr_expr_ctx(a, attr_expr, &ctx);
	}
	free(argv);
	return res;
}

struct ts_cap_expr ts_translate_attr_expr(struct ts_analyzer *a, struct expression *attr_expr,
					  struct symbol *decl, struct expression *call_expr)
{
	return ts_translate_attr_expr_self(a, attr_expr, decl, call_expr, NULL);
}

/* ========================================================================
 * LocalVariableMap (SSA-like variable definition tracking via persistent AVL)
 * ======================================================================== */

static unsigned int vmap_node_new(struct ts_local_var_map *vm, struct symbol *var,
				  unsigned int def_id, unsigned int left, unsigned int right)
{
	if (vm->nr_ctx_nodes == vm->cap_ctx_nodes) {
		vm->cap_ctx_nodes = vm->cap_ctx_nodes ? vm->cap_ctx_nodes * 2 : 64;
		vm->ctx_nodes = ts_xrealloc(vm->ctx_nodes,
					    vm->cap_ctx_nodes * sizeof(*vm->ctx_nodes));
	}
	unsigned char hl = vm->ctx_nodes[left].height;
	unsigned char hr = vm->ctx_nodes[right].height;
	unsigned int sz = 1 + vm->ctx_nodes[left].size + vm->ctx_nodes[right].size;
	unsigned int id = vm->nr_ctx_nodes++;
	vm->ctx_nodes[id].var = var;
	vm->ctx_nodes[id].def_id = def_id;
	vm->ctx_nodes[id].left = left;
	vm->ctx_nodes[id].right = right;
	vm->ctx_nodes[id].size = sz;
	vm->ctx_nodes[id].height = (unsigned char)((hl > hr ? hl : hr) + 1);
	return id;
}

static unsigned int vmap_node_balance(struct ts_local_var_map *vm, struct symbol *var,
				      unsigned int def_id, unsigned int left, unsigned int right)
{
	unsigned char hl = vm->ctx_nodes[left].height;
	unsigned char hr = vm->ctx_nodes[right].height;

	if (hl > hr + 1) {
		struct ts_var_node l = vm->ctx_nodes[left];
		if (vm->ctx_nodes[l.left].height >= vm->ctx_nodes[l.right].height) {
			unsigned int nr = vmap_node_new(vm, var, def_id, l.right, right);
			return vmap_node_new(vm, l.var, l.def_id, l.left, nr);
		} else {
			struct ts_var_node lr = vm->ctx_nodes[l.right];
			unsigned int nl = vmap_node_new(vm, l.var, l.def_id, l.left, lr.left);
			unsigned int nr = vmap_node_new(vm, var, def_id, lr.right, right);
			return vmap_node_new(vm, lr.var, lr.def_id, nl, nr);
		}
	}
	if (hr > hl + 1) {
		struct ts_var_node r = vm->ctx_nodes[right];
		if (vm->ctx_nodes[r.right].height >= vm->ctx_nodes[r.left].height) {
			unsigned int nl = vmap_node_new(vm, var, def_id, left, r.left);
			return vmap_node_new(vm, r.var, r.def_id, nl, r.right);
		} else {
			struct ts_var_node rl = vm->ctx_nodes[r.left];
			unsigned int nl = vmap_node_new(vm, var, def_id, left, rl.left);
			unsigned int nr = vmap_node_new(vm, r.var, r.def_id, rl.right, r.right);
			return vmap_node_new(vm, rl.var, rl.def_id, nl, nr);
		}
	}
	return vmap_node_new(vm, var, def_id, left, right);
}

static bool vmap_ctx_find(const struct ts_local_var_map *vm, unsigned int root,
			  struct symbol *var, unsigned int *def_id_out)
{
	uintptr_t target = (uintptr_t)var;
	unsigned int cur = root;

	if (cur >= vm->nr_ctx_nodes)
		return false;
	while (cur) {
		const struct ts_var_node *n = &vm->ctx_nodes[cur];
		uintptr_t k = (uintptr_t)n->var;
		if (k == target) {
			if (def_id_out)
				*def_id_out = n->def_id;
			return true;
		}
		cur = (target < k) ? n->left : n->right;
	}
	return false;
}

static unsigned int vmap_ctx_set_rec(struct ts_local_var_map *vm, unsigned int root,
				     struct symbol *var, unsigned int def_id)
{
	if (!root)
		return vmap_node_new(vm, var, def_id, 0, 0);
	struct ts_var_node n = vm->ctx_nodes[root];
	uintptr_t target = (uintptr_t)var;
	uintptr_t k = (uintptr_t)n.var;
	if (target == k) {
		if (n.def_id == def_id)
			return root;
		return vmap_node_new(vm, var, def_id, n.left, n.right);
	}
	if (target < k) {
		unsigned int nl = vmap_ctx_set_rec(vm, n.left, var, def_id);
		if (nl == n.left)
			return root;
		return vmap_node_balance(vm, n.var, n.def_id, nl, n.right);
	} else {
		unsigned int nr = vmap_ctx_set_rec(vm, n.right, var, def_id);
		if (nr == n.right)
			return root;
		return vmap_node_balance(vm, n.var, n.def_id, n.left, nr);
	}
}

static unsigned int vmap_ctx_set(struct ts_local_var_map *vm, unsigned int ctx_id,
				 struct symbol *var, unsigned int def_id)
{
	var = ts_canonical_sym(var);
	return vmap_ctx_set_rec(vm, ctx_id, var, def_id);
}

static unsigned int vmap_ctx_remove_min(struct ts_local_var_map *vm, unsigned int root,
					struct symbol **min_var, unsigned int *min_def)
{
	struct ts_var_node n = vm->ctx_nodes[root];
	if (!n.left) {
		*min_var = n.var;
		*min_def = n.def_id;
		return n.right;
	}
	unsigned int nl = vmap_ctx_remove_min(vm, n.left, min_var, min_def);
	return vmap_node_balance(vm, n.var, n.def_id, nl, n.right);
}

static unsigned int vmap_ctx_remove_rec(struct ts_local_var_map *vm, unsigned int root,
					struct symbol *var)
{
	if (!root)
		return 0;
	struct ts_var_node n = vm->ctx_nodes[root];
	uintptr_t target = (uintptr_t)var;
	uintptr_t k = (uintptr_t)n.var;
	if (target < k) {
		unsigned int nl = vmap_ctx_remove_rec(vm, n.left, var);
		if (nl == n.left)
			return root;
		return vmap_node_balance(vm, n.var, n.def_id, nl, n.right);
	}
	if (target > k) {
		unsigned int nr = vmap_ctx_remove_rec(vm, n.right, var);
		if (nr == n.right)
			return root;
		return vmap_node_balance(vm, n.var, n.def_id, n.left, nr);
	}
	if (!n.left)
		return n.right;
	if (!n.right)
		return n.left;
	struct symbol *sv = NULL;
	unsigned int sd = 0;
	unsigned int nr = vmap_ctx_remove_min(vm, n.right, &sv, &sd);
	return vmap_node_balance(vm, sv, sd, n.left, nr);
}

static void vmap_ctx_collect_rec(const struct ts_local_var_map *vm, unsigned int root,
				 struct ts_var_entry *out, unsigned int *nr)
{
	if (!root)
		return;
	const struct ts_var_node *n = &vm->ctx_nodes[root];
	vmap_ctx_collect_rec(vm, n->left, out, nr);
	out[*nr].var = n->var;
	out[*nr].def_id = n->def_id;
	(*nr)++;
	vmap_ctx_collect_rec(vm, n->right, out, nr);
}

static struct ts_var_entry *vmap_ctx_collect(const struct ts_local_var_map *vm,
					     unsigned int root, unsigned int *nr_out)
{
	unsigned int sz = root ? vm->ctx_nodes[root].size : 0;
	*nr_out = 0;
	if (!sz)
		return NULL;
	struct ts_var_entry *out = ts_xmalloc(sz * sizeof(*out));
	vmap_ctx_collect_rec(vm, root, out, nr_out);
	return out;
}

static unsigned int vmap_ctx_build_sorted(struct ts_local_var_map *vm,
					  const struct ts_var_entry *entries,
					  unsigned int lo, unsigned int hi)
{
	if (lo >= hi)
		return 0;
	unsigned int mid = lo + (hi - lo) / 2;
	unsigned int left = vmap_ctx_build_sorted(vm, entries, lo, mid);
	unsigned int right = vmap_ctx_build_sorted(vm, entries, mid + 1, hi);
	return vmap_node_new(vm, entries[mid].var, entries[mid].def_id, left, right);
}

static unsigned int vmap_new_def(struct ts_local_var_map *vm, struct symbol *decl,
				 struct expression *exp, unsigned int direct_ref,
				 unsigned int def_ctx)
{
	if (vm->nr_defs == vm->cap_defs) {
		vm->cap_defs = vm->cap_defs ? vm->cap_defs * 2 : 32;
		vm->defs = ts_xrealloc(vm->defs, vm->cap_defs * sizeof(*vm->defs));
	}
	unsigned int id = vm->nr_defs++;
	memset(&vm->defs[id], 0, sizeof(vm->defs[id]));
	vm->defs[id].decl = ts_canonical_sym(decl);
	vm->defs[id].exp = exp;
	vm->defs[id].direct_ref = direct_ref;
	vm->defs[id].def_ctx = def_ctx;
	return id;
}

static unsigned int vmap_canon_def_id(const struct ts_local_var_map *vm, unsigned int id)
{
	while (id > 0 && !vm->defs[id].exp)
		id = vm->defs[id].direct_ref;
	return id;
}

static unsigned int vmap_resolved_def_id(const struct ts_local_var_map *vm, unsigned int id,
					 const unsigned int *def_ref_block,
					 unsigned int cap_def_ref_block,
					 const unsigned int *pending_back_preds)
{
	while (id > 0 && !vm->defs[id].exp) {
		if (vm->defs[id].direct_ref == 0)
			return 0;
		unsigned int blk1 = (id < cap_def_ref_block) ? def_ref_block[id] : 0;
		if (blk1 && pending_back_preds[blk1 - 1] > 0)
			return id;
		id = vm->defs[id].direct_ref;
	}
	return id;
}

static bool vmap_def_reaches(const struct ts_local_var_map *vm,
			     unsigned int from_id, unsigned int target_id)
{
	unsigned int cur = from_id;
	if (!from_id || !target_id)
		return false;
	while (cur > 0 && !vm->defs[cur].exp) {
		if (cur == target_id)
			return true;
		cur = vm->defs[cur].direct_ref;
	}
	return cur == target_id;
}

static bool vmap_is_clobbered(const struct ts_local_var_map *vm, unsigned int id)
{
	for (; id > 0 && !vm->defs[id].exp; id = vm->defs[id].direct_ref) {
		if (vm->defs[id].clobbered)
			return true;
	}
	return false;
}

static unsigned int vmap_ssa_def_id(const struct ts_local_var_map *vm, unsigned int id)
{
	unsigned int steps = 0;

	if (!id || id >= vm->nr_defs)
		return 0;
	while (id > 0 && id < vm->nr_defs && !vm->defs[id].exp &&
	       !vm->defs[id].clobbered && !vm->defs[id].opaque &&
	       vm->defs[id].direct_ref > 0 && steps < vm->nr_defs) {
		id = vm->defs[id].direct_ref;
		steps++;
	}
	if (!id || id >= vm->nr_defs)
		return 0;
	if (!vm->defs[id].exp && !vm->defs[id].clobbered && !vm->defs[id].opaque &&
	    vm->defs[id].direct_ref == 0 && vm->defs[id].nr_phi_refs == 0)
		return 0;
	return id;
}

static unsigned int vmap_add_def(struct ts_local_var_map *vm, struct symbol *var,
				 struct expression *exp, unsigned int ctx_id)
{
	unsigned int did = vmap_new_def(vm, var, exp, 0, ctx_id);
	return vmap_ctx_set(vm, ctx_id, var, did);
}

static unsigned int vmap_update_def(struct ts_local_var_map *vm, struct symbol *var,
				    struct expression *exp, unsigned int ctx_id)
{
	var = ts_canonical_sym(var);
	if (!vmap_ctx_find(vm, ctx_id, var, NULL))
		return ctx_id;
	unsigned int did = vmap_new_def(vm, var, exp, 0, ctx_id);
	return vmap_ctx_set_rec(vm, ctx_id, var, did);
}

static unsigned int vmap_new_opaque_def(struct ts_local_var_map *vm, struct symbol *var,
					unsigned int ctx_id)
{
	unsigned int did = vmap_new_def(vm, var, NULL, 0, ctx_id);
	vm->defs[did].opaque = true;
	return did;
}

static unsigned int vmap_clear_def(struct ts_local_var_map *vm, struct symbol *var,
				   unsigned int ctx_id)
{
	var = ts_canonical_sym(var);
	if (!vmap_ctx_find(vm, ctx_id, var, NULL))
		return ctx_id;
	unsigned int did = vmap_new_opaque_def(vm, var, ctx_id);
	return vmap_ctx_set_rec(vm, ctx_id, var, did);
}

static unsigned int vmap_clear_defs_batch(struct ts_local_var_map *vm,
					  struct symbol *const *vars,
					  unsigned int nr_vars,
					  unsigned int ctx_id)
{
	unsigned int res = ctx_id;

	for (unsigned int i = 0; i < nr_vars; i++) {
		struct symbol *var = ts_canonical_sym(vars[i]);
		if (!vmap_ctx_find(vm, res, var, NULL))
			continue;
		unsigned int did = vmap_new_opaque_def(vm, var, res);
		res = vmap_ctx_set_rec(vm, res, var, did);
	}
	return res;
}

static unsigned int vmap_clobber_escaped(struct ts_local_var_map *vm, unsigned int ctx_id,
					 const uint64_t *active_esc)
{
	unsigned int res = ctx_id;

	for (unsigned int i = 0; i < vm->nr_escaped; i++) {
		if (active_esc && !(active_esc[i / 64] & (1ULL << (i & 63))))
			continue;
		struct symbol *var = ts_canonical_sym(vm->escaped_vars[i]);
		unsigned int cur_id = 0;
		if (!vmap_ctx_find(vm, res, var, &cur_id))
			continue;
		unsigned int did = vmap_new_def(vm, var, NULL, cur_id, res);
		vm->defs[did].clobbered = true;
		res = vmap_ctx_set_rec(vm, res, var, did);
	}
	return res;
}

static void def_push_phi_ref(struct ts_var_def *d, unsigned int ref)
{
	if (!ref)
		return;
	for (unsigned int i = 0; i < d->nr_phi_refs; i++) {
		if (d->phi_refs[i] == ref)
			return;
	}
	if (d->nr_phi_refs == d->cap_phi_refs) {
		d->cap_phi_refs = d->cap_phi_refs ? d->cap_phi_refs * 2 : 4;
		d->phi_refs = ts_xrealloc(d->phi_refs, d->cap_phi_refs * sizeof(*d->phi_refs));
	}
	d->phi_refs[d->nr_phi_refs++] = ref;
}

static unsigned int vmap_add_phi(struct ts_local_var_map *vm, struct symbol *var,
				 const unsigned int *refs, unsigned int nr_refs,
				 unsigned int ctx_id)
{
	var = ts_canonical_sym(var);
	if (!vmap_ctx_find(vm, ctx_id, var, NULL))
		return ctx_id;
	unsigned int did = vmap_new_def(vm, var, NULL, 0, ctx_id);
	for (unsigned int i = 0; i < nr_refs; i++)
		def_push_phi_ref(&vm->defs[did], refs[i]);
	if (vm->defs[did].nr_phi_refs == 0)
		vm->defs[did].opaque = true;
	return vmap_ctx_set_rec(vm, ctx_id, var, did);
}

static void vmap_save_update(struct ts_local_var_map *vm, const void *node, unsigned int ctx_id)
{
	if (vm->nr_updates == vm->cap_updates) {
		vm->cap_updates = vm->cap_updates ? vm->cap_updates * 2 : 32;
		vm->updates = ts_xrealloc(vm->updates, vm->cap_updates * sizeof(*vm->updates));
	}
	vm->updates[vm->nr_updates].stmt_or_expr = node;
	vm->updates[vm->nr_updates].next_ctx = ctx_id;
	vm->nr_updates++;
}

static unsigned int vmap_intersect_ctxs(struct ts_local_var_map *vm,
					unsigned int c1_id, unsigned int c2_id,
					const unsigned int *def_ref_block,
					unsigned int cap_def_ref_block,
					const unsigned int *pending_back_preds)
{
	if (c1_id == c2_id)
		return c1_id;
	if (!c1_id || !c2_id)
		return 0;

	unsigned int n1 = 0, n2 = 0;
	struct ts_var_entry *e1 = vmap_ctx_collect(vm, c1_id, &n1);
	struct ts_var_entry *e2 = vmap_ctx_collect(vm, c2_id, &n2);
	struct ts_var_entry *out = ts_xmalloc(n1 * sizeof(*out));
	unsigned int nr_diffs = 0;
	unsigned int w = 0;
	unsigned int j = 0;

	for (unsigned int i = 0; i < n1; i++) {
		struct symbol *var = e1[i].var;
		unsigned int id1 = e1[i].def_id;
		uintptr_t k1 = (uintptr_t)var;
		while (j < n2 && (uintptr_t)e2[j].var < k1)
			j++;
		if (j >= n2 || e2[j].var != var) {
			nr_diffs++;
			continue;
		}
		unsigned int id2 = e2[j].def_id;
		j++;
		unsigned int new_id = id1;
		if (id1 != id2) {
			bool clob1 = vmap_is_clobbered(vm, id1);
			bool clob2 = vmap_is_clobbered(vm, id2);
			unsigned int r1 = 0, r2 = 0;

			/* Not needed (and a walk of both chains) when both are clobbered. */
			if (!(clob1 && clob2)) {
				r1 = vmap_resolved_def_id(vm, id1, def_ref_block,
							  cap_def_ref_block,
							  pending_back_preds);
				r2 = vmap_resolved_def_id(vm, id2, def_ref_block,
							  cap_def_ref_block,
							  pending_back_preds);
			}
			if (vmap_def_reaches(vm, id1, id2) && !(clob2 && !clob1)) {
				new_id = id1;
			} else if (vmap_def_reaches(vm, id2, id1) && !(clob1 && !clob2)) {
				new_id = id2;
			} else if (r1 != 0 && r1 == r2 && !(clob1 && clob2)) {
				new_id = clob1 ? id1 : (clob2 ? id2 : r1);
			} else if (r1 != 0 && r2 != 0 && vmap_def_reaches(vm, r2, r1) &&
				   !clob1) {
				new_id = clob2 ? id2 : r2;
			} else if (r1 != 0 && r2 != 0 && vmap_def_reaches(vm, r1, r2) &&
				   !clob2) {
				new_id = clob1 ? id1 : r1;
			} else {
				unsigned int did = vmap_new_def(vm, var, NULL, 0, c1_id);
				def_push_phi_ref(&vm->defs[did], id1);
				def_push_phi_ref(&vm->defs[did], id2);
				if (clob1 && clob2)
					vm->defs[did].clobbered = true;
				if (vm->defs[did].nr_phi_refs == 0)
					vm->defs[did].opaque = true;
				new_id = did;
			}
		}
		if (new_id != id1)
			nr_diffs++;
		out[w].var = var;
		out[w].def_id = new_id;
		w++;
	}

	unsigned int res = c1_id;
	if (nr_diffs > 0) {
		if (w == 0) {
			res = 0;
		} else if (nr_diffs < n1 / 4) {
			unsigned int oi = 0;
			for (unsigned int i = 0; i < n1; i++) {
				if (oi < w && out[oi].var == e1[i].var) {
					if (out[oi].def_id != e1[i].def_id)
						res = vmap_ctx_set_rec(vm, res, out[oi].var,
								       out[oi].def_id);
					oi++;
				} else {
					res = vmap_ctx_remove_rec(vm, res, e1[i].var);
				}
			}
		} else {
			res = vmap_ctx_build_sorted(vm, out, 0, w);
		}
	}

	free(out);
	free(e2);
	free(e1);
	return res;
}

static unsigned int vmap_create_ref_ctx(struct ts_local_var_map *vm, unsigned int c_id,
					unsigned int block_id,
					unsigned int **def_ref_block,
					unsigned int *cap_def_ref_block)
{
	if (!c_id)
		return 0;

	unsigned int n = 0;
	struct ts_var_entry *entries = vmap_ctx_collect(vm, c_id, &n);
	if (n == 0) {
		free(entries);
		return 0;
	}

	for (unsigned int i = 0; i < n; i++) {
		struct symbol *var = entries[i].var;
		unsigned int id = entries[i].def_id;
		unsigned int did = vmap_new_def(vm, var, NULL, id, 0);
		if (did >= *cap_def_ref_block) {
			unsigned int old_cap = *cap_def_ref_block;
			unsigned int new_cap = old_cap ? old_cap * 2 : 64;
			while (new_cap <= did)
				new_cap *= 2;
			*def_ref_block = ts_xrealloc(*def_ref_block,
						     new_cap * sizeof(**def_ref_block));
			memset(*def_ref_block + old_cap, 0,
			       (new_cap - old_cap) * sizeof(**def_ref_block));
			*cap_def_ref_block = new_cap;
		}
		(*def_ref_block)[did] = block_id + 1;
		entries[i].def_id = did;
	}
	unsigned int res = vmap_ctx_build_sorted(vm, entries, 0, n);
	free(entries);
	return res;
}

static bool vmap_intersect_back_edge(struct ts_local_var_map *vm,
				     unsigned int c1_id, unsigned int c2_id)
{
	if (!c1_id || c1_id == c2_id)
		return false;

	unsigned int n1 = 0, n2 = 0;
	struct ts_var_entry *e1 = vmap_ctx_collect(vm, c1_id, &n1);
	struct ts_var_entry *e2 = vmap_ctx_collect(vm, c2_id, &n2);
	bool changed = false;
	unsigned int j = 0;

	for (unsigned int i = 0; i < n1; i++) {
		struct symbol *var = e1[i].var;
		unsigned int id1 = e1[i].def_id;
		struct ts_var_def *d1 = &vm->defs[id1];
		uintptr_t k1 = (uintptr_t)var;
		while (j < n2 && (uintptr_t)e2[j].var < k1)
			j++;
		if (j >= n2 || e2[j].var != var) {
			if (d1->direct_ref != 0 || !d1->opaque) {
				d1->direct_ref = 0;
				d1->opaque = true;
				changed = true;
			}
			continue;
		}
		unsigned int id2 = e2[j].def_id;
		j++;
		if (id2 == id1)
			continue;
		if (vmap_def_reaches(vm, id2, id1)) {
			if (!d1->clobbered && vmap_is_clobbered(vm, id2)) {
				d1->clobbered = true;
				changed = true;
			}
			continue;
		}
		unsigned int can1 = vmap_canon_def_id(vm, id1);
		unsigned int can2 = vmap_canon_def_id(vm, id2);
		if (d1->direct_ref != id2 && (can1 == 0 || can1 != can2)) {
			unsigned int prev_nr = d1->nr_phi_refs;
			def_push_phi_ref(d1, d1->direct_ref);
			def_push_phi_ref(d1, id2);
			if (d1->direct_ref != 0 || d1->nr_phi_refs != prev_nr)
				changed = true;
			d1->direct_ref = 0;
		} else if (!d1->clobbered && vmap_is_clobbered(vm, id2)) {
			d1->clobbered = true;
			changed = true;
		}
	}
	free(e2);
	free(e1);
	return changed;
}

static void vmap_init(struct ts_local_var_map *vm, unsigned int nr_blocks)
{
	memset(vm, 0, sizeof(*vm));
	/* Node 0 = empty context sentinel; def 0 = undefined/phi placeholder */
	vm->cap_ctx_nodes = 64;
	vm->ctx_nodes = ts_xcalloc(vm->cap_ctx_nodes, sizeof(*vm->ctx_nodes));
	vm->nr_ctx_nodes = 1;
	vmap_new_def(vm, NULL, NULL, 0, 0);
	vm->block_entry_ctx = ts_xcalloc(nr_blocks, sizeof(*vm->block_entry_ctx));
	vm->block_exit_ctx = ts_xcalloc(nr_blocks, sizeof(*vm->block_exit_ctx));
	vm->block_entry_upd = ts_xcalloc(nr_blocks, sizeof(*vm->block_entry_upd));
}

static void vmap_free(struct ts_local_var_map *vm, unsigned int nr_blocks)
{
	for (unsigned int i = 0; i < vm->nr_defs; i++)
		free(vm->defs[i].phi_refs);
	free(vm->defs);
	free(vm->ctx_nodes);
	free(vm->updates);
	free(vm->block_entry_ctx);
	free(vm->block_exit_ctx);
	free(vm->block_entry_upd);
	if (vm->block_mod_vars) {
		for (unsigned int i = 0; i < nr_blocks; i++)
			free_ptr_list(&vm->block_mod_vars[i]);
		free(vm->block_mod_vars);
	}
	free(vm->escaped_vars);
	memset(vm, 0, sizeof(*vm));
}

bool ts_vmap_is_escaped(const struct ts_analyzer *a, struct symbol *var)
{
	var = ts_canonical_sym(var);
	for (unsigned int i = 0; i < a->vmap.nr_escaped; i++) {
		if (a->vmap.escaped_vars[i] == var)
			return true;
	}
	return false;
}

static bool vmap_has_trackable_value(struct symbol *var)
{
	if (!var || !ts_is_local_var(var))
		return false;
	if (var->ctype.modifiers & MOD_VOLATILE)
		return false;
	return true;
}

struct expression *ts_vmap_lookup_expr(const struct ts_analyzer *a, struct symbol *var,
				       unsigned int *ctx_inout)
{
	unsigned int did = 0;

	if (!var || !ctx_inout || ts_is_param_sym(var))
		return NULL;
	var = ts_canonical_sym(var);
	if (!vmap_ctx_find(&a->vmap, *ctx_inout, var, &did))
		return NULL;
	if (vmap_is_clobbered(&a->vmap, did))
		return NULL;
	while (did > 0) {
		if (a->vmap.defs[did].exp) {
			*ctx_inout = a->vmap.defs[did].def_ctx;
			return a->vmap.defs[did].exp;
		}
		did = a->vmap.defs[did].direct_ref;
	}
	return NULL;
}

struct expression *ts_vmap_lookup_value_expr(const struct ts_analyzer *a, struct symbol *var,
					     unsigned int *ctx_inout)
{
	unsigned int did = 0;

	if (!var || !ctx_inout || *ctx_inout == 0 || !vmap_has_trackable_value(var))
		return NULL;
	var = ts_canonical_sym(var);
	if (!vmap_ctx_find(&a->vmap, *ctx_inout, var, &did))
		return NULL;
	if (vmap_is_clobbered(&a->vmap, did))
		return NULL;
	while (did > 0) {
		if (a->vmap.defs[did].exp) {
			*ctx_inout = a->vmap.defs[did].def_ctx;
			return a->vmap.defs[did].exp;
		}
		did = a->vmap.defs[did].direct_ref;
	}
	return NULL;
}

unsigned int ts_vmap_lookup_def_id(const struct ts_analyzer *a, struct symbol *var,
				   unsigned int ctx_id)
{
	unsigned int did = 0;

	if (!var || ctx_id == 0)
		return 0;
	var = ts_canonical_sym(var);
	if (!vmap_ctx_find(&a->vmap, ctx_id, var, &did))
		return 0;
	return did;
}

unsigned int ts_vmap_clear_def_if_set(struct ts_analyzer *a, struct symbol *var,
				      unsigned int ctx_id)
{
	unsigned int did = 0;

	var = ts_canonical_sym(var);
	if (vmap_ctx_find(&a->vmap, ctx_id, var, &did) && did != 0) {
		unsigned int odid = vmap_new_opaque_def(&a->vmap, var, ctx_id);
		return vmap_ctx_set_rec(&a->vmap, ctx_id, var, odid);
	}
	return ctx_id;
}

static bool is_block_elem_ptr(const struct ts_cfg_block *bb, const void *p)
{
	if (!bb || !bb->elems || !bb->nr_elems || !p)
		return false;
	uintptr_t addr = (uintptr_t)p;
	uintptr_t lo = (uintptr_t)bb->elems;
	uintptr_t hi = (uintptr_t)(bb->elems + bb->nr_elems);
	return addr >= lo && addr < hi;
}

unsigned int ts_vmap_next_ctx(const struct ts_analyzer *a, unsigned int block_id,
			      unsigned int *upd_idx, const void *node, unsigned int cur_ctx)
{
	if (!upd_idx || !node)
		return cur_ctx;
	unsigned int next = *upd_idx + 1;
	if (next < a->vmap.nr_updates && a->vmap.updates[next].stmt_or_expr == node) {
		*upd_idx = next;
		return a->vmap.updates[next].next_ctx;
	}
	if (a->cfg && block_id < a->cfg->nr_blocks) {
		const struct ts_cfg_block *bb = a->cfg->blocks[block_id];
		unsigned int s = next;
		while (s < a->vmap.nr_updates &&
		       is_block_elem_ptr(bb, a->vmap.updates[s].stmt_or_expr))
			s++;
		if (s > next && s < a->vmap.nr_updates &&
		    a->vmap.updates[s].stmt_or_expr == node) {
			*upd_idx = s;
			return a->vmap.updates[s].next_ctx;
		}
	}
	return cur_ctx;
}

void ts_vmap_collect_defs(const struct ts_analyzer *a, struct symbol *var, unsigned int ctx_id,
			  struct expression ***exprs_out, unsigned int **ctxs_out,
			  unsigned int *nr_out)
{
	*exprs_out = NULL;
	*ctxs_out = NULL;
	*nr_out = 0;

	var = ts_canonical_sym(var);
	unsigned int start = 0;
	if (!var || !vmap_ctx_find(&a->vmap, ctx_id, var, &start))
		return;
	if (!start || start >= a->vmap.nr_defs)
		return;

	/* Fast path: follow single direct_ref chain without O(nr_defs) scratch allocs */
	{
		unsigned int cur = start;
		unsigned int steps = 0;
		while (cur && cur < a->vmap.nr_defs && steps < a->vmap.nr_defs) {
			const struct ts_var_def *d = &a->vmap.defs[cur];
			if (d->clobbered)
				return;
			if (d->exp) {
				*exprs_out = ts_xmalloc(sizeof(**exprs_out));
				*ctxs_out = ts_xmalloc(sizeof(**ctxs_out));
				(*exprs_out)[0] = d->exp;
				(*ctxs_out)[0] = d->def_ctx;
				*nr_out = 1;
				return;
			}
			if (d->nr_phi_refs > 0) {
				start = cur;
				break;
			}
			if (!d->direct_ref)
				return;
			cur = d->direct_ref;
			steps++;
		}
		if (!cur || cur >= a->vmap.nr_defs || steps >= a->vmap.nr_defs)
			return;
	}

	bool *visited = ts_xcalloc(a->vmap.nr_defs, sizeof(bool));
	unsigned int *work = ts_xmalloc(a->vmap.nr_defs * sizeof(*work));
	unsigned int sp = 0;
	visited[start] = true;
	work[sp++] = start;

	unsigned int cap = 0;
	while (sp > 0) {
		unsigned int id = work[--sp];
		const struct ts_var_def *d = &a->vmap.defs[id];
		if (d->clobbered)
			continue;
		if (d->exp) {
			bool dup = false;
			for (unsigned int i = 0; i < *nr_out; i++) {
				if ((*exprs_out)[i] == d->exp && (*ctxs_out)[i] == d->def_ctx) {
					dup = true;
					break;
				}
			}
			if (!dup) {
				if (*nr_out == cap) {
					cap = cap ? cap * 2 : 4;
					*exprs_out = ts_xrealloc(*exprs_out, cap * sizeof(**exprs_out));
					*ctxs_out = ts_xrealloc(*ctxs_out, cap * sizeof(**ctxs_out));
				}
				(*exprs_out)[*nr_out] = d->exp;
				(*ctxs_out)[*nr_out] = d->def_ctx;
				(*nr_out)++;
			}
			continue;
		}
		if (d->direct_ref && d->direct_ref < a->vmap.nr_defs && !visited[d->direct_ref]) {
			visited[d->direct_ref] = true;
			work[sp++] = d->direct_ref;
		}
		for (unsigned int i = 0; i < d->nr_phi_refs; i++) {
			unsigned int ref = d->phi_refs[i];
			if (ref && ref < a->vmap.nr_defs && !visited[ref]) {
				visited[ref] = true;
				work[sp++] = ref;
			}
		}
	}

	free(work);
	free(visited);
}

struct ts_inv_visit {
	struct symbol *sym;
	unsigned int def_id;
};

static void inv_add_sym_uniq(struct symbol ***out, unsigned int *nr_out, struct symbol *sym)
{
	sym = ts_canonical_sym(sym);
	if (!sym)
		return;
	for (unsigned int i = 0; i < *nr_out; i++) {
		if ((*out)[i] == sym)
			return;
	}
	*out = ts_pow2_grow_buf(*out, *nr_out, sizeof(**out));
	(*out)[(*nr_out)++] = sym;
}

static bool inv_mark_visited(struct ts_inv_visit **vis, unsigned int *nr_vis,
			     struct symbol *sym, unsigned int def_id)
{
	for (unsigned int i = 0; i < *nr_vis; i++) {
		if ((*vis)[i].sym == sym && (*vis)[i].def_id == def_id)
			return false;
	}
	*vis = ts_pow2_grow_buf(*vis, *nr_vis, sizeof(**vis));
	(*vis)[*nr_vis].sym = sym;
	(*vis)[*nr_vis].def_id = def_id;
	(*nr_vis)++;
	return true;
}

static void collect_inv_ptr_targets(struct ts_analyzer *a, struct expression *e,
				    unsigned int ctx, struct ts_inv_visit **vis,
				    unsigned int *nr_vis, unsigned int depth,
				    unsigned int *steps, struct symbol ***out,
				    unsigned int *nr_out)
{
	if (!e || depth > 64 || ++(*steps) > 512)
		return;

	while (e) {
		e = ts_strip_noop_wrappers(e);
		if (!e)
			return;
		if ((e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
		     e->type == EXPR_IMPLIED_CAST) && e->cast_expression) {
			e = e->cast_expression;
			continue;
		}
		if (e->type == EXPR_COMMA) {
			e = e->right;
			continue;
		}
		if (e->type == EXPR_ASSIGNMENT) {
			if (e->op == '=')
				e = e->right;
			else if (e->op == SPECIAL_ADD_ASSIGN || e->op == SPECIAL_SUB_ASSIGN)
				e = e->left;
			else
				return;
			continue;
		}
		if (e->type == EXPR_PREOP && e->op == '+') {
			e = e->unop;
			continue;
		}
		if ((e->type == EXPR_PREOP || e->type == EXPR_POSTOP) &&
		    (e->op == SPECIAL_INCREMENT || e->op == SPECIAL_DECREMENT)) {
			e = e->unop;
			continue;
		}
		if (e->type == EXPR_STATEMENT) {
			struct statement *cs = e->statement;
			if (cs && cs->type == STMT_COMPOUND && cs->stmts) {
				struct statement *last = last_ptr_list((struct ptr_list *)cs->stmts);
				if (last && last->type == STMT_EXPRESSION && last->expression) {
					e = last->expression;
					continue;
				}
			}
			return;
		}
		break;
	}

	if (!e)
		return;
	if (e->type == EXPR_CONDITIONAL || e->type == EXPR_SELECT) {
		collect_inv_ptr_targets(a, e->cond_true ? e->cond_true : e->conditional,
					ctx, vis, nr_vis, depth + 1, steps, out, nr_out);
		collect_inv_ptr_targets(a, e->cond_false, ctx, vis, nr_vis,
					depth + 1, steps, out, nr_out);
		return;
	}

	if (e->type == EXPR_BINOP && (e->op == '+' || e->op == '-')) {
		bool lhs_ptr = e->left && is_ptr_type_sym(e->left->ctype);
		bool rhs_ptr = e->right && is_ptr_type_sym(e->right->ctype);
		if (lhs_ptr && !rhs_ptr)
			collect_inv_ptr_targets(a, e->left, ctx, vis, nr_vis,
						depth + 1, steps, out, nr_out);
		else if (e->op == '+' && rhs_ptr && !lhs_ptr)
			collect_inv_ptr_targets(a, e->right, ctx, vis, nr_vis,
						depth + 1, steps, out, nr_out);
		return;
	}

	if ((e->ts_is_addrof && expr_ts_orig_base(e)) ||
	    (e->type == EXPR_PREOP && e->op == '&')) {
		struct expression *target = e->ts_is_addrof ? expr_ts_orig_base(e) : e->unop;
		struct expression *ut = ts_strip_noop_wrappers(target);
		if (ut && ut->type == EXPR_PREOP && ut->op == '*' && !ut->ts_is_lval_deref) {
			collect_inv_ptr_targets(a, ut->unop, ctx, vis, nr_vis,
						depth + 1, steps, out, nr_out);
			return;
		}
		struct symbol **av = NULL;
		unsigned int nav = 0;

		ts_collect_mod_lval_vars(target, &av, &nav);
		for (unsigned int i = 0; i < nav; i++)
			inv_add_sym_uniq(out, nr_out, av[i]);
		free(av);
		return;
	}

	if (!a)
		return;

	if (e->type == EXPR_PREOP && e->op == '*' && !e->ts_is_lval_deref) {
		struct ts_inv_visit *mid_vis = NULL;
		unsigned int nr_mid_vis = 0;
		struct symbol **mid = NULL;
		unsigned int nmid = 0;

		collect_inv_ptr_targets(a, e->unop, ctx, &mid_vis, &nr_mid_vis,
					depth + 1, steps, &mid, &nmid);
		free(mid_vis);
		for (unsigned int mi = 0; mi < nmid; mi++) {
			struct symbol *msym = ts_canonical_sym(mid[mi]);
			if (!msym || !ts_is_local_var(msym) || ts_is_param_sym(msym) ||
			    !is_ptr_type_sym(msym))
				continue;
			unsigned int did = ts_vmap_lookup_def_id(a, msym, ctx);
			if (!did || !inv_mark_visited(vis, nr_vis, msym, did))
				continue;
			struct expression **vexprs = NULL;
			unsigned int *vctxs = NULL;
			unsigned int nv = 0;
			ts_vmap_collect_defs(a, msym, ctx, &vexprs, &vctxs, &nv);
			for (unsigned int vi = 0; vi < nv; vi++)
				collect_inv_ptr_targets(a, vexprs[vi], vctxs[vi],
							vis, nr_vis, depth + 1, steps,
							out, nr_out);
			free(vexprs);
			free(vctxs);
		}
		free(mid);
		return;
	}

	struct symbol *sym = NULL;
	if (ts_unwrap_direct_lval_sym(e, &sym)) {
		sym = ts_canonical_sym(sym);
		if (!sym || !ts_is_local_var(sym) || ts_is_param_sym(sym) ||
		    !is_ptr_type_sym(sym))
			return;
		unsigned int did = ts_vmap_lookup_def_id(a, sym, ctx);
		if (!did || !inv_mark_visited(vis, nr_vis, sym, did))
			return;
		struct expression **vexprs = NULL;
		unsigned int *vctxs = NULL;
		unsigned int nv = 0;
		ts_vmap_collect_defs(a, sym, ctx, &vexprs, &vctxs, &nv);
		for (unsigned int vi = 0; vi < nv; vi++)
			collect_inv_ptr_targets(a, vexprs[vi], vctxs[vi], vis, nr_vis,
						depth + 1, steps, out, nr_out);
		free(vexprs);
		free(vctxs);
	}
}

/* Helper: collect variables invalidated by call arguments (non-const &var or alias to &var) */
static void collect_invalidated_call_args(struct ts_analyzer *a, unsigned int ctx,
					  struct expression *call,
					  struct symbol ***out, unsigned int *nr_out)
{
	struct symbol *callee = ts_get_direct_callee(call);
	struct symbol *fn_t = NULL;

	if (callee) {
		fn_t = ts_get_callable_fn(callee);
	} else if (call->fn && call->fn->ctype) {
		fn_t = ts_get_callable_fn(call->fn->ctype);
	}

	struct ts_inv_visit *vis = NULL;
	unsigned int nr_vis = 0;
	unsigned int steps = 0;
	unsigned int idx = 0;
	struct expression *arg;
	FOR_EACH_PTR(call->args, arg) {
		struct symbol *param = (fn_t && idx < (unsigned int)symbol_list_size(fn_t->arguments))
					       ? ptr_list_nth(fn_t->arguments, (int)idx)
					       : NULL;
		bool safe_const = param && is_ptr_type_sym(param) &&
				  is_const_pointee_sym(param);
		if (!safe_const)
			collect_inv_ptr_targets(a, arg, ctx, &vis, &nr_vis, 0, &steps,
						out, nr_out);
		idx++;
	} END_FOR_EACH_PTR(arg);
	free(vis);
}

static bool is_local_object_lval(struct expression *e)
{
	for (int guard = 0; guard < 32 && e; guard++) {
		e = ts_strip_noop_wrappers(e);
		if (!e)
			return false;
		if (e->ts_is_member_deref && !e->ts_is_arrow && expr_ts_orig_base(e)) {
			e = expr_ts_orig_base(e);
			continue;
		}
		if (e->type == EXPR_PREOP && e->op == '*' && e->ts_is_subscript &&
		    e->unop && e->unop->type == EXPR_BINOP && e->unop->op == '+') {
			struct expression *base = e->unop->left;
			if (base && base->ts_is_array_decay && expr_ts_orig_base(base)) {
				e = expr_ts_orig_base(base);
				continue;
			}
			return false;
		}
		if (e->type == EXPR_SLICE && !e->ts_is_member_deref && e->base) {
			e = e->base;
			continue;
		}
		break;
	}
	struct symbol *sym = NULL;
	if (!ts_unwrap_direct_lval_sym(e, &sym))
		return false;
	return sym != NULL;
}

static bool callee_is_cap_op(const struct symbol *callee)
{
	if (!callee)
		return false;
	for (const struct ts_attr *at = ts_get_decl_attrs((struct symbol *)callee);
	     at; at = at->next) {
		switch (at->kind) {
		case TS_ATTR_ACQUIRE_CAPABILITY:
		case TS_ATTR_ACQUIRE_SHARED_CAPABILITY:
		case TS_ATTR_RELEASE_CAPABILITY:
		case TS_ATTR_RELEASE_SHARED_CAPABILITY:
		case TS_ATTR_RELEASE_GENERIC_CAPABILITY:
		case TS_ATTR_ASSERT_CAPABILITY:
		case TS_ATTR_ASSERT_SHARED_CAPABILITY:
		case TS_ATTR_TRY_ACQUIRE_CAPABILITY:
		case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY:
		case TS_ATTR_TRY_ACQUIRE_CAPABILITY_RANGE:
		case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE:
			return true;
		default:
			break;
		}
	}
	return false;
}

static bool elem_may_modify_through_alias(const struct ts_cfg_elem *el)
{
	if (el->kind == TS_ELEM_CLEANUP)
		return true;
	if (el->kind == TS_ELEM_STMT)
		return el->stmt && el->stmt->type == STMT_ASM;
	if (el->kind == TS_ELEM_DECL) {
		if (!el->decl)
			return false;
		struct expression_list *vlas = NULL;
		ts_collect_type_vla_exprs(el->decl, false, &vlas);
		bool has = vlas != NULL;
		free_ptr_list(&vlas);
		return has;
	}
	struct expression *e = el->expr;
	if (!e || e->ts_is_addrof || e->ts_is_array_decay || e->ts_is_fn_decay)
		return false;
	if (e->type == EXPR_CALL) {
		if (ts_is_unevaluated_builtin_call(e) || ts_is_builtin_expect_call(e))
			return false;
		if (callee_is_cap_op(ts_get_call_decl(e)))
			return false;
		struct symbol *callee = ts_get_direct_callee(e);
		if (!callee)
			return true;
		unsigned long mods = callee->ctype.modifiers;
		if (callee->ctype.base_type)
			mods |= callee->ctype.base_type->ctype.modifiers;
		return !(mods & (MOD_PURE | MOD_FCONST));
	}
	if (e->type == EXPR_ASSIGNMENT)
		return !is_local_object_lval(e->left);
	if ((e->type == EXPR_PREOP || e->type == EXPR_POSTOP) &&
	    (e->op == SPECIAL_INCREMENT || e->op == SPECIAL_DECREMENT))
		return !is_local_object_lval(e->unop);
	if ((e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST) && e->cast_type) {
		struct expression_list *vlas = NULL;
		ts_collect_type_vla_exprs(e->cast_type, true, &vlas);
		bool has = vlas != NULL;
		free_ptr_list(&vlas);
		return has;
	}
	return false;
}

static bool elem_has_next_ctx(const struct ts_cfg_elem *el)
{
	if (el->kind == TS_ELEM_DECL || el->kind == TS_ELEM_CLEANUP)
		return true;
	if (el->kind == TS_ELEM_STMT)
		return el->stmt && el->stmt->type == STMT_ASM;
	if (el->kind == TS_ELEM_EXPR && el->expr) {
		struct expression *e = el->expr;
		if (e->ts_is_addrof || e->ts_is_array_decay || e->ts_is_fn_decay)
			return false;
		if (e->type == EXPR_ASSIGNMENT || e->type == EXPR_CALL)
			return true;
		if ((e->type == EXPR_PREOP || e->type == EXPR_POSTOP) &&
		    (e->op == SPECIAL_INCREMENT || e->op == SPECIAL_DECREMENT))
			return true;
		if ((e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST) && e->cast_type) {
			struct expression_list *vlas = NULL;
			ts_collect_type_vla_exprs(e->cast_type, true, &vlas);
			bool has = vlas != NULL;
			free_ptr_list(&vlas);
			return has;
		}
	}
	return false;
}

static const void *elem_ctx_key(const struct ts_cfg_elem *el)
{
	if (el->kind == TS_ELEM_DECL)
		return el->decl;
	if (el->kind == TS_ELEM_STMT)
		return el->stmt;
	if (el->kind == TS_ELEM_CLEANUP)
		return el;
	return el->expr;
}

static void record_mod_var(struct symbol_list **list, struct symbol *var)
{
	var = ts_canonical_sym(var);
	if (!var || !ts_is_local_var(var))
		return;
	struct symbol *s;
	FOR_EACH_PTR(*list, s) {
		if (s == var)
			return;
	} END_FOR_EACH_PTR(s);
	add_symbol(list, var);
}

static int esc_var_index(const struct ts_local_var_map *vm, struct symbol *var)
{
	var = ts_canonical_sym(var);
	for (unsigned int i = 0; i < vm->nr_escaped; i++) {
		if (ts_canonical_sym(vm->escaped_vars[i]) == var)
			return (int)i;
	}
	return -1;
}

static bool addrof_is_safe_const_arg(const struct ts_cfg *cfg, struct expression *e)
{
	const void *child = e;
	for (int guard = 0; guard < 16; guard++) {
		bool p_is_stmt = false;
		void *p = ts_cfg_get_parent(cfg, child, &p_is_stmt);
		if (!p || p_is_stmt)
			return false;
		struct expression *pe = p;
		if ((pe->type == EXPR_PREOP && pe->op == '(') ||
		    pe->type == EXPR_IMPLIED_CAST) {
			child = pe;
			continue;
		}
		if (pe->type != EXPR_CALL)
			return false;
		if (!ts_call_result_cannot_alias_args(pe))
			return false;
		struct symbol *callee = ts_get_direct_callee(pe);
		struct symbol *fn_t = callee ? ts_get_callable_fn(callee)
					     : (pe->fn && pe->fn->ctype ? ts_get_callable_fn(pe->fn->ctype) : NULL);
		if (!fn_t || !fn_t->arguments || fn_t->variadic || fn_t->kr_args ||
		    expression_list_size(pe->args) != symbol_list_size(fn_t->arguments))
			return false;
		int idx = 0;
		struct expression *arg;
		FOR_EACH_PTR(pe->args, arg) {
			if (arg == child) {
				struct symbol *param = ptr_list_nth(fn_t->arguments, idx);
				return param && is_ptr_type_sym(param) &&
				       is_const_pointee_sym(param) &&
				       !ts_callee_has_escape_sibling_param(fn_t->arguments, idx);
			}
			idx++;
		} END_FOR_EACH_PTR(arg);
		return false;
	}
	return false;
}

static void mark_vla_escaped_bits(const struct ts_local_var_map *vm,
				  struct symbol *type, bool include_top_vla,
				  uint64_t *bits)
{
	struct expression_list *vlas = NULL;
	struct expression *sz;

	ts_collect_type_vla_exprs(type, include_top_vla, &vlas);
	FOR_EACH_PTR(vlas, sz) {
		struct symbol **esc = NULL, **mvars = NULL;
		unsigned int nesc = 0, nmv = 0;
		ts_scan_trylock_vars(NULL, sz, &esc, &nesc, &mvars, &nmv);
		for (unsigned int i = 0; i < nesc; i++) {
			int idx = esc_var_index(vm, esc[i]);
			if (idx >= 0)
				bits[(unsigned int)idx / 64] |= 1ULL << ((unsigned int)idx & 63);
		}
		free(esc);
		free(mvars);
	} END_FOR_EACH_PTR(sz);
	free_ptr_list(&vlas);
}

static void elem_add_escaped_bits(const struct ts_cfg *cfg, const struct ts_local_var_map *vm,
				  const struct ts_cfg_elem *el, uint64_t *bits)
{
	if (!el || vm->nr_escaped == 0)
		return;
	if (el->kind == TS_ELEM_DECL && el->decl) {
		mark_vla_escaped_bits(vm, el->decl, false, bits);
		return;
	}
	if (el->kind != TS_ELEM_EXPR || !el->expr)
		return;
	struct expression *e = el->expr;
	if ((e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST) && e->cast_type)
		mark_vla_escaped_bits(vm, e->cast_type, true, bits);
	if (e->ts_is_addrof && expr_ts_orig_base(e)) {
		if (addrof_is_safe_const_arg(cfg, e))
			return;
		struct symbol **vars = NULL;
		unsigned int nv = 0;
		ts_collect_mod_lval_vars(expr_ts_orig_base(e), &vars, &nv);
		for (unsigned int i = 0; i < nv; i++) {
			int idx = esc_var_index(vm, vars[i]);
			if (idx >= 0)
				bits[(unsigned int)idx / 64] |= 1ULL << ((unsigned int)idx & 63);
		}
		free(vars);
		return;
	}
	if (e->type == EXPR_PREOP && e->op == '&') {
		if (addrof_is_safe_const_arg(cfg, e))
			return;
		struct symbol **vars = NULL;
		unsigned int nv = 0;
		ts_collect_mod_lval_vars(e->unop, &vars, &nv);
		for (unsigned int i = 0; i < nv; i++) {
			int idx = esc_var_index(vm, vars[i]);
			if (idx >= 0)
				bits[(unsigned int)idx / 64] |= 1ULL << ((unsigned int)idx & 63);
		}
		free(vars);
		return;
	}
	if (e->ts_is_array_decay && expr_ts_orig_base(e)) {
		struct symbol **vars = NULL;
		unsigned int nv = 0;
		ts_collect_mod_lval_vars(expr_ts_orig_base(e), &vars, &nv);
		for (unsigned int i = 0; i < nv; i++) {
			int idx = esc_var_index(vm, vars[i]);
			if (idx >= 0)
				bits[(unsigned int)idx / 64] |= 1ULL << ((unsigned int)idx & 63);
		}
		free(vars);
	}
}

static struct symbol *unwrap_cleanup_callee(struct expression *cl_expr,
					    struct expression **call_out)
{
	if (call_out)
		*call_out = NULL;
	if (!cl_expr)
		return NULL;
	if (cl_expr->type == EXPR_CALL) {
		if (call_out)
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

static bool cleanup_param0_may_modify(struct symbol *callee)
{
	struct symbol *fn_t = callee ? ts_get_callable_fn(callee) : NULL;
	struct symbol *param = (fn_t && fn_t->arguments)
				       ? first_symbol(fn_t->arguments)
				       : NULL;
	return !(param && is_ptr_type_sym(param) && is_const_pointee_sym(param));
}

static bool bits_any_set(const uint64_t *bits, unsigned int nwords)
{
	for (unsigned int w = 0; w < nwords; w++) {
		if (bits[w])
			return true;
	}
	return false;
}

static void vmap_traverse_cfg(struct ts_analyzer *a, bool record_block_mods)
{
	struct ts_cfg *cfg = a->cfg;
	struct ts_local_var_map *vm = &a->vmap;
	unsigned int nblocks = cfg->nr_blocks;
	bool track_scalars = cfg->has_trylock_call || record_block_mods;
	bool *visited = ts_xcalloc(nblocks, sizeof(bool));
	unsigned int *pending_back_preds = ts_xcalloc(nblocks, sizeof(*pending_back_preds));
	unsigned int *def_ref_block = NULL;
	unsigned int cap_def_ref_block = 0;
	struct {
		unsigned int src;
		unsigned int dst;
	} *back_edges = NULL;
	unsigned int nr_back_edges = 0, cap_back_edges = 0;

	/* Flow-sensitive escaped-variable bitset dataflow */
	unsigned int esc_words = vm->nr_escaped ? (vm->nr_escaped + 63) / 64 : 0;
	uint64_t *blk_esc_in = NULL, *blk_esc_out = NULL, *blk_esc_gen = NULL;
	uint64_t *cur_esc = NULL;
	if (esc_words > 0) {
		blk_esc_in = ts_xcalloc((size_t)nblocks * esc_words, sizeof(uint64_t));
		blk_esc_out = ts_xcalloc((size_t)nblocks * esc_words, sizeof(uint64_t));
		blk_esc_gen = ts_xcalloc((size_t)nblocks * esc_words, sizeof(uint64_t));
		cur_esc = ts_xmalloc(esc_words * sizeof(uint64_t));
		for (unsigned int ri = 0; ri < cfg->nr_rpo; ri++) {
			struct ts_cfg_block *bb = cfg->rpo[ri];
			uint64_t *gen = &blk_esc_gen[(size_t)bb->id * esc_words];
			for (unsigned int ei = 0; ei < bb->nr_elems; ei++) {
				const struct ts_cfg_elem *el = &bb->elems[ei];
				const void *key = elem_ctx_key(el);
				if (key && ts_cfg_is_unevaluated(cfg, key))
					continue;
				elem_add_escaped_bits(cfg, vm, el, gen);
			}
			memcpy(&blk_esc_out[(size_t)bb->id * esc_words], gen,
			       esc_words * sizeof(uint64_t));
		}
		bool esc_changed = true;
		while (esc_changed) {
			esc_changed = false;
			for (unsigned int ri = 0; ri < cfg->nr_rpo; ri++) {
				struct ts_cfg_block *bb = cfg->rpo[ri];
				unsigned int bid = bb->id;
				uint64_t *in_b = &blk_esc_in[(size_t)bid * esc_words];
				uint64_t *out_b = &blk_esc_out[(size_t)bid * esc_words];
				const uint64_t *gen_b = &blk_esc_gen[(size_t)bid * esc_words];
				for (unsigned int pi = 0; pi < bb->nr_preds; pi++) {
					struct ts_cfg_block *pred = bb->preds[pi];
					if (!pred || cfg->rpo_idx[pred->id] == UINT_MAX)
						continue;
					const uint64_t *pout = &blk_esc_out[(size_t)pred->id * esc_words];
					for (unsigned int w = 0; w < esc_words; w++)
						in_b[w] |= pout[w];
				}
				for (unsigned int w = 0; w < esc_words; w++) {
					uint64_t nv = in_b[w] | gen_b[w];
					if (nv != out_b[w]) {
						out_b[w] = nv;
						esc_changed = true;
					}
				}
			}
		}
	}

	if (record_block_mods)
		vm->block_mod_vars = ts_xcalloc(nblocks, sizeof(*vm->block_mod_vars));

	for (unsigned int ri = 0; ri < cfg->nr_rpo; ri++) {
		struct ts_cfg_block *bb = cfg->rpo[ri];
		for (unsigned int si = 0; si < bb->nr_succs; si++) {
			struct ts_cfg_block *succ = bb->succs[si];
			if (succ && cfg->rpo_idx[succ->id] <= ri)
				pending_back_preds[succ->id]++;
		}
	}

	/* Seed function parameters in entry block context with def 0 */
	struct symbol *fn_t = ts_get_callable_fn(a->cur_fn);
	if (fn_t && fn_t->arguments) {
		unsigned int ectx = 0;
		struct symbol *p;
		FOR_EACH_PTR(fn_t->arguments, p) {
			if (track_scalars ? is_trivial_c_type(p) : is_ptr_type_sym(p)) {
				struct symbol *cp = ts_canonical_sym(p);
				if (!vmap_ctx_find(vm, ectx, cp, NULL))
					ectx = vmap_ctx_set_rec(vm, ectx, cp, 0);
			}
		} END_FOR_EACH_PTR(p);
		vm->block_entry_ctx[cfg->entry->id] = ectx;
	}

	for (unsigned int ri = 0; ri < cfg->nr_rpo; ri++) {
		struct ts_cfg_block *bb = cfg->rpo[ri];
		unsigned int bid = bb->id;

		bool has_back_edges = false;
		bool ctx_init = true;
		unsigned int entry_ctx = vm->block_entry_ctx[bid];

		for (unsigned int pi = 0; pi < bb->nr_preds; pi++) {
			struct ts_cfg_block *pred = bb->preds[pi];
			if (!pred || !visited[pred->id]) {
				has_back_edges = true;
				continue;
			}
			unsigned int pexit = vm->block_exit_ctx[pred->id];
			if (ctx_init) {
				entry_ctx = pexit;
				ctx_init = false;
			} else {
				entry_ctx = vmap_intersect_ctxs(vm, entry_ctx, pexit,
								def_ref_block, cap_def_ref_block,
								pending_back_preds);
			}
		}

		if (has_back_edges)
			entry_ctx = vmap_create_ref_ctx(vm, entry_ctx, bid,
							&def_ref_block, &cap_def_ref_block);

		visited[bid] = true;

		vm->block_entry_ctx[bid] = entry_ctx;
		vmap_save_update(vm, NULL, entry_ctx);
		vm->block_entry_upd[bid] = vm->nr_updates - 1;

		unsigned int ctx = entry_ctx;
		bool pending_save = false;
		if (esc_words > 0)
			memcpy(cur_esc, &blk_esc_in[(size_t)bid * esc_words],
			       esc_words * sizeof(uint64_t));

		for (unsigned int ei = 0; ei < bb->nr_elems; ei++) {
			const struct ts_cfg_elem *el = &bb->elems[ei];
			const void *key = elem_ctx_key(el);

			if (el->kind == TS_ELEM_CLEANUP) {
				if (el->decl && ts_cfg_is_unevaluated(cfg, el->decl))
					continue;
			} else if (key && ts_cfg_is_unevaluated(cfg, key)) {
				continue;
			}

			if (esc_words > 0 && bits_any_set(cur_esc, esc_words) &&
			    elem_may_modify_through_alias(el)) {
				unsigned int nctx = vmap_clobber_escaped(vm, ctx, cur_esc);
				if (nctx != ctx) {
					ctx = nctx;
					pending_save = true;
				}
			}

			unsigned int before_upds = vm->nr_updates;

			if (el->kind == TS_ELEM_DECL && el->decl) {
				struct symbol *d = el->decl;
				bool mod = false;
				struct expression_list *vlas = NULL;
				struct expression *sz;
				ts_collect_type_vla_exprs(d, false, &vlas);
				FOR_EACH_PTR(vlas, sz) {
					struct symbol **esc = NULL, **mvars = NULL;
					unsigned int nesc = 0, nmv = 0;
					ts_scan_trylock_vars(NULL, sz, &esc, &nesc, &mvars, &nmv);
					unsigned int nctx = vmap_clear_defs_batch(vm, mvars, nmv, ctx);
					if (nctx != ctx) {
						ctx = nctx;
						mod = true;
					}
					if (record_block_mods) {
						for (unsigned int k = 0; k < nmv; k++)
							record_mod_var(&vm->block_mod_vars[bid], mvars[k]);
					}
					free(esc);
					free(mvars);
				} END_FOR_EACH_PTR(sz);
				free_ptr_list(&vlas);

				if (ts_is_local_var(d) &&
				    (track_scalars ? is_trivial_c_type(d) : is_ptr_type_sym(d))) {
					ctx = vmap_add_def(vm, d, d->initializer, ctx);
					mod = true;
					if (record_block_mods)
						record_mod_var(&vm->block_mod_vars[bid], d);
				}
				if (mod)
					vmap_save_update(vm, d, ctx);
			} else if (el->kind == TS_ELEM_STMT && el->stmt &&
				   el->stmt->type == STMT_ASM) {
				bool mod = false;
				struct asm_operand *op;
				FOR_EACH_PTR(el->stmt->asm_outputs, op) {
					struct expression *oe = op->expr;
					struct symbol **mvars = NULL;
					unsigned int nmv = 0;
					if (op->is_memory && oe && oe->ts_is_addrof &&
					    expr_ts_orig_base(oe))
						oe = expr_ts_orig_base(oe);
					ts_collect_mod_lval_vars(oe, &mvars, &nmv);
					unsigned int nctx = vmap_clear_defs_batch(vm, mvars, nmv, ctx);
					if (nctx != ctx) {
						ctx = nctx;
						mod = true;
					}
					if (record_block_mods) {
						for (unsigned int k = 0; k < nmv; k++)
							record_mod_var(&vm->block_mod_vars[bid], mvars[k]);
					}
					free(mvars);
				} END_FOR_EACH_PTR(op);
				if (mod)
					vmap_save_update(vm, el->stmt, ctx);
			} else if (el->kind == TS_ELEM_CLEANUP) {
				if (el->expr && el->expr->type == EXPR_CALL) {
					struct symbol **inv = NULL;
					unsigned int ninv = 0;
					collect_invalidated_call_args(a, ctx, el->expr, &inv, &ninv);
					ctx = vmap_clear_defs_batch(vm, inv, ninv, ctx);
					if (record_block_mods) {
						for (unsigned int k = 0; k < ninv; k++)
							record_mod_var(&vm->block_mod_vars[bid], inv[k]);
					}
					free(inv);
				} else if (el->decl) {
					struct symbol *callee = unwrap_cleanup_callee(el->expr, NULL);
					if (cleanup_param0_may_modify(callee)) {
						ctx = vmap_clear_def(vm, el->decl, ctx);
						if (record_block_mods)
							record_mod_var(&vm->block_mod_vars[bid], el->decl);
					}
				}
				vmap_save_update(vm, el, ctx);
			} else if (el->kind == TS_ELEM_EXPR && el->expr &&
				   !el->expr->ts_is_addrof && !el->expr->ts_is_array_decay &&
				   !el->expr->ts_is_fn_decay) {
				struct expression *e = el->expr;
				if (e->type == EXPR_ASSIGNMENT) {
					unsigned int saved_ctx = ctx;
					struct symbol *direct = NULL;
					if (ts_unwrap_direct_lval_sym(e->left, &direct)) {
						struct symbol *cdir = ts_canonical_sym(direct);
						unsigned int prev_id = 0;
						if (vmap_ctx_find(vm, ctx, cdir, &prev_id)) {
							if (e->op == '=')
								ctx = vmap_update_def(vm, cdir, e->right, ctx);
							else if (e->op == SPECIAL_ADD_ASSIGN || e->op == SPECIAL_SUB_ASSIGN)
								ctx = vmap_add_phi(vm, cdir, &prev_id, 1, ctx);
							else
								ctx = vmap_clear_def(vm, cdir, ctx);
							vmap_save_update(vm, e, ctx);
						} else if (e->op == '=' && cdir && ts_is_local_var(cdir) &&
							   (track_scalars ? is_trivial_c_type(cdir) : is_ptr_type_sym(cdir))) {
							ctx = vmap_add_def(vm, cdir, e->right, ctx);
							vmap_save_update(vm, e, ctx);
						}
						if (record_block_mods)
							record_mod_var(&vm->block_mod_vars[bid], cdir);
					} else {
						struct symbol **mvars = NULL;
						unsigned int nmv = 0;
						bool mod = false;
						struct expression *ul = ts_strip_noop_wrappers(e->left);
						if (ul && ul->type == EXPR_PREOP && ul->op == '*' &&
						    !ul->ts_is_lval_deref) {
							struct ts_inv_visit *ivis = NULL;
							unsigned int nivis = 0, isteps = 0;
							struct symbol **itargets = NULL;
							unsigned int nitargets = 0;
							collect_inv_ptr_targets(a, ul->unop, ctx,
										&ivis, &nivis, 0, &isteps,
										&itargets, &nitargets);
							free(ivis);
							if (nitargets > 0) {
								unsigned int nctx = vmap_clear_defs_batch(vm, itargets,
													  nitargets, ctx);
								if (nctx != ctx) {
									ctx = nctx;
									mod = true;
								}
								if (record_block_mods) {
									for (unsigned int k = 0; k < nitargets; k++)
										record_mod_var(&vm->block_mod_vars[bid], itargets[k]);
								}
							}
							free(itargets);
						}
						ts_collect_mod_lval_vars(e->left, &mvars, &nmv);
						for (unsigned int k = 0; k < nmv; k++) {
							struct symbol *v = ts_canonical_sym(mvars[k]);
							unsigned int prev_id = 0;
							bool found = vmap_ctx_find(vm, ctx, v, &prev_id);
							if (record_block_mods)
								record_mod_var(&vm->block_mod_vars[bid], v);
							if (!found)
								continue;
							if (e->op == '=') {
								unsigned int rhs_id = vmap_new_def(vm, v, e->right, 0, saved_ctx);
								unsigned int refs[2] = { prev_id, rhs_id };
								ctx = vmap_add_phi(vm, v, refs, 2, ctx);
							} else if (e->op == SPECIAL_ADD_ASSIGN || e->op == SPECIAL_SUB_ASSIGN) {
								ctx = vmap_add_phi(vm, v, &prev_id, 1, ctx);
							} else {
								ctx = vmap_clear_def(vm, v, ctx);
							}
							mod = true;
						}
						free(mvars);
						if (mod)
							vmap_save_update(vm, e, ctx);
					}
				} else if ((e->type == EXPR_PREOP || e->type == EXPR_POSTOP) &&
					   (e->op == SPECIAL_INCREMENT || e->op == SPECIAL_DECREMENT)) {
					struct symbol **mvars = NULL;
					unsigned int nmv = 0;
					bool mod = false;
					struct expression *ul = ts_strip_noop_wrappers(e->unop);
					if (ul && ul->type == EXPR_PREOP && ul->op == '*' &&
					    !ul->ts_is_lval_deref) {
						struct ts_inv_visit *ivis = NULL;
						unsigned int nivis = 0, isteps = 0;
						struct symbol **itargets = NULL;
						unsigned int nitargets = 0;
						collect_inv_ptr_targets(a, ul->unop, ctx,
									&ivis, &nivis, 0, &isteps,
									&itargets, &nitargets);
						free(ivis);
						if (nitargets > 0) {
							unsigned int nctx = vmap_clear_defs_batch(vm, itargets,
												  nitargets, ctx);
							if (nctx != ctx) {
								ctx = nctx;
								mod = true;
							}
							if (record_block_mods) {
								for (unsigned int k = 0; k < nitargets; k++)
									record_mod_var(&vm->block_mod_vars[bid], itargets[k]);
							}
						}
						free(itargets);
					}
					ts_collect_mod_lval_vars(e->unop, &mvars, &nmv);
					for (unsigned int k = 0; k < nmv; k++) {
						struct symbol *v = ts_canonical_sym(mvars[k]);
						unsigned int prev_id = 0;
						bool found = vmap_ctx_find(vm, ctx, v, &prev_id);
						if (record_block_mods)
							record_mod_var(&vm->block_mod_vars[bid], v);
						if (found) {
							ctx = vmap_add_phi(vm, v, &prev_id, 1, ctx);
							mod = true;
						}
					}
					free(mvars);
					if (mod)
						vmap_save_update(vm, e, ctx);
				} else if (e->type == EXPR_CALL) {
					if (!ts_is_unevaluated_builtin_call(e)) {
						struct symbol **inv = NULL;
						unsigned int ninv = 0;
						collect_invalidated_call_args(a, ctx, e, &inv, &ninv);
						ctx = vmap_clear_defs_batch(vm, inv, ninv, ctx);
						if (record_block_mods) {
							for (unsigned int k = 0; k < ninv; k++)
								record_mod_var(&vm->block_mod_vars[bid], inv[k]);
						}
						free(inv);
					}
					vmap_save_update(vm, e, ctx);
				} else if ((e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST) && e->cast_type) {
					struct expression_list *vlas = NULL;
					struct expression *sz;
					ts_collect_type_vla_exprs(e->cast_type, true, &vlas);
					FOR_EACH_PTR(vlas, sz) {
						struct symbol **esc = NULL, **mvars = NULL;
						unsigned int nesc = 0, nmv = 0;
						ts_scan_trylock_vars(NULL, sz, &esc, &nesc, &mvars, &nmv);
						unsigned int nctx = vmap_clear_defs_batch(vm, mvars, nmv, ctx);
						if (nctx != ctx) {
							ctx = nctx;
							pending_save = true;
						}
						if (record_block_mods) {
							for (unsigned int k = 0; k < nmv; k++)
								record_mod_var(&vm->block_mod_vars[bid], mvars[k]);
						}
						free(esc);
						free(mvars);
					} END_FOR_EACH_PTR(sz);
					free_ptr_list(&vlas);
				}
			}

			if (pending_save && elem_has_next_ctx(el)) {
				if (vm->nr_updates == before_upds)
					vmap_save_update(vm, key, ctx);
				pending_save = false;
			}
			if (esc_words > 0)
				elem_add_escaped_bits(cfg, vm, el, cur_esc);
		}

		vm->block_exit_ctx[bid] = ctx;

		/* Back edges */
		for (unsigned int si = 0; si < bb->nr_succs; si++) {
			struct ts_cfg_block *succ = bb->succs[si];
			if (!succ || !visited[succ->id])
				continue;
			if (nr_back_edges == cap_back_edges) {
				cap_back_edges = cap_back_edges ? cap_back_edges * 2 : 8;
				back_edges = ts_xrealloc(back_edges, cap_back_edges * sizeof(*back_edges));
			}
			back_edges[nr_back_edges].src = bid;
			back_edges[nr_back_edges].dst = succ->id;
			nr_back_edges++;
			if (pending_back_preds[succ->id] > 0)
				pending_back_preds[succ->id]--;
			vmap_intersect_back_edge(vm, vm->block_entry_ctx[succ->id], ctx);
		}
	}

	if (nr_back_edges > 1) {
		bool changed = true;
		unsigned int max_iters = nr_back_edges * 2 + 4;
		for (unsigned int iter = 0; changed && iter < max_iters; iter++) {
			changed = false;
			for (unsigned int i = 0; i < nr_back_edges; i++) {
				if (vmap_intersect_back_edge(vm,
							     vm->block_entry_ctx[back_edges[i].dst],
							     vm->block_exit_ctx[back_edges[i].src]))
					changed = true;
			}
		}
	}

	vmap_save_update(vm, NULL, vm->block_exit_ctx[cfg->exit->id]);
	free(cur_esc);
	free(blk_esc_gen);
	free(blk_esc_out);
	free(blk_esc_in);
	free(back_edges);
	free(def_ref_block);
	free(pending_back_preds);
	free(visited);
}

/* ========================================================================
 * FactManager & FactSet
 * ======================================================================== */

unsigned int ts_fact_create(struct ts_analyzer *a, struct ts_cap_expr cap,
			    enum ts_lock_kind kind, struct position loc,
			    enum ts_fact_source src, unsigned int depth)
{
	if (a->nr_facts == a->cap_facts) {
		a->cap_facts = a->cap_facts ? a->cap_facts * 2 : 32;
		a->facts = ts_xrealloc(a->facts, a->cap_facts * sizeof(*a->facts));
	}
	unsigned int id = a->nr_facts++;
	struct ts_fact *f = &a->facts[id];
	f->cap = cap;
	f->kind = kind;
	f->source = src;
	f->loc = loc;
	f->origin_call = NULL;
	f->depth = depth;
	f->asserted = (src == TS_FS_ASSERTED);
	f->declared = (src == TS_FS_DECLARED);
	return id;
}

void ts_fset_init(struct ts_fact_set *fs)
{
	fs->ids = NULL;
	fs->nr = 0;
	fs->cap = 0;
}

void ts_fset_free(struct ts_fact_set *fs)
{
	free(fs->ids);
	fs->ids = NULL;
	fs->nr = 0;
	fs->cap = 0;
}

struct ts_fact_set ts_fset_clone(const struct ts_fact_set *fs)
{
	struct ts_fact_set out = { 0 };
	if (fs && fs->nr > 0) {
		out.ids = ts_xmalloc(fs->nr * sizeof(*out.ids));
		memcpy(out.ids, fs->ids, fs->nr * sizeof(*out.ids));
		out.nr = fs->nr;
		out.cap = fs->nr;
	}
	return out;
}

bool ts_fset_is_empty(const struct ts_analyzer *a, const struct ts_fact_set *fs)
{
	for (unsigned int i = 0; i < fs->nr; i++) {
		if (!a->facts[fs->ids[i]].cap.neg)
			return false;
	}
	return true;
}

int ts_fset_find(const struct ts_analyzer *a, const struct ts_fact_set *fs,
		 const struct ts_cap_expr *cap)
{
	for (unsigned int i = 0; i < fs->nr; i++) {
		if (ts_cap_matches(&a->facts[fs->ids[i]].cap, cap))
			return (int)i;
	}
	return -1;
}

int ts_fset_find_univ(const struct ts_analyzer *a, const struct ts_fact_set *fs,
		      const struct ts_cap_expr *cap)
{
	int best = -1;

	for (unsigned int i = 0; i < fs->nr; i++) {
		const struct ts_fact *f = &a->facts[fs->ids[i]];
		if (!ts_cap_matches_univ(&f->cap, cap))
			continue;
		if (best < 0) {
			best = (int)i;
			continue;
		}
		const struct ts_fact *bf = &a->facts[fs->ids[best]];
		bool f_excl = (f->kind == TS_LK_EXCLUSIVE);
		bool b_excl = (bf->kind == TS_LK_EXCLUSIVE);
		if (f_excl && !b_excl) {
			best = (int)i;
		} else if (f_excl == b_excl &&
			   ts_cap_is_universal(&bf->cap) && !ts_cap_is_universal(&f->cap)) {
			best = (int)i;
		}
	}
	return best;
}

static int fset_find_partial(const struct ts_analyzer *a, const struct ts_fact_set *fs,
			     const struct ts_cap_expr *cap)
{
	for (unsigned int i = 0; i < fs->nr; i++) {
		if (ts_cap_partially_matches(&a->facts[fs->ids[i]].cap, cap))
			return (int)i;
	}
	return -1;
}

static bool fset_contains_decl(const struct ts_analyzer *a, const struct ts_fact_set *fs,
			       struct symbol *vd)
{
	if (!vd)
		return false;
	for (unsigned int i = 0; i < fs->nr; i++) {
		if (!a->facts[fs->ids[i]].cap.neg &&
		    ts_cap_value_decl(&a->facts[fs->ids[i]].cap) == vd)
			return true;
	}
	return false;
}

void ts_fset_add_id(struct ts_fact_set *fs, unsigned int id)
{
	if (fs->nr == fs->cap) {
		fs->cap = fs->cap ? fs->cap * 2 : 4;
		fs->ids = ts_xrealloc(fs->ids, fs->cap * sizeof(*fs->ids));
	}
	fs->ids[fs->nr++] = id;
}

bool ts_fset_remove(const struct ts_analyzer *a, struct ts_fact_set *fs,
		    const struct ts_cap_expr *cap)
{
	for (unsigned int i = 0; i < fs->nr; i++) {
		if (ts_cap_matches(&a->facts[fs->ids[i]].cap, cap)) {
			fs->ids[i] = fs->ids[fs->nr - 1];
			fs->nr--;
			return true;
		}
	}
	return false;
}

void ts_fset_replace(struct ts_fact_set *fs, int idx, unsigned int new_id)
{
	if (idx >= 0 && (unsigned int)idx < fs->nr)
		fs->ids[idx] = new_id;
}

static bool fact_is_at_least(const struct ts_fact *f, enum ts_lock_kind lk)
{
	return f->kind == TS_LK_EXCLUSIVE || lk == TS_LK_SHARED;
}

static bool prefer_joined_fact(const struct ts_fact *a, const struct ts_fact *b)
{
	if (a->kind != b->kind)
		return b->kind == TS_LK_SHARED;
	return a->asserted && !b->asserted;
}

/* ========================================================================
 * TU-wide BeforeSet (acquired_before / acquired_after)
 * ======================================================================== */

struct ts_before_info {
	struct symbol *decl;
	struct symbol **before;
	unsigned int nr_before;
	unsigned int cap_before;
	int visited;
};

static struct ts_before_info *before_table = NULL;
static unsigned int nr_before_table = 0;
static unsigned int cap_before_table = 0;
static unsigned int *before_ht = NULL;
static unsigned int before_ht_cap = 0;

static struct symbol **cycle_warned = NULL;
static unsigned int nr_cycle_warned = 0;
static unsigned int cap_cycle_warned = 0;

void ts_clear_analysis_caches(void)
{
	for (unsigned int i = 0; i < nr_before_table; i++)
		free(before_table[i].before);
	free(before_table);
	before_table = NULL;
	nr_before_table = 0;
	cap_before_table = 0;
	free(before_ht);
	before_ht = NULL;
	before_ht_cap = 0;

	free(cycle_warned);
	cycle_warned = NULL;
	nr_cycle_warned = 0;
	cap_cycle_warned = 0;
}

static bool cycle_is_warned(struct symbol *vd)
{
	for (unsigned int i = 0; i < nr_cycle_warned; i++) {
		if (cycle_warned[i] == vd)
			return true;
	}
	return false;
}

static bool cycle_mark_warned(struct symbol *vd)
{
	if (cycle_is_warned(vd))
		return false;
	if (nr_cycle_warned == cap_cycle_warned) {
		cap_cycle_warned = cap_cycle_warned ? cap_cycle_warned * 2 : 8;
		cycle_warned = ts_xrealloc(cycle_warned, cap_cycle_warned * sizeof(*cycle_warned));
	}
	cycle_warned[nr_cycle_warned++] = vd;
	return true;
}

static inline size_t before_ptr_hash(const void *p)
{
	uintptr_t v = (uintptr_t)p;
	return (size_t)((v >> 4) ^ (v >> 13) ^ (v >> 22));
}

static void before_ht_grow(void)
{
	unsigned int ncap = before_ht_cap ? before_ht_cap * 2 : 32;
	unsigned int *nt = ts_xcalloc(ncap, sizeof(*nt));
	size_t mask = ncap - 1;

	for (unsigned int i = 0; i < nr_before_table; i++) {
		size_t h = before_ptr_hash(before_table[i].decl) & mask;
		while (nt[h])
			h = (h + 1) & mask;
		nt[h] = i + 1;
	}
	free(before_ht);
	before_ht = nt;
	before_ht_cap = ncap;
}

static int find_before_idx(struct symbol *vd)
{
	if (!before_ht_cap)
		return -1;
	size_t mask = before_ht_cap - 1;
	size_t h = before_ptr_hash(vd) & mask;
	while (before_ht[h]) {
		unsigned int idx = before_ht[h] - 1;
		if (before_table[idx].decl == vd)
			return (int)idx;
		h = (h + 1) & mask;
	}
	return -1;
}

static void before_push(int idx, struct symbol *target)
{
	struct ts_before_info *bi = &before_table[idx];
	for (unsigned int i = 0; i < bi->nr_before; i++) {
		if (bi->before[i] == target)
			return;
	}
	if (bi->nr_before == bi->cap_before) {
		bi->cap_before = bi->cap_before ? bi->cap_before * 2 : 4;
		bi->before = ts_xrealloc(bi->before, bi->cap_before * sizeof(*bi->before));
	}
	bi->before[bi->nr_before++] = target;
}

static int ensure_before_entry(struct symbol *vd, int **wl, unsigned int *wl_nr,
			       unsigned int *wl_cap)
{
	int idx = find_before_idx(vd);
	if (idx >= 0)
		return idx;
	if (nr_before_table == cap_before_table) {
		cap_before_table = cap_before_table ? cap_before_table * 2 : 16;
		before_table = ts_xrealloc(before_table, cap_before_table * sizeof(*before_table));
	}
	idx = (int)nr_before_table++;
	memset(&before_table[idx], 0, sizeof(before_table[idx]));
	before_table[idx].decl = vd;

	if (nr_before_table * 2 >= before_ht_cap) {
		before_ht_grow();
	} else {
		size_t mask = before_ht_cap - 1;
		size_t h = before_ptr_hash(vd) & mask;
		while (before_ht[h])
			h = (h + 1) & mask;
		before_ht[h] = (unsigned int)idx + 1;
	}
	if (*wl_nr == *wl_cap) {
		*wl_cap = *wl_cap ? *wl_cap * 2 : 16;
		*wl = ts_xrealloc(*wl, *wl_cap * sizeof(**wl));
	}
	(*wl)[(*wl_nr)++] = idx;
	return idx;
}

static void gather_before_attrs(struct symbol *vd, int my_idx, struct ts_attr *attrs,
				struct ts_analyzer *a, int **wl, unsigned int *wl_nr,
				unsigned int *wl_cap)
{
	for (struct ts_attr *at = attrs; at; at = at->next) {
		if (at->kind == TS_ATTR_ACQUIRED_BEFORE) {
			struct expression *arg;
			FOR_EACH_PTR(at->args, arg) {
				struct ts_cap_expr cp = ts_translate_attr_expr(a, arg, NULL, NULL);
				struct symbol *cpvd = ts_cap_value_decl(&cp);
				if (cpvd) {
					before_push(my_idx, cpvd);
					ensure_before_entry(cpvd, wl, wl_nr, wl_cap);
				}
			} END_FOR_EACH_PTR(arg);
		} else if (at->kind == TS_ATTR_ACQUIRED_AFTER) {
			struct expression *arg;
			FOR_EACH_PTR(at->args, arg) {
				struct ts_cap_expr cp = ts_translate_attr_expr(a, arg, NULL, NULL);
				struct symbol *arg_vd = ts_cap_value_decl(&cp);
				if (arg_vd) {
					int arg_idx = ensure_before_entry(arg_vd, wl, wl_nr, wl_cap);
					before_push(arg_idx, vd);
				}
			} END_FOR_EACH_PTR(arg);
		}
	}
}

static int insert_before_info(struct symbol *vd, struct ts_analyzer *a)
{
	int *wl = NULL;
	unsigned int wl_nr = 0, wl_cap = 0, wl_head = 0;
	int start_idx = ensure_before_entry(vd, &wl, &wl_nr, &wl_cap);

	while (wl_head < wl_nr) {
		int cur_idx = wl[wl_head++];
		struct symbol *cur_vd = before_table[cur_idx].decl;

		gather_before_attrs(cur_vd, cur_idx, ts_get_decl_attrs(cur_vd), a,
				    &wl, &wl_nr, &wl_cap);

		/* Also include TU-local redeclaration ordering attrs on -include (gen-0) mutexes */
		if (cur_vd && cur_vd->ident && sym_has_redecl_chain(cur_vd) &&
		    stream_tu_gen(cur_vd->pos.stream) == 0 && input_stream_tu_gen != 0) {
			for (struct symbol *s = cur_vd->ident->symbols; s; s = s->next_id) {
				if (s != cur_vd && s->namespace == NS_SYMBOL &&
				    stream_tu_gen(s->pos.stream) == input_stream_tu_gen &&
				    s->ts_attrs && ts_canonical_sym(s) == cur_vd) {
					gather_before_attrs(cur_vd, cur_idx, s->ts_attrs, a,
							    &wl, &wl_nr, &wl_cap);
				}
			}
		}
	}
	free(wl);
	return start_idx;
}

static int get_before_info_idx(struct symbol *vd, struct ts_analyzer *a)
{
	int idx = find_before_idx(vd);
	if (idx < 0)
		idx = insert_before_info(vd, a);
	return idx;
}

static void before_dfs(struct symbol *start_vd,
		       const struct ts_fact_set *fset, struct ts_analyzer *a,
		       struct position loc, const char *cap_kind,
		       struct ts_diag_list *dl, int **visited_idxs, unsigned int *nr_vis)
{
	struct before_dfs_frame {
		int idx;
		unsigned int next_edge;
	};
	if (!start_vd)
		return;
	int start_idx = get_before_info_idx(start_vd, a);
	if (before_table[start_idx].nr_before == 0)
		return;

	struct before_dfs_frame *stack = NULL;
	unsigned int sp = 0, cap = 0;

	*visited_idxs = ts_pow2_grow_buf(*visited_idxs, *nr_vis, sizeof(**visited_idxs));
	(*visited_idxs)[(*nr_vis)++] = start_idx;
	before_table[start_idx].visited = 1;

	cap = 16;
	stack = ts_xmalloc(cap * sizeof(*stack));
	stack[sp++] = (struct before_dfs_frame){ .idx = start_idx, .next_edge = 0 };

	while (sp > 0) {
		struct before_dfs_frame *fr = &stack[sp - 1];
		int idx = fr->idx;
		struct symbol *vd = before_table[idx].decl;

		if (fr->next_edge == 0 && vd != start_vd && fset_contains_decl(a, fset, vd))
			warn_acquired_before(a, cap_kind, sym_name(start_vd), sym_name(vd),
					     loc, dl);

		bool pushed = false;
		while (fr->next_edge < before_table[idx].nr_before) {
			struct symbol *vdb = before_table[idx].before[fr->next_edge++];
			if (!vdb)
				continue;
			int cidx = get_before_info_idx(vdb, a);
			if (before_table[cidx].visited == 1) {
				if (cycle_mark_warned(vd))
					warn_before_after_cycle(a, sym_name(vd), vd->pos, dl);
				continue;
			}
			if (before_table[cidx].visited == 2)
				continue;
			*visited_idxs = ts_pow2_grow_buf(*visited_idxs, *nr_vis,
							 sizeof(**visited_idxs));
			(*visited_idxs)[(*nr_vis)++] = cidx;
			before_table[cidx].visited = 1;
			if (sp == cap) {
				cap *= 2;
				stack = ts_xrealloc(stack, cap * sizeof(*stack));
			}
			stack[sp++] = (struct before_dfs_frame){ .idx = cidx, .next_edge = 0 };
			pushed = true;
			break;
		}
		if (!pushed) {
			before_table[idx].visited = 2;
			sp--;
		}
	}
	free(stack);
}

static void check_before_after(struct symbol *start_vd, const struct ts_fact_set *fset,
			       struct ts_analyzer *a, struct position loc,
			       const char *cap_kind, struct ts_diag_list *dl)
{
	if (!start_vd)
		return;
	for (unsigned int i = 0; i < fset->nr; i++) {
		const struct ts_fact *f = &a->facts[fset->ids[i]];
		if (!f->cap.neg) {
			struct symbol *fvd = ts_cap_value_decl(&f->cap);
			if (fvd)
				get_before_info_idx(fvd, a);
		}
	}
	int *vis = NULL;
	unsigned int nr_vis = 0;
	before_dfs(start_vd, fset, a, loc, cap_kind, dl, &vis, &nr_vis);
	for (unsigned int i = 0; i < nr_vis; i++)
		before_table[vis[i]].visited = 0;
	free(vis);
}

/* ========================================================================
 * Lockset Manipulation: addLock / removeLock / intersectAndWarn
 * ======================================================================== */

static bool cap_in_current_scope(const struct ts_cap_expr *c)
{
	if (!c || !c->sexpr)
		return false;
	if (c->sexpr->kind == TS_SE_LIT_VAR) {
		struct symbol *vd = c->sexpr->decl;
		if (!vd)
			return false;
		/* Global variables (MOD_TOPLEVEL) are always in scope in C */
		return (vd->ctype.modifiers & MOD_TOPLEVEL) != 0 && !is_field_sym(vd);
	}
	return false;
}

void ts_add_lock(struct ts_analyzer *a, struct ts_fact_set *fset, unsigned int fact_id,
		 bool req_attr, struct ts_diag_list *diag_override)
{
	struct ts_fact entry = a->facts[fact_id];
	char name[256], neg_name[256];

	if (ts_cap_should_ignore(&entry.cap))
		return;

	if (!req_attr && !entry.cap.neg) {
		struct ts_cap_expr neg_c = ts_cap_negate(entry.cap);
		int nidx = ts_fset_find(a, fset, &neg_c);
		if (nidx >= 0) {
			ts_fset_remove(a, fset, &neg_c);
		} else if (cap_in_current_scope(&entry.cap) && !entry.asserted &&
			   !entry.cap.reentrant) {
			ts_cap_to_string(&entry.cap, name, sizeof(name));
			ts_cap_to_string(&neg_c, neg_name, sizeof(neg_name));
			warn_acquire_negative(a, entry.cap.cap_kind, name, neg_name,
					      entry.loc, diag_override);
		}
	}

	int existing_idx = ts_fset_find(a, fset, &entry.cap);
	if (existing_idx >= 0) {
		if (!entry.asserted) {
			struct ts_fact existing = a->facts[fset->ids[existing_idx]];
			if (existing.cap.reentrant && existing.kind == entry.kind) {
				struct position loc = (existing.asserted && existing.depth == 0)
					? entry.loc : existing.loc;
				unsigned int nid = ts_fact_create(a, existing.cap, existing.kind,
								  loc, existing.source,
								  existing.depth + 1);
				ts_fset_replace(fset, existing_idx, nid);
			} else {
				ts_cap_to_string(&entry.cap, name, sizeof(name));
				warn_double_lock(a, entry.cap.cap_kind, name, existing.loc,
						 entry.loc, diag_override);
			}
		}
	} else {
		if (!entry.asserted && !entry.declared && !entry.cap.neg) {
			check_before_after(ts_cap_value_decl(&entry.cap), fset, a, entry.loc,
					   entry.cap.cap_kind, diag_override);
		}
		ts_fset_add_id(fset, fact_id);
	}
}

void ts_remove_lock(struct ts_analyzer *a, struct ts_fact_set *fset, const struct ts_cap_expr *cap,
		    enum ts_lock_kind kind, struct position loc,
		    struct ts_diag_list *diag_override)
{
	char name[256];

	if (ts_cap_should_ignore(cap))
		return;

	int idx = ts_fset_find(a, fset, cap);
	if (idx < 0) {
		struct position prev_loc = { 0 };
		struct ts_cap_expr neg_c = ts_cap_negate(*cap);
		int nidx = ts_fset_find(a, fset, &neg_c);
		if (nidx >= 0)
			prev_loc = a->facts[fset->ids[nidx]].loc;
		ts_cap_to_string(cap, name, sizeof(name));
		warn_unmatched_unlock(a, cap->cap_kind, name, loc, prev_loc, diag_override);
		return;
	}

	struct ts_fact ldat = a->facts[fset->ids[idx]];
	if (kind != TS_LK_GENERIC && ldat.kind != kind) {
		ts_cap_to_string(cap, name, sizeof(name));
		warn_incorrect_unlock_kind(a, cap->cap_kind, name, ldat.kind, kind,
					   ldat.loc, loc, diag_override);
	}

	ts_fset_remove(a, fset, cap);
	if (ldat.depth > 0) {
		unsigned int nid = ts_fact_create(a, ldat.cap, ldat.kind, ldat.loc,
						  ldat.source, ldat.depth - 1);
		ts_fset_add_id(fset, nid);
	} else if (!cap->neg) {
		unsigned int nid = ts_fact_create(a, ts_cap_negate(*cap), TS_LK_EXCLUSIVE,
						  loc, TS_FS_ACQUIRED, 0);
		ts_fset_add_id(fset, nid);
	}
}

static bool join_fact(struct ts_analyzer *a, const struct ts_fact *fa, const struct ts_fact *fb,
		      struct position join_loc, enum ts_lek entry_lek, enum ts_lek exit_lek,
		      bool report_missing_acquire, struct ts_diag_list *dl)
{
	bool can_modify = (entry_lek != TS_LEK_LOCKED_SOME_LOOP_ITERATIONS);
	char name[256];

	if (fa->depth != fb->depth) {
		bool missing = report_missing_acquire && fb->depth < fa->depth;
		ts_cap_to_string(&fb->cap, name, sizeof(name));
		ts_warn_mutex_held_end_of_scope(a, fb->cap.cap_kind, name,
						missing ? fa->loc : fb->loc, join_loc,
						missing ? exit_lek : entry_lek, true, dl);
		return can_modify && fa->depth < fb->depth;
	}
	if (fa->kind != fb->kind) {
		if (fa->asserted && fb->asserted) {
			bool take_b = (fb->kind == TS_LK_SHARED);
			if (can_modify || !take_b)
				return take_b;
		}
		ts_cap_to_string(&fb->cap, name, sizeof(name));
		warn_exclusive_and_shared(a, fb->cap.cap_kind, name, fb->loc, fa->loc, dl);
		return can_modify && fb->kind == TS_LK_EXCLUSIVE;
	}
	if (can_modify && fa->asserted != fb->asserted)
		return fa->asserted && !fb->asserted;
	if (can_modify && fa->origin_call && !fb->origin_call)
		return true;
	return false;
}

static bool cap_in_ignored(const struct ts_cap_expr *cap,
			   struct ts_cap_expr *ignored, unsigned int nr_ignored)
{
	for (unsigned int i = 0; i < nr_ignored; i++) {
		if (!ts_cap_should_ignore(&ignored[i]) && ts_cap_matches(cap, &ignored[i]))
			return true;
	}
	return false;
}

void ts_intersect_and_warn(struct ts_analyzer *a, struct ts_fact_set *fset1,
			   const struct ts_fact_set *fset2, struct position join_loc,
			   enum ts_lek lek1, enum ts_lek lek2,
			   struct ts_cap_expr *ignored_caps, unsigned int nr_ignored,
			   bool rebranch_ignores_depth, bool report_missing_acquires,
			   struct ts_diag_list *diag_override)
{
	struct ts_fact_set orig1 = ts_fset_clone(fset1);
	char name[256];

	/* Locks in fset2 that conflict with or are missing from fset1 */
	for (unsigned int i = 0; i < fset2->nr; i++) {
		unsigned int fid2 = fset2->ids[i];
		const struct ts_fact *ef = &a->facts[fid2];
		int idx1 = ts_fset_find(a, fset1, &ef->cap);
		bool ign = cap_in_ignored(&ef->cap, ignored_caps, nr_ignored);

		if (idx1 >= 0) {
			const struct ts_fact *nf = &a->facts[fset1->ids[idx1]];
			if (ign && lek1 == TS_LEK_LOCKED_SOME_PREDECESSORS &&
			    ts_cmp_pos(nf->loc, ef->loc) == 0 &&
			    (rebranch_ignores_depth || nf->depth == ef->depth)) {
				if (prefer_joined_fact(nf, ef))
					fset1->ids[idx1] = fid2;
			} else if (join_fact(a, nf, ef, join_loc, lek1, lek2,
					     report_missing_acquires, diag_override)) {
				fset1->ids[idx1] = fid2;
			} else if (lek1 == TS_LEK_LOCKED_SOME_PREDECESSORS &&
				   nf->origin_call && nf->origin_call != ef->origin_call) {
				unsigned int nid = ts_fact_create(a, nf->cap, nf->kind, nf->loc,
								  nf->source, nf->depth);
				a->facts[nid].origin_call = NULL;
				fset1->ids[idx1] = nid;
			}
		} else if (!ign) {
			if ((!ef->asserted || ef->depth > 0) && !ef->cap.neg &&
			    !ts_cap_is_universal(&ef->cap)) {
				ts_cap_to_string(&ef->cap, name, sizeof(name));
				ts_warn_mutex_held_end_of_scope(a, ef->cap.cap_kind, name,
								ef->loc, join_loc, lek1, false,
								diag_override);
			}
		}
	}

	/* Locks in orig1 that are missing from fset2 */
	for (unsigned int i = 0; i < orig1.nr; i++) {
		const struct ts_fact *nf = &a->facts[orig1.ids[i]];
		int idx2 = ts_fset_find(a, fset2, &nf->cap);
		if (idx2 < 0) {
			bool ign = cap_in_ignored(&nf->cap, ignored_caps, nr_ignored);
			if (!ign) {
				if ((!nf->asserted || nf->depth > 0) && !nf->cap.neg &&
				    !ts_cap_is_universal(&nf->cap)) {
					ts_cap_to_string(&nf->cap, name, sizeof(name));
					ts_warn_mutex_held_end_of_scope(a, nf->cap.cap_kind, name,
									nf->loc, join_loc, lek2,
									false, diag_override);
				}
			}
			if (lek2 == TS_LEK_LOCKED_SOME_PREDECESSORS)
				ts_fset_remove(a, fset1, &nf->cap);
		}
	}

	ts_fset_free(&orig1);
}

/* ========================================================================
 * Attribute Capability Collection & Trylock Helpers
 * ======================================================================== */

static void cap_vec_push_nodup(struct ts_cap_expr **vec, unsigned int *nr, struct ts_cap_expr c)
{
	if (ts_cap_should_ignore(&c))
		return;
	for (unsigned int i = 0; i < *nr; i++) {
		if (ts_cap_equals(&(*vec)[i], &c))
			return;
	}
	*vec = ts_pow2_grow_buf(*vec, *nr, sizeof(**vec));
	(*vec)[(*nr)++] = c;
}

void ts_get_attr_caps_self(struct ts_analyzer *a, const struct ts_attr *attr,
			   struct expression *call_expr, struct symbol *callee,
			   struct ts_sexpr *self_sexpr,
			   struct ts_cap_expr **out_caps, unsigned int *out_nr)
{
	if (!attr)
		return;
	if (!attr->args) {
		struct ts_cap_expr cp = ts_translate_attr_expr_self(a, NULL, callee,
								    call_expr, self_sexpr);
		if (ts_cap_is_invalid(&cp)) {
			if (call_expr)
				warn_invalid_lock(a, call_expr->pos, NULL);
			return;
		}
		cap_vec_push_nodup(out_caps, out_nr, cp);
		return;
	}
	struct expression_list *args = (struct expression_list *)attr->args;
	struct expression *arg;
	FOR_EACH_PTR(args, arg) {
		struct ts_cap_expr cp = ts_translate_attr_expr_self(a, arg, callee,
								    call_expr, self_sexpr);
		if (ts_cap_is_invalid(&cp)) {
			if (call_expr)
				warn_invalid_lock(a, call_expr->pos, NULL);
			continue;
		}
		cap_vec_push_nodup(out_caps, out_nr, cp);
	} END_FOR_EACH_PTR(arg);
}

void ts_get_attr_caps(struct ts_analyzer *a, const struct ts_attr *attr,
		      struct expression *call_expr, struct symbol *callee,
		      struct ts_cap_expr **out_caps, unsigned int *out_nr)
{
	ts_get_attr_caps_self(a, attr, call_expr, callee, NULL, out_caps, out_nr);
}

bool ts_collect_trylock_caps(struct ts_analyzer *a, const struct ts_attr *attr,
			     struct expression *call_expr, struct symbol *callee,
			     struct ts_cap_expr **excl_out, unsigned int *nr_excl_out,
			     struct ts_cap_expr **sh_out, unsigned int *nr_sh_out)
{
	struct ts_cap_expr *caps = NULL;
	unsigned int nr = 0;

	ts_get_attr_caps(a, attr, call_expr, callee, &caps, &nr);
	if (nr == 0) {
		free(caps);
		return false;
	}
	for (unsigned int i = 0; i < nr; i++) {
		if (attr->is_shared)
			cap_vec_push_nodup(sh_out, nr_sh_out, caps[i]);
		else
			cap_vec_push_nodup(excl_out, nr_excl_out, caps[i]);
	}
	free(caps);
	return true;
}

bool ts_get_combined_trylock_success_set(struct ts_analyzer *a, const struct ts_attr *attr,
					 struct expression *call_expr, struct symbol *callee,
					 const struct ts_domain *dom, bool exact_int,
					 struct ts_range_set *out)
{
	if (!ts_get_trylock_success_set(attr, dom, out))
		return false;

	struct ts_cap_expr *caps_a = NULL;
	unsigned int nr_a = 0;
	bool computed_a = false;

	for (struct ts_attr *other = ts_get_decl_attrs(callee); other; other = other->next) {
		if (other == attr || !ts_is_trylock_attr(other) ||
		    other->is_shared != attr->is_shared ||
		    !ts_trylock_attr_applies_to(other, call_expr->ctype))
			continue;
		if ((other->kind == TS_ATTR_TRY_ACQUIRE_CAPABILITY_RANGE ||
		     other->kind == TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE) && !exact_int)
			continue;
		if (!computed_a) {
			computed_a = true;
			ts_get_attr_caps(a, attr, call_expr, callee, &caps_a, &nr_a);
			if (nr_a == 0)
				break;
		}
		struct ts_cap_expr *caps_o = NULL;
		unsigned int nr_o = 0;
		ts_get_attr_caps(a, other, call_expr, callee, &caps_o, &nr_o);
		bool covers_all = true;
		for (unsigned int i = 0; i < nr_a; i++) {
			bool found = false;
			for (unsigned int j = 0; j < nr_o; j++) {
				if (ts_cap_equals(&caps_o[j], &caps_a[i])) {
					found = true;
					break;
				}
			}
			if (!found) {
				covers_all = false;
				break;
			}
		}
		free(caps_o);
		if (!covers_all)
			continue;

		struct ts_range_set oset;
		if (ts_get_trylock_success_set(other, dom, &oset)) {
			struct ts_range_set merged = ts_rs_union(out, &oset);
			ts_rs_free(&oset);
			ts_rs_free(out);
			*out = merged;
		}
	}
	free(caps_a);
	return true;
}

void ts_add_trylock_facts(struct ts_analyzer *a, struct ts_fact_set *fset,
			  struct ts_cap_expr *excl, unsigned int nr_excl,
			  struct ts_cap_expr *sh, unsigned int nr_sh,
			  struct position loc, const struct expression *call_expr)
{
	for (int pass = 0; pass < 2; pass++) {
		struct ts_cap_expr *caps = pass == 0 ? excl : sh;
		unsigned int nr = pass == 0 ? nr_excl : nr_sh;
		enum ts_lock_kind lk = pass == 0 ? TS_LK_EXCLUSIVE : TS_LK_SHARED;

		for (unsigned int i = 0; i < nr; i++) {
			int idx = ts_fset_find(a, fset, &caps[i]);
			if (idx >= 0) {
				const struct ts_fact *ex = &a->facts[fset->ids[idx]];
				bool same_origin = call_expr
					? (ex->origin_call == call_expr)
					: (ts_cmp_pos(ex->loc, loc) == 0);
				if (same_origin && !ex->asserted) {
					if (ex->kind == TS_LK_SHARED && lk == TS_LK_EXCLUSIVE) {
						unsigned int fid = ts_fact_create(a, caps[i], lk, loc,
										  TS_FS_ACQUIRED, 0);
						a->facts[fid].origin_call = call_expr;
						ts_fset_replace(fset, idx, fid);
					}
					continue;
				}
			}
			unsigned int fid = ts_fact_create(a, caps[i], lk, loc, TS_FS_ACQUIRED, 0);
			a->facts[fid].origin_call = call_expr;
			ts_add_lock(a, fset, fid, false, NULL);
		}
	}
}

/* ========================================================================
 * Access Checking: warnIfMutexNotHeld, checkAccess, checkPtAccess
 * ======================================================================== */

static enum ts_lock_kind lock_kind_for_access(enum ts_access_kind ak)
{
	return ak == TS_AK_WRITTEN ? TS_LK_EXCLUSIVE : TS_LK_SHARED;
}

static void warn_if_mutex_not_held(struct ts_analyzer *a, const struct ts_fact_set *fset,
				   struct symbol *decl, struct expression *exp,
				   enum ts_access_kind ak, struct expression *mutex_exp,
				   enum ts_pok pok, struct ts_sexpr *self_sexpr,
				   struct position loc)
{
	enum ts_lock_kind lk = lock_kind_for_access(ak);
	struct ts_cap_expr cp = ts_translate_attr_expr_self(a, mutex_exp, decl, exp, self_sexpr);
	char lock_name[256];

	if (ts_cap_is_invalid(&cp)) {
		warn_invalid_lock(a, exp ? exp->pos : loc, NULL);
		return;
	}
	if (ts_cap_should_ignore(&cp))
		return;

	if (cp.neg) {
		struct ts_cap_expr pos_c = ts_cap_negate(cp);
		if (ts_fset_find(a, fset, &pos_c) >= 0) {
			ts_cap_to_string(&pos_c, lock_name, sizeof(lock_name));
			ts_warn_fun_excludes_lock(a, cp.cap_kind, sym_name(decl),
						  lock_name, loc, NULL);
			return;
		}
		if (!cap_in_current_scope(&cp))
			return;
		if (ts_fset_find(a, fset, &cp) < 0) {
			ts_cap_to_string(&cp, lock_name, sizeof(lock_name));
			warn_fun_negative(a, decl, lock_name, loc);
		}
		return;
	}

	int idx = ts_fset_find_univ(a, fset, &cp);
	if (idx < 0) {
		ts_cap_to_string(&cp, lock_name, sizeof(lock_name));
		int pidx = fset_find_partial(a, fset, &cp);
		if (pidx >= 0) {
			char near[256];
			ts_cap_to_string(&a->facts[fset->ids[pidx]].cap, near, sizeof(near));
			warn_mutex_not_held(a, cp.cap_kind, decl, pok, lock_name, lk, loc, near);
		} else {
			warn_mutex_not_held(a, cp.cap_kind, decl, pok, lock_name, lk, loc, NULL);
		}
		return;
	}
	if (!fact_is_at_least(&a->facts[fset->ids[idx]], lk)) {
		ts_cap_to_string(&cp, lock_name, sizeof(lock_name));
		warn_mutex_not_held(a, cp.cap_kind, decl, pok, lock_name, lk, loc, NULL);
	}
}

static void warn_if_any_mutex_not_held_read(struct ts_analyzer *a, const struct ts_fact_set *fset,
					    struct symbol *decl, struct expression *exp,
					    struct expression_list *args, enum ts_pok pok,
					    struct position loc)
{
	struct ts_cap_expr *caps = NULL;
	unsigned int nr = 0;
	struct expression *arg;

	FOR_EACH_PTR(args, arg) {
		struct ts_cap_expr cp = ts_translate_attr_expr(a, arg, decl, exp);
		if (ts_cap_is_invalid(&cp)) {
			warn_invalid_lock(a, exp ? exp->pos : loc, NULL);
			continue;
		}
		if (ts_cap_should_ignore(&cp))
			continue;
		int idx = ts_fset_find_univ(a, fset, &cp);
		if (idx >= 0 && fact_is_at_least(&a->facts[fset->ids[idx]], TS_LK_SHARED)) {
			free(caps);
			return;
		}
		caps = ts_pow2_grow_buf(caps, nr, sizeof(*caps));
		caps[nr++] = cp;
	} END_FOR_EACH_PTR(arg);

	if (nr == 0) {
		free(caps);
		return;
	}

	char **names = ts_xmalloc(nr * sizeof(*names));
	for (unsigned int i = 0; i < nr; i++) {
		char tmp[256];
		ts_cap_to_string(&caps[i], tmp, sizeof(tmp));
		names[i] = ts_xstrdup(tmp);
	}
	warn_guarded_by_any_read(a, decl, pok, names, nr, loc);
	for (unsigned int i = 0; i < nr; i++)
		free(names[i]);
	free(names);
	free(caps);
}

static void warn_if_mutex_held(struct ts_analyzer *a, const struct ts_fact_set *fset,
			       struct symbol *decl, struct expression *exp,
			       struct expression *mutex_exp, struct ts_sexpr *self_sexpr,
			       struct position loc)
{
	struct ts_cap_expr cp = ts_translate_attr_expr_self(a, mutex_exp, decl, exp, self_sexpr);
	if (ts_cap_is_invalid(&cp)) {
		warn_invalid_lock(a, exp ? exp->pos : loc, NULL);
		return;
	}
	if (ts_cap_should_ignore(&cp))
		return;
	if (ts_fset_find(a, fset, &cp) >= 0) {
		char lock_name[256];
		ts_cap_to_string(&cp, lock_name, sizeof(lock_name));
		ts_warn_fun_excludes_lock(a, cp.cap_kind, sym_name(decl), lock_name, loc, NULL);
	}
}

static struct symbol *get_expr_value_decl(struct expression *e)
{
	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if (e->type == EXPR_IMPLIED_CAST) {
			e = e->cast_expression;
			continue;
		}
		break;
	}
	if (!e || e->ts_is_addrof || e->ts_is_array_decay || e->ts_is_fn_decay)
		return NULL;
	if (e->ts_is_member_deref && expr_ts_member_sym(e))
		return expr_ts_member_sym(e);
	if (e->type == EXPR_PREOP && e->op == '*' && e->ts_is_lval_deref &&
	    e->unop && e->unop->type == EXPR_SYMBOL)
		return e->unop->symbol;
	if (e->type == EXPR_SYMBOL && e->symbol)
		return e->symbol;
	return NULL;
}

static void check_pt_access_depth(struct ts_analyzer *a, const struct ts_fact_set *fset,
				  struct expression *e, enum ts_access_kind ak,
				  enum ts_pok pok, int depth);

static void check_access_depth(struct ts_analyzer *a, const struct ts_fact_set *fset,
			       struct expression *e, enum ts_access_kind ak,
			       enum ts_pok pok, int depth)
{
	if (depth > 64)
		return;
	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if (e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
		    e->type == EXPR_IMPLIED_CAST) {
			e = e->cast_expression;
			continue;
		}
		break;
	}
	if (!e)
		return;

	if (e->type == EXPR_COMMA) {
		check_access_depth(a, fset, e->right, ak, pok, depth + 1);
		return;
	}
	if (e->type == EXPR_CONDITIONAL || e->type == EXPR_SELECT) {
		check_access_depth(a, fset, e->cond_true ? e->cond_true : e->conditional,
				   ak, pok, depth + 1);
		check_access_depth(a, fset, e->cond_false, ak, pok, depth + 1);
		return;
	}

	struct position loc = e->pos;

	/* Bitfield slice over non-member expression */
	if (e->type == EXPR_SLICE && !e->ts_is_member_deref && e->base) {
		check_access_depth(a, fset, e->base, ak, pok, depth + 1);
		return;
	}

	/* Array subscript a[i] */
	if (e->type == EXPR_PREOP && e->op == '*' && e->ts_is_subscript &&
	    e->unop && e->unop->type == EXPR_BINOP && e->unop->op == '+') {
		struct expression *sum = e->unop;
		struct expression *base = sum->left;
		if ((!base || (!is_ptr_type_sym(base->ctype) && !is_array_type_sym(base->ctype))) &&
		    sum->right &&
		    (is_ptr_type_sym(sum->right->ctype) || is_array_type_sym(sum->right->ctype)))
			base = sum->right;
		check_pt_access_depth(a, fset, base, ak, pok, depth + 1);
		return;
	}

	/* Member access s.f or p->f */
	if (e->ts_is_member_deref && expr_ts_orig_base(e)) {
		if (e->ts_is_arrow)
			check_pt_access_depth(a, fset, expr_ts_orig_base(e), ak, pok, depth + 1);
		else
			check_access_depth(a, fset, expr_ts_orig_base(e), ak, pok, depth + 1);
	} else if (e->type == EXPR_PREOP && e->op == '*' && !e->ts_is_lval_deref &&
		   !e->ts_is_addrof && !e->ts_is_array_decay && !e->ts_is_fn_decay) {
		/* Explicit pointer dereference *p */
		check_pt_access_depth(a, fset, e->unop, ak, pok, depth + 1);
		return;
	}

	struct symbol *d = get_expr_value_decl(e);
	if (!d)
		return;
	struct ts_attr *attrs = ts_get_decl_attrs(d);
	if (!attrs)
		return;

	if (ts_attr_list_has(attrs, TS_ATTR_GUARDED_VAR) && ts_fset_is_empty(a, fset))
		warn_no_mutex_held(a, d, pok, ak, loc);

	for (struct ts_attr *at = attrs; at; at = at->next) {
		if (at->kind != TS_ATTR_GUARDED_BY)
			continue;
		unsigned int nargs = expression_list_size(at->args);
		if (ak == TS_AK_WRITTEN || nargs <= 1) {
			struct expression *arg;
			FOR_EACH_PTR(at->args, arg) {
				warn_if_mutex_not_held(a, fset, d, e, ak, arg, pok, NULL, loc);
			} END_FOR_EACH_PTR(arg);
		} else {
			warn_if_any_mutex_not_held_read(a, fset, d, e, at->args, pok, loc);
		}
	}
}

static void check_access(struct ts_analyzer *a, const struct ts_fact_set *fset,
			 struct expression *e, enum ts_access_kind ak, enum ts_pok pok)
{
	check_access_depth(a, fset, e, ak, pok, 0);
}

static void check_pt_access_depth(struct ts_analyzer *a, const struct ts_fact_set *fset,
				  struct expression *e, enum ts_access_kind ak,
				  enum ts_pok pok, int depth)
{
	if (depth > 64)
		return;
	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if (e->ts_is_array_decay && expr_ts_orig_base(e)) {
			check_access_depth(a, fset, expr_ts_orig_base(e), ak, pok, depth + 1);
			return;
		}
		if (e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST ||
		    e->type == EXPR_IMPLIED_CAST) {
			e = e->cast_expression;
			continue;
		}
		break;
	}
	if (!e)
		return;

	if (e->type == EXPR_COMMA) {
		check_pt_access_depth(a, fset, e->right, ak, pok, depth + 1);
		return;
	}
	if (e->type == EXPR_CONDITIONAL || e->type == EXPR_SELECT) {
		check_pt_access_depth(a, fset, e->cond_true ? e->cond_true : e->conditional,
				      ak, pok, depth + 1);
		check_pt_access_depth(a, fset, e->cond_false, ak, pok, depth + 1);
		return;
	}

	if (e->ts_is_addrof && expr_ts_orig_base(e)) {
		check_access_depth(a, fset, expr_ts_orig_base(e), ak, pok, depth + 1);
		return;
	}
	if (e->type == EXPR_PREOP && e->op == '&') {
		check_access_depth(a, fset, e->unop, ak, pok, depth + 1);
		return;
	}

	enum ts_pok pt_pok = TS_POK_VAR_DEREF;
	if (pok == TS_POK_PASS_PTR)
		pt_pok = TS_POK_PT_PASS_PTR;
	else if (pok == TS_POK_RETURN_PTR)
		pt_pok = TS_POK_PT_RETURN_PTR;

	struct symbol *d = get_expr_value_decl(e);
	if (!d)
		return;
	struct ts_attr *attrs = ts_get_decl_attrs(d);
	if (!attrs)
		return;

	if (ts_attr_list_has(attrs, TS_ATTR_PT_GUARDED_VAR) && ts_fset_is_empty(a, fset))
		warn_no_mutex_held(a, d, pt_pok, ak, e->pos);

	for (struct ts_attr *at = attrs; at; at = at->next) {
		if (at->kind != TS_ATTR_PT_GUARDED_BY)
			continue;
		unsigned int nargs = expression_list_size(at->args);
		if (ak == TS_AK_WRITTEN || nargs <= 1) {
			struct expression *arg;
			FOR_EACH_PTR(at->args, arg) {
				warn_if_mutex_not_held(a, fset, d, e, ak, arg, pt_pok, NULL, e->pos);
			} END_FOR_EACH_PTR(arg);
		} else {
			warn_if_any_mutex_not_held_read(a, fset, d, e, at->args, pt_pok, e->pos);
		}
	}
}

void ts_check_pt_access(struct ts_analyzer *a, const struct ts_fact_set *fset,
			struct expression *e, enum ts_access_kind ak, enum ts_pok pok)
{
	check_pt_access_depth(a, fset, e, ak, pok, 0);
}

/* ========================================================================
 * BuildLockset: Per-Block Lockset Construction
 * ======================================================================== */

struct ts_lockset_builder {
	struct ts_analyzer *a;
	struct ts_fact_set fset;
	const struct ts_fact_set *fn_exit_fset;
	unsigned int block_id;
	unsigned int upd_idx;
	unsigned int pre_ctx;
	unsigned int post_ctx;
};

static void lb_set_lookup_ctx(struct ts_lockset_builder *lb, unsigned int ctx_id)
{
	if (!(lb->a->cur_fn
	      ? diag_is_enabled(lb->a->cur_fn->pos, DIAG_TS_BETA, Wthread_safety_beta)
	      : Wthread_safety_beta))
		return;
	lb->a->use_var_lookup = true;
	lb->a->lookup_ctx = ctx_id;
	lb->a->lookup_ctx_ptr = NULL;
}

static void lb_move_ctx(struct ts_lockset_builder *lb, const void *node)
{
	lb->pre_ctx = lb->post_ctx;
	if (node)
		lb->post_ctx = ts_vmap_next_ctx(lb->a, lb->block_id, &lb->upd_idx,
						node, lb->post_ctx);
	lb_set_lookup_ctx(lb, lb->post_ctx);
}

static void lb_examine_arguments(struct ts_lockset_builder *lb, struct expression *call)
{
	if (ts_is_unevaluated_builtin_call(call))
		return;
	struct symbol *callee = ts_get_direct_callee(call);
	if (!callee)
		return;
	if (ts_attr_list_has(ts_get_decl_attrs(callee), TS_ATTR_NO_THREAD_SAFETY_ANALYSIS))
		return;
	struct symbol *fn_t = ts_get_callable_fn(callee);
	if (!fn_t || !fn_t->arguments)
		return;

	int nparams = symbol_list_size(fn_t->arguments);
	int idx = 0;
	struct expression *arg;
	FOR_EACH_PTR(call->args, arg) {
		if (idx >= nparams)
			break;
		struct symbol *param = ptr_list_nth(fn_t->arguments, idx);
		if (param && is_ptr_type_sym(param))
			ts_check_pt_access(lb->a, &lb->fset, arg, TS_AK_READ, TS_POK_PASS_PTR);
		idx++;
	} END_FOR_EACH_PTR(arg);
}

static unsigned int lb_compute_acq_ctx(struct ts_lockset_builder *lb,
				       struct expression *exp, struct symbol *decl,
				       struct symbol *self_var)
{
	struct ts_analyzer *a = lb->a;
	unsigned int acq_ctx = lb->pre_ctx;

	if (exp && exp->type == EXPR_CALL) {
		struct symbol **inv = NULL;
		unsigned int ninv = 0;
		collect_invalidated_call_args(a, lb->pre_ctx, exp, &inv, &ninv);
		for (unsigned int k = 0; k < ninv; k++) {
			unsigned int post_id = 0;
			struct symbol *cv = ts_canonical_sym(inv[k]);
			if (vmap_ctx_find(&a->vmap, lb->post_ctx, cv, &post_id))
				acq_ctx = vmap_ctx_set_rec(&a->vmap, acq_ctx, cv, post_id);
			else
				acq_ctx = ts_vmap_clear_def_if_set(a, inv[k], acq_ctx);
		}
		free(inv);
	} else if (!exp && self_var && cleanup_param0_may_modify(decl)) {
		unsigned int post_id = 0;
		struct symbol *cv = ts_canonical_sym(self_var);
		if (vmap_ctx_find(&a->vmap, lb->post_ctx, cv, &post_id))
			acq_ctx = vmap_ctx_set_rec(&a->vmap, acq_ctx, cv, post_id);
		else
			acq_ctx = ts_vmap_clear_def_if_set(a, self_var, acq_ctx);
	}
	return acq_ctx;
}

static void lb_handle_call(struct ts_lockset_builder *lb, const void *ctx_key,
			   struct expression *exp, struct symbol *decl,
			   struct ts_sexpr *self_sexpr, struct symbol *self_var,
			   struct position loc)
{
	struct ts_analyzer *a = lb->a;

	lb_move_ctx(lb, ctx_key);
	lb_set_lookup_ctx(lb, lb->pre_ctx);

	if (exp && !loc.line)
		loc = exp->pos;

	struct ts_cap_expr *excl_add = NULL, *sh_add = NULL;
	struct ts_cap_expr *excl_rem = NULL, *sh_rem = NULL, *gen_rem = NULL;
	unsigned int n_ea = 0, n_sa = 0, n_er = 0, n_sr = 0, n_gr = 0;
	unsigned int acq_ctx = lb->pre_ctx;
	struct ts_sexpr *acq_self_se = self_sexpr;
	bool acq_ctx_ready = false;

	for (struct ts_attr *at = ts_get_decl_attrs(decl); at; at = at->next) {
		switch (at->kind) {
		case TS_ATTR_ACQUIRE_CAPABILITY:
		case TS_ATTR_ACQUIRE_SHARED_CAPABILITY:
			if (!acq_ctx_ready) {
				acq_ctx_ready = true;
				acq_ctx = lb_compute_acq_ctx(lb, exp, decl, self_var);
				if (!exp && self_var) {
					lb_set_lookup_ctx(lb, acq_ctx);
					acq_self_se = ts_translate_var_sexpr(a, self_var);
				}
			}
			lb_set_lookup_ctx(lb, acq_ctx);
			if (at->is_shared)
				ts_get_attr_caps_self(a, at, exp, decl, acq_self_se, &sh_add, &n_sa);
			else
				ts_get_attr_caps_self(a, at, exp, decl, acq_self_se, &excl_add, &n_ea);
			lb_set_lookup_ctx(lb, lb->pre_ctx);
			break;

		case TS_ATTR_ASSERT_CAPABILITY:
		case TS_ATTR_ASSERT_SHARED_CAPABILITY: {
			if (!acq_ctx_ready) {
				acq_ctx_ready = true;
				acq_ctx = lb_compute_acq_ctx(lb, exp, decl, self_var);
				if (!exp && self_var) {
					lb_set_lookup_ctx(lb, acq_ctx);
					acq_self_se = ts_translate_var_sexpr(a, self_var);
				}
			}
			lb_set_lookup_ctx(lb, acq_ctx);
			struct ts_cap_expr *alocks = NULL;
			unsigned int n_al = 0;
			ts_get_attr_caps_self(a, at, exp, decl, acq_self_se, &alocks, &n_al);
			for (unsigned int i = 0; i < n_al; i++) {
				unsigned int fid = ts_fact_create(a, alocks[i],
					at->is_shared ? TS_LK_SHARED : TS_LK_EXCLUSIVE,
					loc, TS_FS_ASSERTED, 0);
				ts_add_lock(a, &lb->fset, fid, false, NULL);
			}
			free(alocks);
			lb_set_lookup_ctx(lb, lb->pre_ctx);
			break;
		}

		case TS_ATTR_RELEASE_CAPABILITY:
		case TS_ATTR_RELEASE_SHARED_CAPABILITY:
		case TS_ATTR_RELEASE_GENERIC_CAPABILITY:
			if (at->is_generic)
				ts_get_attr_caps_self(a, at, exp, decl, self_sexpr, &gen_rem, &n_gr);
			else if (at->is_shared)
				ts_get_attr_caps_self(a, at, exp, decl, self_sexpr, &sh_rem, &n_sr);
			else
				ts_get_attr_caps_self(a, at, exp, decl, self_sexpr, &excl_rem, &n_er);
			break;

		case TS_ATTR_REQUIRES_CAPABILITY:
		case TS_ATTR_REQUIRES_SHARED_CAPABILITY: {
			struct expression *arg;
			FOR_EACH_PTR(at->args, arg) {
				warn_if_mutex_not_held(a, &lb->fset, decl, exp,
						       at->is_shared ? TS_AK_READ : TS_AK_WRITTEN,
						       arg, TS_POK_FUNC_CALL, self_sexpr, loc);
			} END_FOR_EACH_PTR(arg);
			break;
		}

		case TS_ATTR_LOCKS_EXCLUDED: {
			struct expression *arg;
			FOR_EACH_PTR(at->args, arg) {
				warn_if_mutex_held(a, &lb->fset, decl, exp, arg, self_sexpr, loc);
			} END_FOR_EACH_PTR(arg);
			break;
		}

		default:
			break;
		}
	}

	/* Remove locks first (allows lock upgrade/downgrade), then add */
	for (unsigned int i = 0; i < n_er; i++)
		ts_remove_lock(a, &lb->fset, &excl_rem[i], TS_LK_EXCLUSIVE, loc, NULL);
	for (unsigned int i = 0; i < n_sr; i++)
		ts_remove_lock(a, &lb->fset, &sh_rem[i], TS_LK_SHARED, loc, NULL);
	for (unsigned int i = 0; i < n_gr; i++)
		ts_remove_lock(a, &lb->fset, &gen_rem[i], TS_LK_GENERIC, loc, NULL);

	for (unsigned int i = 0; i < n_ea; i++) {
		unsigned int fid = ts_fact_create(a, excl_add[i], TS_LK_EXCLUSIVE,
						  loc, TS_FS_ACQUIRED, 0);
		ts_add_lock(a, &lb->fset, fid, false, NULL);
	}
	for (unsigned int i = 0; i < n_sa; i++) {
		unsigned int fid = ts_fact_create(a, sh_add[i], TS_LK_SHARED,
						  loc, TS_FS_ACQUIRED, 0);
		ts_add_lock(a, &lb->fset, fid, false, NULL);
	}

	free(excl_add);
	free(sh_add);
	free(excl_rem);
	free(sh_rem);
	free(gen_rem);

	lb_set_lookup_ctx(lb, lb->post_ctx);
}

/* Determine whether an lvalue expression undergoes lvalue-to-rvalue read */
static bool is_lval_read_expr_impl(const struct ts_cfg *cfg, struct expression *e,
				   bool include_discarded)
{
	if (!e || e->ts_is_addrof || e->ts_is_array_decay || e->ts_is_fn_decay)
		return false;

	bool is_lval = false;
	if (e->type == EXPR_PREOP && e->op == '*')
		is_lval = true;
	else if (e->type == EXPR_SLICE)
		is_lval = true;
	if (!is_lval)
		return false;

	/* Functions and arrays do not undergo lvalue-to-rvalue conversion */
	struct symbol *bt = unwrap_node_type(e->ctype);
	if (!bt || bt->type == SYM_FN || bt->type == SYM_ARRAY)
		return false;

	/* Compound literals have anonymous symbols with initializer; not guarded vars */
	if (e->type == EXPR_PREOP && e->op == '*' && e->ts_is_lval_deref &&
	    e->unop && e->unop->type == EXPR_SYMBOL && e->unop->symbol &&
	    !e->unop->symbol->ident)
		return false;

	/* Unary '+' performs lvalue-to-rvalue conversion even when result is discarded */
	if (e->ts_is_unary_plus)
		return true;

	bool read_if_discarded = include_discarded ||
				 (e->ctype && (e->ctype->ctype.modifiers & MOD_VOLATILE));
	bool through_stmt_expr = false;
	const void *child = e;

	for (int guard = 0; guard < 64; guard++) {
		bool p_is_stmt = false;
		void *p = ts_cfg_get_parent(cfg, child, &p_is_stmt);
		if (!p)
			return read_if_discarded;

		if (p_is_stmt) {
			struct statement *ps = p;
			if (ps->type == STMT_EXPRESSION && ps->expression == child) {
				struct statement *cur_s = ps;
				bool found_stmt_expr = false;
				for (int lg = 0; lg < 16; lg++) {
					bool gp_is_stmt = false;
					void *gp = ts_cfg_get_parent(cfg, cur_s, &gp_is_stmt);
					if (!gp_is_stmt || !gp)
						break;
					struct statement *gps = gp;
					if (gps->type == STMT_LABEL && gps->label_statement == cur_s) {
						cur_s = gps;
						continue;
					}
					if (gps->type == STMT_CASE && gps->case_statement == cur_s) {
						cur_s = gps;
						continue;
					}
					if (gps->type == STMT_COMPOUND && gps->stmts &&
					    last_ptr_list((struct ptr_list *)gps->stmts) == cur_s) {
						bool ggp_is_stmt = false;
						void *ggp = ts_cfg_get_parent(cfg, gps, &ggp_is_stmt);
						if (!ggp_is_stmt && ggp &&
						    ((struct expression *)ggp)->type == EXPR_STATEMENT) {
							child = ggp;
							through_stmt_expr = true;
							found_stmt_expr = true;
						}
					}
					break;
				}
				if (found_stmt_expr)
					continue;
				return read_if_discarded;
			}
			if (ps->type == STMT_ASM) {
				struct asm_operand *op;
				FOR_EACH_PTR(ps->asm_outputs, op) {
					if (op->expr == child)
						return false;
				} END_FOR_EACH_PTR(op);
			}
			return true;
		}

		struct expression *pe = p;
		if (pe->type == EXPR_PREOP && pe->op == '(') {
			child = pe;
			continue;
		}
		if (pe->type == EXPR_IMPLIED_CAST) {
			if (pe->ts_is_unary_plus)
				return true;
			child = pe;
			continue;
		}
		if (!through_stmt_expr) {
			if (pe->ts_is_addrof && expr_ts_orig_base(pe) == child)
				return false;
			if (pe->type == EXPR_PREOP && pe->op == '&' && pe->unop == child)
				return false;
			if ((pe->ts_is_array_decay || pe->ts_is_fn_decay) && expr_ts_orig_base(pe) == child)
				return false;
			if (pe->ts_is_member_deref && !pe->ts_is_arrow && expr_ts_orig_base(pe) == child)
				return false;
			if (pe->type == EXPR_SLICE && !pe->ts_is_member_deref && pe->base == child)
				return false;
			if (pe->type == EXPR_ASSIGNMENT && pe->left == child)
				return false;
			if ((pe->type == EXPR_PREOP || pe->type == EXPR_POSTOP) &&
			    (pe->op == SPECIAL_INCREMENT || pe->op == SPECIAL_DECREMENT) &&
			    pe->unop == child)
				return false;
		}
		if ((pe->type == EXPR_CAST || pe->type == EXPR_FORCE_CAST) &&
		    is_void_type_sym(pe->ctype))
			return read_if_discarded;
		if (pe->type == EXPR_COMMA) {
			if (pe->left == child)
				return read_if_discarded;
			if (pe->ts_is_unary_plus)
				return true;
			child = pe;
			continue;
		}
		if (pe->type == EXPR_CONDITIONAL || pe->type == EXPR_SELECT) {
			if (pe->conditional == child || pe->ts_is_unary_plus)
				return true;
			child = pe;
			continue;
		}
		return true;
	}
	return true;
}

bool ts_is_lval_read_expr(const struct ts_cfg *cfg, struct expression *e)
{
	return is_lval_read_expr_impl(cfg, e, false);
}

static void lb_visit_elem(struct ts_lockset_builder *lb, const struct ts_cfg_elem *el,
			  struct statement **visited_ret)
{
	struct ts_analyzer *a = lb->a;

	if (el->kind == TS_ELEM_CLEANUP) {
		struct symbol *var = el->decl;
		struct expression *call_expr = NULL;
		struct symbol *callee;

		if (var && ts_cfg_is_unevaluated(a->cfg, var))
			return;
		callee = unwrap_cleanup_callee(el->expr, &call_expr);
		if (a->verifier && !*visited_ret)
			ts_verifier_handle_cleanup(a->verifier, el, &lb->fset);
		if (callee && var) {
			if (a->verifier && *visited_ret)
				ts_verifier_add_returned_trylock_caps(a->verifier, *visited_ret,
								      callee, var, &lb->fset);
			struct ts_sexpr *self_se = call_expr ? NULL : ts_translate_var_sexpr(a, var);
			lb_handle_call(lb, el, call_expr, callee, self_se,
				       call_expr ? NULL : var, var->pos);
		} else {
			lb_move_ctx(lb, el);
		}
		if (a->verifier)
			ts_verifier_advance_ctx(a->verifier, el);
		return;
	}

	const void *key = elem_ctx_key(el);
	if (key && ts_cfg_is_unevaluated(a->cfg, key))
		return;

	if (a->verifier)
		ts_verifier_handle_elem(a->verifier, el, &lb->fset);

	if (el->kind == TS_ELEM_DECL) {
		lb_move_ctx(lb, el->decl);
		return;
	}

	if (el->kind == TS_ELEM_STMT && el->stmt) {
		if (el->stmt->type == STMT_ASM) {
			struct asm_operand *op;
			FOR_EACH_PTR(el->stmt->asm_inputs, op) {
				if (op->is_memory && op->expr && op->expr->ts_is_addrof &&
				    expr_ts_orig_base(op->expr))
					check_access(a, &lb->fset, expr_ts_orig_base(op->expr),
						     TS_AK_READ, TS_POK_VAR_ACCESS);
			} END_FOR_EACH_PTR(op);
			FOR_EACH_PTR(el->stmt->asm_outputs, op) {
				struct expression *oe = op->expr;
				if (op->is_memory && oe && oe->ts_is_addrof && expr_ts_orig_base(oe))
					oe = expr_ts_orig_base(oe);
				check_access(a, &lb->fset, oe, TS_AK_WRITTEN, TS_POK_VAR_ACCESS);
			} END_FOR_EACH_PTR(op);
			lb_move_ctx(lb, el->stmt);
			return;
		}
		if (el->stmt->type == STMT_RETURN) {
			*visited_ret = el->stmt;
			if (el->stmt->ret_value && a->cur_fn && !a->verifier) {
				struct symbol *fn_t = ts_get_callable_fn(a->cur_fn);
				struct symbol *ret_t = fn_t ? fn_t->ctype.base_type : NULL;
				if (ret_t && is_ptr_type_sym(ret_t)) {
					enum ts_access_kind ak = is_const_pointee_sym(ret_t)
									 ? TS_AK_READ : TS_AK_WRITTEN;
					ts_check_pt_access(a, lb->fn_exit_fset,
							   el->stmt->ret_value,
							   ak, TS_POK_RETURN_PTR);
				}
			}
			return;
		}
		return;
	}

	if (el->kind != TS_ELEM_EXPR || !el->expr)
		return;

	struct expression *e = el->expr;
	if (e->ts_is_addrof || e->ts_is_array_decay || e->ts_is_fn_decay)
		return;

	if (e->type == EXPR_ASSIGNMENT) {
		check_access(a, &lb->fset, e->left, TS_AK_WRITTEN, TS_POK_VAR_ACCESS);
		lb_move_ctx(lb, e);
		return;
	}

	if ((e->type == EXPR_PREOP || e->type == EXPR_POSTOP) &&
	    (e->op == SPECIAL_INCREMENT || e->op == SPECIAL_DECREMENT)) {
		check_access(a, &lb->fset, e->unop, TS_AK_WRITTEN, TS_POK_VAR_ACCESS);
		lb_move_ctx(lb, e);
		return;
	}

	if (e->type == EXPR_CALL) {
		lb_examine_arguments(lb, e);
		struct symbol *callee = ts_get_call_decl(e);
		if (callee)
			lb_handle_call(lb, e, e, callee, NULL, NULL, (struct position){ 0 });
		else
			lb_move_ctx(lb, e);
		return;
	}

	if ((e->type == EXPR_CAST || e->type == EXPR_FORCE_CAST) && e->cast_type) {
		struct expression_list *vlas = NULL;
		ts_collect_type_vla_exprs(e->cast_type, true, &vlas);
		if (vlas) {
			free_ptr_list(&vlas);
			lb_move_ctx(lb, e);
		}
	}

	if (is_lval_read_expr_impl(a->cfg, e, true))
		check_access(a, &lb->fset, e, TS_AK_READ, TS_POK_VAR_ACCESS);
}

/* ========================================================================
 * Main Function Analysis Driver (run_analysis)
 * ======================================================================== */

static bool compute_entry_lockset(struct ts_analyzer *a, struct symbol *fn_sym,
				  struct ts_fact_set *init_set,
				  struct ts_cap_expr **excl_acq, unsigned int *n_ea,
				  struct ts_cap_expr **sh_acq, unsigned int *n_sa,
				  struct ts_cap_expr **locks_rel, unsigned int *n_rel,
				  struct ts_trylock_exit_spec **specs, unsigned int *n_specs,
				  struct ts_domain *ret_dom, bool *unmodeled_try,
				  bool *unmodeled_try_wildcard,
				  struct ts_cap_expr **unmodeled_try_caps,
				  unsigned int *nr_unmodeled_try_caps)
{
	struct ts_cap_expr *excl_add = NULL, *sh_add = NULL;
	unsigned int n_eadd = 0, n_sadd = 0;
	struct position last_loc = fn_sym->pos;

	for (struct ts_attr *at = ts_get_decl_attrs(fn_sym); at; at = at->next) {
		last_loc = at->pos;
		switch (at->kind) {
		case TS_ATTR_REQUIRES_CAPABILITY:
		case TS_ATTR_REQUIRES_SHARED_CAPABILITY:
			if (at->is_shared)
				ts_get_attr_caps(a, at, NULL, fn_sym, &sh_add, &n_sadd);
			else
				ts_get_attr_caps(a, at, NULL, fn_sym, &excl_add, &n_eadd);
			break;

		case TS_ATTR_RELEASE_CAPABILITY:
		case TS_ATTR_RELEASE_SHARED_CAPABILITY:
		case TS_ATTR_RELEASE_GENERIC_CAPABILITY:
			if (!at->args) {
				free(excl_add);
				free(sh_add);
				return false;
			}
			if (at->is_shared)
				ts_get_attr_caps(a, at, NULL, fn_sym, &sh_add, &n_sadd);
			else
				ts_get_attr_caps(a, at, NULL, fn_sym, &excl_add, &n_eadd);
			ts_get_attr_caps(a, at, NULL, fn_sym, locks_rel, n_rel);
			break;

		case TS_ATTR_ACQUIRE_CAPABILITY:
		case TS_ATTR_ACQUIRE_SHARED_CAPABILITY:
			if (!at->args) {
				free(excl_add);
				free(sh_add);
				return false;
			}
			if (at->is_shared)
				ts_get_attr_caps(a, at, NULL, fn_sym, sh_acq, n_sa);
			else
				ts_get_attr_caps(a, at, NULL, fn_sym, excl_acq, n_ea);
			break;

		case TS_ATTR_TRY_ACQUIRE_CAPABILITY:
		case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY:
		case TS_ATTR_TRY_ACQUIRE_CAPABILITY_RANGE:
		case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE:
			if (!at->args || !diag_is_enabled(fn_sym->pos, DIAG_TS_BETA, Wthread_safety_beta)) {
				free(excl_add);
				free(sh_add);
				return false;
			}
			if (!ts_add_trylock_exit_specs(a, at, fn_sym, specs, n_specs, ret_dom))
				*unmodeled_try = true;
			break;

		default:
			break;
		}
	}

	if (*unmodeled_try) {
		for (unsigned int i = 0; i < *n_specs; i++)
			ts_rs_free(&(*specs)[i].success_set);
		free(*specs);
		*specs = NULL;
		*n_specs = 0;

		for (struct ts_attr *at = ts_get_decl_attrs(fn_sym);
		     at && !*unmodeled_try_wildcard; at = at->next) {
			if (!ts_is_trylock_attr(at))
				continue;
			struct expression_list *args = (struct expression_list *)at->args;
			struct expression *arg;
			FOR_EACH_PTR(args, arg) {
				struct ts_cap_expr cp =
					ts_translate_attr_expr_self(a, arg, fn_sym, NULL, NULL);
				if (ts_cap_is_invalid(&cp) || ts_cap_is_universal(&cp) ||
				    ts_cap_should_ignore(&cp)) {
					*unmodeled_try_wildcard = true;
					break;
				}
				cap_vec_push_nodup(unmodeled_try_caps, nr_unmodeled_try_caps, cp);
			} END_FOR_EACH_PTR(arg);
		}
	}

	for (unsigned int i = 0; i < n_eadd; i++) {
		unsigned int fid = ts_fact_create(a, excl_add[i], TS_LK_EXCLUSIVE,
						  last_loc, TS_FS_DECLARED, 0);
		ts_add_lock(a, init_set, fid, true, NULL);
	}
	for (unsigned int i = 0; i < n_sadd; i++) {
		unsigned int fid = ts_fact_create(a, sh_add[i], TS_LK_SHARED,
						  last_loc, TS_FS_DECLARED, 0);
		ts_add_lock(a, init_set, fid, true, NULL);
	}
	free(excl_add);
	free(sh_add);
	return true;
}

static void expected_exit_add_acq(struct ts_analyzer *a, struct ts_fact_set *expected,
				  struct ts_cap_expr cap, enum ts_lock_kind lk,
				  struct position loc)
{
	int existing = ts_fset_find(a, expected, &cap);
	if (existing >= 0) {
		const struct ts_fact *ef = &a->facts[expected->ids[existing]];
		if (ef->cap.reentrant && ef->kind == lk) {
			unsigned int nfid = ts_fact_create(a, ef->cap, lk, loc,
							   TS_FS_ACQUIRED, ef->depth + 1);
			ts_fset_replace(expected, existing, nfid);
		} else if (ef->kind == TS_LK_SHARED && lk == TS_LK_EXCLUSIVE) {
			unsigned int nfid = ts_fact_create(a, ef->cap, lk, loc,
							   TS_FS_ACQUIRED, ef->depth);
			ts_fset_replace(expected, existing, nfid);
		}
		return;
	}
	unsigned int fid = ts_fact_create(a, cap, lk, loc, TS_FS_ACQUIRED, 0);
	ts_fset_add_id(expected, fid);
}

static struct ts_fact_set compute_expected_exit_set(struct ts_analyzer *a, struct symbol *fn_sym,
						    const struct ts_fact_set *entry_set,
						    struct ts_cap_expr *excl_acq, unsigned int n_ea,
						    struct ts_cap_expr *sh_acq, unsigned int n_sa,
						    struct ts_cap_expr *locks_rel, unsigned int n_rel)
{
	struct ts_fact_set expected = ts_fset_clone(entry_set);

	for (unsigned int i = 0; i < n_rel; i++)
		ts_fset_remove(a, &expected, &locks_rel[i]);
	for (unsigned int i = 0; i < n_ea; i++)
		expected_exit_add_acq(a, &expected, excl_acq[i], TS_LK_EXCLUSIVE, fn_sym->pos);
	for (unsigned int i = 0; i < n_sa; i++)
		expected_exit_add_acq(a, &expected, sh_acq[i], TS_LK_SHARED, fn_sym->pos);

	return expected;
}

static void record_last_cond_block(struct ts_analyzer *a, struct expression *call,
				   struct ts_cfg_block *bb, bool in_loop)
{
	for (unsigned int i = 0; i < a->nr_last_conds; i++) {
		if (a->last_cond_calls[i] == call) {
			a->last_cond_blocks[i] = bb;
			if (in_loop)
				a->last_cond_in_loop[i] = true;
			return;
		}
	}
	if (a->nr_last_conds == a->cap_last_conds) {
		a->cap_last_conds = a->cap_last_conds ? a->cap_last_conds * 2 : 8;
		a->last_cond_calls = ts_xrealloc(a->last_cond_calls,
					     a->cap_last_conds * sizeof(*a->last_cond_calls));
		a->last_cond_blocks = ts_xrealloc(a->last_cond_blocks,
					      a->cap_last_conds * sizeof(*a->last_cond_blocks));
		a->last_cond_in_loop = ts_xrealloc(a->last_cond_in_loop,
					       a->cap_last_conds * sizeof(*a->last_cond_in_loop));
	}
	a->last_cond_calls[a->nr_last_conds] = call;
	a->last_cond_blocks[a->nr_last_conds] = bb;
	a->last_cond_in_loop[a->nr_last_conds] = in_loop;
	a->nr_last_conds++;
}

static bool block_executes_call(const struct ts_cfg_block *bb, const struct expression *call)
{
	for (unsigned int i = 0; i < bb->nr_elems; i++) {
		if (bb->elems[i].kind == TS_ELEM_EXPR && bb->elems[i].expr == call)
			return true;
	}
	return false;
}

static bool cfg_block_reaches_self_without_call(const struct ts_cfg *cfg,
						const struct ts_cfg_block *start,
						const struct expression *call)
{
	unsigned int n = cfg->nr_blocks;
	bool *seen = ts_xcalloc(n, sizeof(bool));
	struct ts_cfg_block **q = ts_xmalloc(n * sizeof(*q));
	unsigned int head = 0, tail = 0;

	for (unsigned int si = 0; si < start->nr_succs; si++) {
		struct ts_cfg_block *s = start->succs[si];
		if (!s || s->id >= n || seen[s->id])
			continue;
		if (s == start) {
			free(seen);
			free(q);
			return !block_executes_call(start, call);
		}
		if (block_executes_call(s, call))
			continue;
		seen[s->id] = true;
		q[tail++] = s;
	}
	bool reached = false;
	while (head < tail) {
		struct ts_cfg_block *u = q[head++];
		for (unsigned int si = 0; si < u->nr_succs; si++) {
			struct ts_cfg_block *s = u->succs[si];
			if (!s || s->id >= n)
				continue;
			if (s == start) {
				if (!block_executes_call(start, call))
					reached = true;
				goto out;
			}
			if (seen[s->id] || block_executes_call(s, call))
				continue;
			seen[s->id] = true;
			q[tail++] = s;
		}
	}
out:
	free(seen);
	free(q);
	return reached;
}

static bool cfg_reaches_cond_without_call(const struct ts_cfg *cfg,
					  const struct ts_cfg_block *start,
					  const struct expression *call,
					  struct expression *const *cond_calls,
					  struct ts_cfg_block *const *cond_blocks,
					  unsigned int nr_conds)
{
	if (!start || block_executes_call(start, call))
		return false;
	unsigned int n = cfg->nr_blocks;
	bool *seen = ts_xcalloc(n, sizeof(bool));
	const struct ts_cfg_block **q = ts_xmalloc(n * sizeof(*q));
	unsigned int head = 0, tail = 0;

	seen[start->id] = true;
	q[tail++] = start;
	bool reached = false;

	while (head < tail) {
		const struct ts_cfg_block *u = q[head++];
		for (unsigned int ci = 0; ci < nr_conds; ci++) {
			if (cond_calls[ci] == call && cond_blocks[ci] == u) {
				reached = true;
				goto out;
			}
		}
		for (unsigned int si = 0; si < u->nr_succs; si++) {
			const struct ts_cfg_block *s = u->succs[si];
			if (!s || s->id >= n || seen[s->id] || block_executes_call(s, call))
				continue;
			seen[s->id] = true;
			q[tail++] = s;
		}
	}
out:
	free(seen);
	free(q);
	return reached;
}

static bool is_loop_cond_call_main(const struct ts_analyzer *a, struct expression *call)
{
	for (unsigned int i = 0; i < a->nr_last_conds; i++) {
		if (a->last_cond_calls[i] == call)
			return a->last_cond_in_loop && a->last_cond_in_loop[i];
	}
	return false;
}

static bool seed_pending_consumed(struct ts_pending_list *dst, const struct ts_pending_trylock *src)
{
	if (!src || src->nr_may_consumed == 0)
		return false;
	for (unsigned int i = 0; i < dst->nr; i++) {
		if (dst->items[i].call != src->call)
			continue;
		struct ts_pending_trylock *d = &dst->items[i];
		bool changed = false;
		for (unsigned int k = 0; k < src->nr_may_consumed; k++) {
			const struct ts_attr *at = src->may_consumed[k].attr;
			unsigned int ci = src->may_consumed[k].cap_idx;
			bool found = false;
			for (unsigned int j = 0; j < d->nr_may_consumed; j++) {
				if (d->may_consumed[j].attr == at && d->may_consumed[j].cap_idx == ci) {
					struct ts_range_set u =
						ts_rs_union(&d->may_consumed[j].values,
							    &src->may_consumed[k].values);
					ts_rs_widen(&u, TS_MAX_STATE_RANGE_INTERVALS);
					if (!ts_rs_eq(&u, &d->may_consumed[j].values)) {
						ts_rs_free(&d->may_consumed[j].values);
						d->may_consumed[j].values = u;
						changed = true;
					} else {
						ts_rs_free(&u);
					}
					found = true;
					break;
				}
			}
			if (!found) {
				d->may_consumed = ts_pow2_grow_buf(d->may_consumed, d->nr_may_consumed,
								   sizeof(*d->may_consumed));
				d->may_consumed[d->nr_may_consumed].attr = at;
				d->may_consumed[d->nr_may_consumed].cap_idx = ci;
				d->may_consumed[d->nr_may_consumed].values =
					ts_rs_clone(&src->may_consumed[k].values);
				ts_rs_widen(&d->may_consumed[d->nr_may_consumed].values,
					    TS_MAX_STATE_RANGE_INTERVALS);
				d->nr_may_consumed++;
				changed = true;
			}
		}
		return changed;
	}
	struct ts_pending_trylock item = {
		.call = src->call,
		.call_ctx = src->call_ctx,
		.dom = src->dom,
		.values = ts_rs_full(&src->dom),
		.nr_may_consumed = src->nr_may_consumed,
	};
	item.may_consumed = ts_xmalloc(ts_pow2_cap(src->nr_may_consumed) * sizeof(*item.may_consumed));
	for (unsigned int k = 0; k < src->nr_may_consumed; k++) {
		item.may_consumed[k].attr = src->may_consumed[k].attr;
		item.may_consumed[k].cap_idx = src->may_consumed[k].cap_idx;
		item.may_consumed[k].values = ts_rs_clone(&src->may_consumed[k].values);
		ts_rs_widen(&item.may_consumed[k].values, TS_MAX_STATE_RANGE_INTERVALS);
	}
	if (dst->nr == dst->cap) {
		dst->cap = dst->cap ? dst->cap * 2 : 4;
		dst->items = ts_xrealloc(dst->items, dst->cap * sizeof(*dst->items));
	}
	dst->items[dst->nr++] = item;
	return true;
}

struct ts_ptr_set {
	const void **slots;
	unsigned int nr;
	unsigned int cap;
};

static bool ptr_set_insert(struct ts_ptr_set *s, const void *ptr)
{
	if (!ptr)
		return false;
	if (!s->cap || s->nr * 2 >= s->cap) {
		unsigned int ncap = s->cap ? s->cap * 2 : 64;
		const void **ns = ts_xcalloc(ncap, sizeof(*ns));
		unsigned int mask = ncap - 1;
		for (unsigned int i = 0; i < s->cap; i++) {
			if (!s->slots[i])
				continue;
			uint64_t x = (uintptr_t)s->slots[i];
			x ^= x >> 17;
			x *= 0xbf58476d1ce4e5b9ULL;
			x ^= x >> 31;
			size_t h = (size_t)x & mask;
			while (ns[h])
				h = (h + 1) & mask;
			ns[h] = s->slots[i];
		}
		free(s->slots);
		s->slots = ns;
		s->cap = ncap;
	}
	uint64_t x = (uintptr_t)ptr;
	x ^= x >> 17;
	x *= 0xbf58476d1ce4e5b9ULL;
	x ^= x >> 31;
	size_t mask = s->cap - 1;
	size_t h = (size_t)x & mask;
	while (s->slots[h]) {
		if (s->slots[h] == ptr)
			return false;
		h = (h + 1) & mask;
	}
	s->slots[h] = ptr;
	s->nr++;
	return true;
}

static bool ptr_set_has(const struct ts_ptr_set *s, const void *ptr)
{
	uint64_t x = (uintptr_t)ptr;
	size_t mask, h;

	if (!s->cap)
		return false;
	x ^= x >> 17;
	x *= 0xbf58476d1ce4e5b9ULL;
	x ^= x >> 31;
	mask = s->cap - 1;
	for (h = (size_t)x & mask; s->slots[h]; h = (h + 1) & mask) {
		if (s->slots[h] == ptr)
			return true;
	}
	return false;
}

/*
 * The walks below decide per function whether a pragma enabled the analysis
 * anywhere in what the function refers to. Without a cache every function
 * would walk the same struct graph again. A walk that ran to completion
 * without finding anything proves that all records it visited are "plain";
 * those are remembered for the rest of the translation unit.
 */
static struct ts_ptr_set ts_plain_records;
static struct symbol **ts_walk_records;
static unsigned int ts_nr_walk_records, ts_walk_records_cap;
static bool ts_walk_truncated;

static bool ts_walk_too_deep(unsigned int depth)
{
	if (depth < 1024)
		return false;
	ts_walk_truncated = true;
	return true;
}

static void ts_walk_begin(void)
{
	ts_nr_walk_records = 0;
	ts_walk_truncated = false;
}

static void ts_walk_end(bool found)
{
	if (!found && !ts_walk_truncated) {
		for (unsigned int i = 0; i < ts_nr_walk_records; i++)
			ptr_set_insert(&ts_plain_records, ts_walk_records[i]);
	}
	ts_nr_walk_records = 0;
}

static void ts_plain_records_reset(void)
{
	free(ts_plain_records.slots);
	memset(&ts_plain_records, 0, sizeof(ts_plain_records));
}

static bool decl_has_ts_analysis(struct symbol *d, unsigned int depth, struct ts_ptr_set *vis);
static bool stmt_has_ts_analysis(struct statement *stmt, unsigned int depth, struct ts_ptr_set *vis);
static bool expr_has_ts_analysis(struct expression *e, unsigned int depth, struct ts_ptr_set *vis);
static bool sym_before_after_has_ts_analysis(struct symbol *sym, bool in_order_attr,
					     unsigned int depth, struct ts_ptr_set *vis);

static bool pos_has_ts_analysis(struct position pos)
{
	return diag_is_enabled(pos, DIAG_TS_ANALYSIS, 0);
}

static bool attr_expr_has_before_after_ts_analysis(struct expression *e, bool in_order_attr,
						   unsigned int depth, struct ts_ptr_set *vis)
{
	while (e && !ts_walk_too_deep(depth)) {
		if (e->ts_is_member_deref) {
			struct symbol *m = expr_ts_member_sym(e);

			if (m && sym_before_after_has_ts_analysis(m, in_order_attr,
								  depth + 1, vis))
				return true;
			in_order_attr = false;
		}
		switch (e->type) {
		case EXPR_SYMBOL:
			return sym_before_after_has_ts_analysis(e->symbol, in_order_attr,
								depth + 1, vis);
		case EXPR_PREOP:
			e = e->unop;
			depth++;
			continue;
		case EXPR_DEREF:
			in_order_attr = false;
			e = e->deref;
			depth++;
			continue;
		case EXPR_CAST:
		case EXPR_FORCE_CAST:
		case EXPR_IMPLIED_CAST:
			e = e->cast_expression;
			depth++;
			continue;
		case EXPR_BINOP:
		case EXPR_COMMA:
			if (!ptr_set_insert(vis, e))
				return false;
			return attr_expr_has_before_after_ts_analysis(e->left, in_order_attr,
								      depth + 1, vis) ||
			       attr_expr_has_before_after_ts_analysis(e->right, in_order_attr,
								      depth + 1, vis);
		case EXPR_CONDITIONAL:
		case EXPR_SELECT:
			if (!ptr_set_insert(vis, e))
				return false;
			return attr_expr_has_before_after_ts_analysis(e->cond_true, in_order_attr,
								      depth + 1, vis) ||
			       attr_expr_has_before_after_ts_analysis(e->cond_false, in_order_attr,
								      depth + 1, vis);
		case EXPR_CALL: {
			struct expression *arg;

			if (!ptr_set_insert(vis, e))
				return false;
			if (attr_expr_has_before_after_ts_analysis(e->fn, false, depth + 1, vis))
				return true;
			FOR_EACH_PTR(e->args, arg) {
				if (attr_expr_has_before_after_ts_analysis(arg, false,
									   depth + 1, vis))
					return true;
			} END_FOR_EACH_PTR(arg);
			return false;
		}
		default:
			return false;
		}
	}
	return false;
}

static bool sym_attrs_have_before_after_ts_analysis(struct symbol *sym,
						    struct ts_attr *attrs,
						    unsigned int depth,
						    struct ts_ptr_set *vis)
{
	struct ts_attr *at;

	for (at = attrs; at; at = at->next) {
		struct expression *arg;
		bool is_order = (at->kind == TS_ATTR_ACQUIRED_BEFORE ||
				 at->kind == TS_ATTR_ACQUIRED_AFTER);

		if (is_order && pos_has_ts_analysis(sym->pos))
			return true;
		FOR_EACH_PTR(at->args, arg) {
			if (attr_expr_has_before_after_ts_analysis(arg, is_order, depth + 1, vis))
				return true;
		} END_FOR_EACH_PTR(arg);
	}
	return false;
}

static bool sym_before_after_has_ts_analysis(struct symbol *sym, bool in_order_attr,
					     unsigned int depth, struct ts_ptr_set *vis)
{
	struct symbol *canon;

	if (!sym || ts_walk_too_deep(depth))
		return false;
	canon = ts_canonical_sym(sym);
	if (canon)
		sym = canon;
	if (in_order_attr && pos_has_ts_analysis(sym->pos))
		return true;
	if (!ptr_set_insert(vis, sym))
		return false;
	if (sym_attrs_have_before_after_ts_analysis(sym, ts_get_decl_attrs(sym),
						    depth, vis))
		return true;
	if (sym->ident && sym_has_redecl_chain(sym) &&
	    stream_tu_gen(sym->pos.stream) == 0 && input_stream_tu_gen != 0) {
		for (struct symbol *s = sym->ident->symbols; s; s = s->next_id) {
			if (s != sym && s->namespace == NS_SYMBOL &&
			    stream_tu_gen(s->pos.stream) == input_stream_tu_gen &&
			    s->ts_attrs && ts_canonical_sym(s) == sym &&
			    sym_attrs_have_before_after_ts_analysis(sym, s->ts_attrs,
								    depth, vis))
				return true;
		}
	}
	return false;
}

static bool type_vla_has_ts_analysis(struct symbol *type, unsigned int depth, struct ts_ptr_set *vis)
{
	while (type && !ts_walk_too_deep(depth)) {
		if (!ptr_set_insert(vis, type))
			return false;
		if (type->type == SYM_ARRAY) {
			if (type->array_size &&
			    expr_has_ts_analysis(type->array_size, depth + 1, vis))
				return true;
			type = type->ctype.base_type;
			depth++;
			continue;
		}
		if (type->type == SYM_NODE || type->type == SYM_PTR ||
		    type->type == SYM_RESTRICT || type->type == SYM_FOULED) {
			type = type->ctype.base_type;
			depth++;
			continue;
		}
		if (type->type == SYM_TYPEOF || type->type == SYM_TYPEOF_UNQUAL)
			return expr_has_ts_analysis(type->initializer, depth + 1, vis);
		if (type->type == SYM_STRUCT || type->type == SYM_UNION) {
			struct symbol *member;

			if (ptr_set_has(&ts_plain_records, type))
				return false;
			if (ts_nr_walk_records == ts_walk_records_cap) {
				ts_walk_records_cap = ts_walk_records_cap ? ts_walk_records_cap * 2 : 64;
				ts_walk_records = ts_xrealloc(ts_walk_records,
							      ts_walk_records_cap * sizeof(*ts_walk_records));
			}
			ts_walk_records[ts_nr_walk_records++] = type;
			FOR_EACH_PTR(type->symbol_list, member) {
				if (decl_has_ts_analysis(member, depth + 1, vis))
					return true;
			} END_FOR_EACH_PTR(member);
			return false;
		}
		break;
	}
	return false;
}

static bool decl_has_ts_analysis(struct symbol *d, unsigned int depth, struct ts_ptr_set *vis)
{
	struct ts_attr *attrs;

	if (!d || ts_walk_too_deep(depth) || !ptr_set_insert(vis, d))
		return false;
	if (pos_has_ts_analysis(d->pos))
		return true;
	if (d->endpos.line && pos_has_ts_analysis(d->endpos))
		return true;
	if (type_vla_has_ts_analysis(d->ctype.base_type, depth, vis))
		return true;
	if (expr_has_ts_analysis(d->initializer, depth + 1, vis))
		return true;
	if (expr_has_ts_analysis(d->cleanup, depth + 1, vis))
		return true;
	attrs = ts_get_decl_attrs(d);
	if (attrs && sym_attrs_have_before_after_ts_analysis(d, attrs, depth, vis))
		return true;
	return false;
}

static bool expr_has_ts_analysis(struct expression *e, unsigned int depth, struct ts_ptr_set *vis)
{
	if (!e || ts_walk_too_deep(depth) || !ptr_set_insert(vis, e))
		return false;
	if (pos_has_ts_analysis(e->pos))
		return true;
	if (e->ts_is_member_deref &&
	    sym_before_after_has_ts_analysis(expr_ts_member_sym(e), false, depth + 1, vis))
		return true;
	if (e->ts_has_prov) {
		if (expr_has_ts_analysis(expr_ts_orig_base(e), depth + 1, vis))
			return true;
		if (expr_has_ts_analysis(expr_ts_orig_index(e), depth + 1, vis))
			return true;
	}

	switch (e->type) {
	case EXPR_PREOP:
	case EXPR_POSTOP:
		if (e->type == EXPR_PREOP && e->op == '*' && e->ts_is_lval_deref &&
		    e->unop && e->unop->type == EXPR_SYMBOL && e->unop->symbol &&
		    !e->unop->symbol->ident && !e->unop->symbol->string) {
			if (decl_has_ts_analysis(e->unop->symbol, depth + 1, vis))
				return true;
		}
		return expr_has_ts_analysis(e->unop, depth + 1, vis);

	case EXPR_BINOP:
	case EXPR_ASSIGNMENT:
	case EXPR_LOGICAL:
	case EXPR_COMMA:
	case EXPR_COMPARE: {
		struct expression *cur = e;

		while (cur->left &&
		       (cur->left->type == EXPR_BINOP || cur->left->type == EXPR_COMPARE ||
			cur->left->type == EXPR_COMMA || cur->left->type == EXPR_LOGICAL)) {
			if (expr_has_ts_analysis(cur->right, depth + 1, vis))
				return true;
			cur = cur->left;
			if (!ptr_set_insert(vis, cur))
				return false;
			if (pos_has_ts_analysis(cur->pos))
				return true;
			if (cur->ts_has_prov) {
				if (expr_has_ts_analysis(expr_ts_orig_base(cur), depth + 1, vis))
					return true;
				if (expr_has_ts_analysis(expr_ts_orig_index(cur), depth + 1, vis))
					return true;
			}
		}
		return expr_has_ts_analysis(cur->left, depth + 1, vis) ||
		       expr_has_ts_analysis(cur->right, depth + 1, vis);
	}

	case EXPR_SYMBOL:
		return sym_before_after_has_ts_analysis(e->symbol, false, depth + 1, vis);

	case EXPR_DEREF:
		return expr_has_ts_analysis(e->deref, depth + 1, vis);

	case EXPR_SLICE:
		return expr_has_ts_analysis(e->base, depth + 1, vis);

	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
	case EXPR_SIZEOF:
	case EXPR_ALIGNOF:
	case EXPR_PTRSIZEOF:
		if (e->type != EXPR_IMPLIED_CAST && e->cast_type &&
		    type_vla_has_ts_analysis(e->cast_type, depth, vis))
			return true;
		return expr_has_ts_analysis(e->cast_expression, depth + 1, vis);

	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		return expr_has_ts_analysis(e->conditional, depth + 1, vis) ||
		       expr_has_ts_analysis(e->cond_true, depth + 1, vis) ||
		       expr_has_ts_analysis(e->cond_false, depth + 1, vis);

	case EXPR_CALL: {
		struct expression *arg;

		if (expr_has_ts_analysis(e->fn, depth + 1, vis))
			return true;
		FOR_EACH_PTR(e->args, arg) {
			if (expr_has_ts_analysis(arg, depth + 1, vis))
				return true;
		} END_FOR_EACH_PTR(arg);
		return false;
	}

	case EXPR_STATEMENT:
		return stmt_has_ts_analysis(e->statement, depth + 1, vis);

	case EXPR_INITIALIZER: {
		struct expression *sub;

		FOR_EACH_PTR(e->expr_list, sub) {
			if (expr_has_ts_analysis(sub, depth + 1, vis))
				return true;
		} END_FOR_EACH_PTR(sub);
		return false;
	}

	case EXPR_POS:
		return expr_has_ts_analysis(e->init_expr, depth + 1, vis);

	case EXPR_IDENTIFIER:
		return expr_has_ts_analysis(e->ident_expression, depth + 1, vis);

	case EXPR_INDEX:
		return expr_has_ts_analysis(e->idx_expression, depth + 1, vis);

	case EXPR_GENERIC: {
		struct type_expression *te;

		if (expr_has_ts_analysis(e->control, depth + 1, vis) ||
		    expr_has_ts_analysis(e->def, depth + 1, vis))
			return true;
		for (te = e->map; te; te = te->next) {
			if (expr_has_ts_analysis(te->expr, depth + 1, vis))
				return true;
		}
		return false;
	}

	case EXPR_OFFSETOF:
		if (type_vla_has_ts_analysis(e->in, depth + 1, vis))
			return true;
		if (expr_has_ts_analysis(e->down, depth + 1, vis))
			return true;
		return e->op != '.' && expr_has_ts_analysis(e->index, depth + 1, vis);

	default:
		return false;
	}
}

static bool stmt_has_ts_analysis(struct statement *stmt, unsigned int depth, struct ts_ptr_set *vis)
{
	while (stmt && (stmt->type == STMT_CASE || stmt->type == STMT_LABEL)) {
		if (!ptr_set_insert(vis, stmt))
			return false;
		if (pos_has_ts_analysis(stmt->pos))
			return true;
		if (stmt->type == STMT_CASE) {
			if (expr_has_ts_analysis(stmt->case_expression, depth + 1, vis) ||
			    expr_has_ts_analysis(stmt->case_to, depth + 1, vis))
				return true;
			stmt = stmt->case_statement;
		} else {
			if (stmt->label_identifier &&
			    pos_has_ts_analysis(stmt->label_identifier->pos))
				return true;
			stmt = stmt->label_statement;
		}
	}
	if (!stmt || ts_walk_too_deep(depth) || !ptr_set_insert(vis, stmt))
		return false;
	if (pos_has_ts_analysis(stmt->pos))
		return true;

	switch (stmt->type) {
	case STMT_COMPOUND: {
		struct statement *s;

		if (stmt_has_ts_analysis(stmt->args, depth + 1, vis))
			return true;
		FOR_EACH_PTR(stmt->stmts, s) {
			if (stmt_has_ts_analysis(s, depth + 1, vis))
				return true;
		} END_FOR_EACH_PTR(s);
		return false;
	}

	case STMT_DECLARATION: {
		struct symbol *d;

		FOR_EACH_PTR(stmt->typedefs, d) {
			if (decl_has_ts_analysis(d, depth, vis))
				return true;
		} END_FOR_EACH_PTR(d);
		FOR_EACH_PTR(stmt->declaration, d) {
			if (decl_has_ts_analysis(d, depth, vis))
				return true;
		} END_FOR_EACH_PTR(d);
		return false;
	}

	case STMT_EXPRESSION:
		return expr_has_ts_analysis(stmt->expression, depth + 1, vis);

	case STMT_CONTEXT:
		return expr_has_ts_analysis(stmt->expression, depth + 1, vis) ||
		       expr_has_ts_analysis(stmt->context, depth + 1, vis);

	case STMT_RETURN:
		return expr_has_ts_analysis(stmt->ret_value, depth + 1, vis);

	case STMT_IF: {
		struct statement *cur = stmt;

		while (cur) {
			if (cur != stmt && !ptr_set_insert(vis, cur))
				return false;
			if (pos_has_ts_analysis(cur->pos) ||
			    expr_has_ts_analysis(cur->if_conditional, depth + 1, vis) ||
			    stmt_has_ts_analysis(cur->if_true, depth + 1, vis))
				return true;
			if (cur->if_false && cur->if_false->type == STMT_IF)
				cur = cur->if_false;
			else
				return stmt_has_ts_analysis(cur->if_false, depth + 1, vis);
		}
		return false;
	}

	case STMT_ITERATOR: {
		struct symbol *d;

		FOR_EACH_PTR(stmt->iterator_syms, d) {
			if (decl_has_ts_analysis(d, depth, vis))
				return true;
		} END_FOR_EACH_PTR(d);
		return stmt_has_ts_analysis(stmt->iterator_pre_statement, depth + 1, vis) ||
		       expr_has_ts_analysis(stmt->iterator_pre_condition, depth + 1, vis) ||
		       stmt_has_ts_analysis(stmt->iterator_statement, depth + 1, vis) ||
		       stmt_has_ts_analysis(stmt->iterator_post_statement, depth + 1, vis) ||
		       expr_has_ts_analysis(stmt->iterator_post_condition, depth + 1, vis);
	}

	case STMT_SWITCH:
		return expr_has_ts_analysis(stmt->switch_expression, depth + 1, vis) ||
		       stmt_has_ts_analysis(stmt->switch_statement, depth + 1, vis);

	case STMT_GOTO:
		return !stmt->goto_label &&
		       expr_has_ts_analysis(stmt->goto_expression, depth + 1, vis);

	case STMT_ASM: {
		struct asm_operand *op;

		if (expr_has_ts_analysis(stmt->asm_string, depth + 1, vis))
			return true;
		FOR_EACH_PTR(stmt->asm_outputs, op) {
			if (expr_has_ts_analysis(op->expr, depth + 1, vis))
				return true;
		} END_FOR_EACH_PTR(op);
		FOR_EACH_PTR(stmt->asm_inputs, op) {
			if (expr_has_ts_analysis(op->expr, depth + 1, vis))
				return true;
		} END_FOR_EACH_PTR(op);
		return false;
	}

	case STMT_RANGE:
		return expr_has_ts_analysis(stmt->range_expression, depth + 1, vis) ||
		       expr_has_ts_analysis(stmt->range_low, depth + 1, vis) ||
		       expr_has_ts_analysis(stmt->range_high, depth + 1, vis);

	default:
		return false;
	}
}

static bool fn_has_ts_analysis_enabled(struct symbol *fn_sym, struct symbol *fn_t)
{
	struct ts_ptr_set vis = { 0 };
	struct symbol *arg;
	bool enabled = false;

	if (pos_has_ts_analysis(fn_sym->pos) ||
	    (fn_sym->endpos.line && pos_has_ts_analysis(fn_sym->endpos)) ||
	    pos_has_ts_analysis(fn_t->pos) ||
	    (fn_t->endpos.line && pos_has_ts_analysis(fn_t->endpos)))
		return true;
	ts_walk_begin();
	FOR_EACH_PTR(fn_t->arguments, arg) {
		if (decl_has_ts_analysis(arg, 0, &vis)) {
			enabled = true;
			break;
		}
	} END_FOR_EACH_PTR(arg);
	if (!enabled)
		enabled = sym_before_after_has_ts_analysis(fn_sym, false, 0, &vis);
	if (!enabled)
		enabled = stmt_has_ts_analysis(fn_t->stmt ? fn_t->stmt : fn_t->inline_stmt, 0, &vis);
	ts_walk_end(enabled);
	free(vis.slots);
	return enabled;
}

static void run_analysis(struct symbol *fn_sym)
{
	if (!fn_sym || fn_sym->ts_had_error)
		return;
	struct symbol *fn_t = ts_get_callable_fn(fn_sym);
	if (!fn_t || !fn_t->stmt)
		return;
	if (ts_attr_list_has(ts_get_decl_attrs(fn_sym), TS_ATTR_NO_THREAD_SAFETY_ANALYSIS))
		return;
	if (!Wthread_safety_analysis && !fn_has_ts_analysis_enabled(fn_sym, fn_t))
		return;

	struct ts_analyzer a;
	memset(&a, 0, sizeof(a));
	a.cur_fn = fn_sym;
	ts_diag_list_init(&a.diags, false);

	a.cfg = ts_cfg_build(fn_sym, fn_t->stmt);
	if (!a.cfg || a.cfg->nr_rpo == 0 || a.cfg->depth_exceeded) {
		if (a.cfg && a.cfg->depth_exceeded) {
			enum diag_action act = diag_resolve(fn_sym->pos, DIAG_TS_ANALYSIS,
							    Wthread_safety_analysis);
			if (act != DIAG_IGNORED)
				diag_emit(fn_sym->pos, act,
					  "function '%s' is too deeply nested for thread-safety analysis",
					  show_ident(fn_sym->ident));
		}
		ts_cfg_free(a.cfg);
		return;
	}

	unsigned int nblocks = a.cfg->nr_blocks;
	a.binfo = ts_xcalloc(nblocks, sizeof(*a.binfo));
	for (unsigned int i = 0; i < nblocks; i++) {
		a.binfo[i].entry_pos = a.cfg->blocks[i]->entry_pos;
		a.binfo[i].exit_pos = a.cfg->blocks[i]->exit_pos;
	}
	a.binfo[a.cfg->entry->id].reachable = true;

	/* Scan escaped variables and build SSA alias map only when trylocks or -Wthread-safety-beta is active */
	struct symbol **escaped = NULL;
	unsigned int nr_escaped = 0;
	bool fn_has_trylock = ts_has_trylock_attr(fn_sym);
	bool beta_enabled = diag_is_enabled(fn_sym->pos, DIAG_TS_BETA, Wthread_safety_beta);
	if (a.cfg->has_trylock_call || fn_has_trylock || beta_enabled) {
		vmap_init(&a.vmap, nblocks);
		struct symbol **mod_unused = NULL;
		unsigned int nr_mod = 0;
		bool scan_ok = ts_scan_trylock_vars(fn_t->stmt, NULL, &escaped, &nr_escaped,
						    &mod_unused, &nr_mod);
		free(mod_unused);
		if (!scan_ok && fn_t->arguments) {
			struct symbol *arg;
			FOR_EACH_PTR(fn_t->arguments, arg) {
				if (!arg || !ts_is_local_var(arg))
					continue;
				struct symbol *carg = ts_canonical_sym(arg);
				bool dup = false;
				for (unsigned int ei = 0; ei < nr_escaped; ei++) {
					if (ts_canonical_sym(escaped[ei]) == carg) {
						dup = true;
						break;
					}
				}
				if (!dup) {
					escaped = ts_xrealloc(escaped, (nr_escaped + 1) * sizeof(*escaped));
					escaped[nr_escaped++] = carg;
				}
			} END_FOR_EACH_PTR(arg);
		}
		a.vmap.escaped_vars = escaped;
		a.vmap.nr_escaped = nr_escaped;
		a.vmap.cap_escaped = nr_escaped;
		vmap_traverse_cfg(&a, fn_has_trylock);
	}

	/* Entry & expected exit locksets */
	struct ts_cap_expr *excl_acq = NULL, *sh_acq = NULL, *locks_rel = NULL;
	unsigned int n_ea = 0, n_sa = 0, n_rel = 0;
	struct ts_trylock_exit_spec *exit_specs = NULL;
	unsigned int n_specs = 0;
	struct ts_domain ret_dom = { 0 };
	bool unmodeled_try = false;
	bool unmodeled_try_wildcard = false;
	struct ts_cap_expr *unmodeled_try_caps = NULL;
	unsigned int nr_unmodeled_try_caps = 0;

	bool should_analyze = compute_entry_lockset(&a, fn_sym,
						    &a.binfo[a.cfg->entry->id].entry_set,
						    &excl_acq, &n_ea, &sh_acq, &n_sa,
						    &locks_rel, &n_rel,
						    &exit_specs, &n_specs, &ret_dom,
						    &unmodeled_try, &unmodeled_try_wildcard,
						    &unmodeled_try_caps, &nr_unmodeled_try_caps);
	if (!should_analyze)
		goto cleanup;

	struct ts_fact_set expected_exit = compute_expected_exit_set(
		&a, fn_sym, &a.binfo[a.cfg->entry->id].entry_set,
		excl_acq, n_ea, sh_acq, n_sa, locks_rel, n_rel);

	bool checking_trylock = (n_specs > 0);
	if (checking_trylock) {
		a.verifier = ts_verifier_create(&a, exit_specs, n_specs, ret_dom,
						a.vmap.escaped_vars, a.vmap.nr_escaped);
		exit_specs = NULL;
		n_specs = 0;
	}

	/* Precompute LastTrylockCondBlock for caller-side pending trylock ranges */
	struct expression **all_cond_calls = NULL;
	struct ts_cfg_block **all_cond_blocks = NULL;
	unsigned int nr_all_conds = 0, cap_all_conds = 0;
	bool cfg_has_back_edge = false;

	if (a.cfg->has_trylock_call && !checking_trylock) {
		for (unsigned int ri = 0; ri < a.cfg->nr_rpo && !cfg_has_back_edge; ri++) {
			struct ts_cfg_block *bb = a.cfg->rpo[ri];
			for (unsigned int si = 0; si < bb->nr_succs; si++) {
				struct ts_cfg_block *s = bb->succs[si];
				if (s && a.cfg->rpo_idx[s->id] <= ri) {
					cfg_has_back_edge = true;
					break;
				}
			}
		}
		for (unsigned int ri = 0; ri < a.cfg->nr_rpo; ri++) {
			struct ts_cfg_block *bb = a.cfg->rpo[ri];
			a.inline_expansion_count = 0;
			struct ts_trylock_cond_res cond;
			const struct ts_switch_table *tbl = NULL;
			struct expression *casts[8];
			unsigned int ncasts = 0;
			if (ts_get_terminator_trylock_cond(&a, bb, &cond, &tbl, casts, &ncasts)) {
				bool in_loop = cfg_has_back_edge &&
					       cfg_block_reaches_self_without_call(a.cfg, bb, cond.call);
				record_last_cond_block(&a, cond.call, bb, in_loop);
				if (in_loop) {
					if (nr_all_conds == cap_all_conds) {
						cap_all_conds = cap_all_conds ? cap_all_conds * 2 : 8;
						all_cond_calls = ts_xrealloc(all_cond_calls,
									 cap_all_conds * sizeof(*all_cond_calls));
						all_cond_blocks = ts_xrealloc(all_cond_blocks,
									  cap_all_conds * sizeof(*all_cond_blocks));
					}
					all_cond_calls[nr_all_conds] = cond.call;
					all_cond_blocks[nr_all_conds] = bb;
					nr_all_conds++;
				}
				ts_rs_free(&cond.true_set);
				ts_rs_free(&cond.false_set);
				ts_rs_free(&cond.short_circuit_true);
				ts_rs_free(&cond.short_circuit_false);
			}
		}
	}

	struct ts_fact_set initial_entry_set = ts_fset_clone(&a.binfo[a.cfg->entry->id].entry_set);
	struct ts_pending_list *block_exit_pending =
		checking_trylock ? NULL : ts_xcalloc(nblocks, sizeof(*block_exit_pending));
	struct ts_pending_list *seed_consumed =
		(nr_all_conds > 0) ? ts_xcalloc(nblocks, sizeof(*seed_consumed)) : NULL;
	bool *visited = ts_xcalloc(nblocks, sizeof(bool));

	unsigned int saved_cycle_warned = nr_cycle_warned;
	for (int pass = 0; pass < 8; pass++) {
		bool need_retry = false;

		if (pass > 0) {
			nr_cycle_warned = saved_cycle_warned;
			ts_diag_list_free(&a.diags);
			ts_diag_list_init(&a.diags, false);
			memset(visited, 0, nblocks * sizeof(bool));
			for (unsigned int i = 0; i < nblocks; i++) {
				ts_fset_free(&a.binfo[i].entry_set);
				ts_fset_free(&a.binfo[i].exit_set);
				a.binfo[i].reachable = false;
				if (block_exit_pending)
					ts_pending_list_free(&block_exit_pending[i]);
			}
			a.binfo[a.cfg->entry->id].entry_set = ts_fset_clone(&initial_entry_set);
			a.binfo[a.cfg->entry->id].reachable = true;
		}

	for (unsigned int ri = 0; ri < a.cfg->nr_rpo; ri++) {
		struct ts_cfg_block *bb = a.cfg->rpo[ri];
		unsigned int bid = bb->id;
		struct ts_block_info *bi = &a.binfo[bid];
		struct ts_pending_list entry_pending = { 0 };

		a.inline_expansion_count = 0;
		visited[bid] = true;

		if (checking_trylock && bb == a.cfg->exit) {
			ts_verifier_visit_exit_block(a.verifier, bi, visited);
			continue;
		}
		if (unmodeled_try && unmodeled_try_wildcard && bb == a.cfg->exit)
			continue;

		if (checking_trylock)
			ts_verifier_begin_block(a.verifier, bb);

		bool is_pure_block = checking_trylock && ts_verifier_is_pure_block(a.verifier);

		/* Join predecessors */
		bool has_unvisited_pred = false;
		for (unsigned int pi = 0; pi < bb->nr_preds; pi++) {
			struct ts_cfg_block *pred = bb->preds[pi];
			if (pred && a.cfg->rpo_idx[pred->id] != UINT_MAX &&
			    (pred == bb || !visited[pred->id])) {
				has_unvisited_pred = true;
				break;
			}
		}

		struct ts_cfg_block **pred_blocks = NULL;
		struct ts_fact_set *pred_lsets = NULL;
		struct ts_pending_list *pred_pendings = NULL;
		bool *pred_is_pure = NULL;
		unsigned int nr_active_preds = 0;

		if (bb->nr_preds > 0) {
			pred_blocks = ts_xmalloc(bb->nr_preds * sizeof(*pred_blocks));
			pred_lsets = ts_xmalloc(bb->nr_preds * sizeof(*pred_lsets));
			pred_is_pure = ts_xmalloc(bb->nr_preds * sizeof(*pred_is_pure));
			if (!checking_trylock)
				pred_pendings = ts_xcalloc(bb->nr_preds + 1, sizeof(*pred_pendings));
		}

		for (unsigned int pi = 0; pi < bb->nr_preds; pi++) {
			struct ts_cfg_block *pred = bb->preds[pi];
			if (!pred || a.cfg->rpo_idx[pred->id] == UINT_MAX)
				continue;
			if (pred == bb || !visited[pred->id]) {
				if (checking_trylock)
					ts_verifier_add_back_pred(a.verifier, pred);
				continue;
			}
			unsigned int pbid = pred->id;
			struct ts_block_info *pbi = &a.binfo[pbid];
			if (pred->never_returns || !pbi->reachable)
				continue;

			struct ts_fact_set prev_ls = { 0 };
			bool p_is_pure = false;
			if (checking_trylock) {
				if (!ts_verifier_join_pred(a.verifier, pred, &prev_ls, &p_is_pure)) {
					ts_fset_free(&prev_ls);
					continue;
				}
			} else {
				struct ts_pending_list ep = ts_pending_list_clone(&block_exit_pending[pbid]);
				if (!ts_get_edge_lockset(&a, &prev_ls, &pbi->exit_set, pred, bb,
							 NULL, NULL, NULL, &ep)) {
					ts_pending_list_free(&ep);
					ts_fset_free(&prev_ls);
					continue;
				}
				if (unmodeled_try && !unmodeled_try_wildcard &&
				    bb == a.cfg->exit && nr_unmodeled_try_caps > 0) {
					for (unsigned int fi = 0; fi < prev_ls.nr; ) {
						const struct ts_fact *f = &a.facts[prev_ls.ids[fi]];
						if (!f->cap.neg &&
						    cap_in_ignored(&f->cap, unmodeled_try_caps,
								   nr_unmodeled_try_caps))
							prev_ls.ids[fi] = prev_ls.ids[--prev_ls.nr];
						else
							fi++;
					}
				}
				pred_pendings[nr_active_preds] = ep;
			}

			bi->reachable = true;

			pred_blocks[nr_active_preds] = pred;
			pred_lsets[nr_active_preds] = prev_ls;
			pred_is_pure[nr_active_preds] = p_is_pure;
			nr_active_preds++;
		}

		if (!checking_trylock && nr_active_preds > 0) {
			unsigned int nr_join_pend = nr_active_preds;
			bool extra_seed = (pass > 0 && seed_consumed && seed_consumed[bid].nr > 0);
			if (extra_seed) {
				pred_pendings[nr_join_pend] = ts_pending_list_clone(&seed_consumed[bid]);
				nr_join_pend++;
			}
			ts_join_pending_trylocks(pred_pendings, nr_join_pend,
						 has_unvisited_pred, &entry_pending);
			if (extra_seed)
				ts_pending_list_free(&pred_pendings[nr_active_preds]);
		}

		bool ls_init = false;
		struct ts_cap_expr *term_caps = NULL;
		unsigned int nr_term_caps = 0;
		bool term_caps_computed = false;
		struct ts_diag_list join_dl;
		ts_diag_list_init(&join_dl, true);

		/*
		 * Clang builds its CFG bottom-up. Hence visit the predecessors
		 * in reverse order such that the same predecessor initializes
		 * the entry lockset as in Clang.
		 */
		for (unsigned int kk = nr_active_preds; kk > 0; kk--) {
			unsigned int k = kk - 1;
			/*
			 * 'continue' does not always produce a back edge. Like
			 * Clang, diagnose a lockset mismatch with such a
			 * predecessor as a loop iteration mismatch.
			 */
			enum ts_lek lek = pred_blocks[k]->term_kind == TS_TERM_CONTINUE
				? TS_LEK_LOCKED_SOME_LOOP_ITERATIONS
				: TS_LEK_LOCKED_SOME_PREDECESSORS;

			if (!ls_init) {
				ts_fset_free(&bi->entry_set);
				bi->entry_set = ts_fset_clone(&pred_lsets[k]);
				ls_init = true;
			} else {
				struct ts_diag_list step_dl;
				ts_diag_list_init(&step_dl, false);
				if (!term_caps_computed) {
					if (is_pure_block)
						ts_verifier_get_exit_caps(a.verifier, &term_caps, &nr_term_caps);
					else
						ts_get_terminator_trylock_caps(&a, bb, &entry_pending,
									       pred_lsets, pred_pendings,
									       nr_active_preds,
									       &term_caps, &nr_term_caps);
					term_caps_computed = true;
				}
				ts_intersect_and_warn(&a, &bi->entry_set, &pred_lsets[k],
						      bi->entry_pos, lek, lek,
						      term_caps, nr_term_caps,
						      is_pure_block, false, &step_dl);
				ts_diag_merge_into(&join_dl, &step_dl);
			}
			if (is_pure_block && !pred_is_pure[k])
				ts_verifier_add_pure_pred_lockset(a.verifier, &pred_lsets[k]);
		}
		ts_diag_merge_into(&a.diags, &join_dl);
		ts_diag_list_free(&join_dl);

		free(term_caps);
		for (unsigned int k = 0; k < nr_active_preds; k++) {
			ts_fset_free(&pred_lsets[k]);
			if (pred_pendings)
				ts_pending_list_free(&pred_pendings[k]);
		}
		free(pred_blocks);
		free(pred_lsets);
		free(pred_pendings);
		free(pred_is_pure);

		if (!checking_trylock && entry_pending.nr > 0 && nr_active_preds > 1)
			ts_drop_unheld_pending_acquires(&a, &entry_pending, bi);

		if (checking_trylock)
			ts_verifier_report_overflowed_join(a.verifier, bi);

		if (!bi->reachable) {
			ts_pending_list_free(&entry_pending);
			continue;
		}

		if (checking_trylock)
			ts_verifier_enter_block(a.verifier, bi, visited);

		/* Build lockset across block elements */
		struct ts_lockset_builder lb = {
			.a = &a,
			.fset = ts_fset_clone(&bi->entry_set),
			.fn_exit_fset = &expected_exit,
			.block_id = bid,
			.upd_idx = a.vmap.block_entry_upd ? a.vmap.block_entry_upd[bid] : 0,
			.pre_ctx = a.vmap.block_entry_ctx ? a.vmap.block_entry_ctx[bid] : 0,
			.post_ctx = a.vmap.block_entry_ctx ? a.vmap.block_entry_ctx[bid] : 0,
		};
		lb_set_lookup_ctx(&lb, lb.post_ctx);

		struct statement *visited_ret = NULL;
		for (unsigned int ei = 0; ei < bb->nr_elems; ei++)
			lb_visit_elem(&lb, &bb->elems[ei], &visited_ret);

		a.use_var_lookup = false;
		ts_fset_free(&bi->exit_set);
		bi->exit_set = lb.fset;

		if (!checking_trylock && (entry_pending.nr > 0 || a.nr_last_conds > 0)) {
			ts_update_pending_trylocks(&a, &entry_pending, bb, bi);
			block_exit_pending[bid] = entry_pending;
		} else {
			ts_pending_list_free(&entry_pending);
		}

		if (checking_trylock)
			ts_verifier_exit_block(a.verifier, bi, visited);

		/* Check back edges */
		for (unsigned int si = 0; si < bb->nr_succs; si++) {
			struct ts_cfg_block *succ = bb->succs[si];
			if (!succ || !visited[succ->id])
				continue;
			struct ts_block_info *pre_loop = &a.binfo[succ->id];
			struct ts_fact_set back_ls = { 0 };
			if (checking_trylock) {
				if (!ts_verifier_get_edge_lockset(a.verifier, bb, succ, &back_ls)) {
					ts_fset_free(&back_ls);
					continue;
				}
			} else {
				struct ts_pending_list ep = ts_pending_list_clone(&block_exit_pending[bid]);
				bool feasible = ts_get_edge_lockset(&a, &back_ls, &bi->exit_set, bb, succ,
								    NULL, NULL, NULL, &ep);
				if (feasible && pass + 1 < 8 && seed_consumed) {
					for (unsigned int pi = 0; pi < ep.nr; pi++) {
						const struct ts_pending_trylock *p = &ep.items[pi];
						if (p->nr_may_consumed > 0 &&
						    is_loop_cond_call_main(&a, p->call) &&
						    cfg_reaches_cond_without_call(a.cfg, succ, p->call,
										  all_cond_calls,
										  all_cond_blocks,
										  nr_all_conds)) {
							if (seed_pending_consumed(&seed_consumed[succ->id], p))
								need_retry = true;
						}
					}
				}
				if (feasible)
					ts_warn_unreleased_pending(&a, &ep, &pre_loop->entry_set,
								   &back_ls, pre_loop->entry_pos,
								   TS_LEK_LOCKED_SOME_LOOP_ITERATIONS);
				ts_pending_list_free(&ep);
				if (!feasible) {
					ts_fset_free(&back_ls);
					continue;
				}
			}
			ts_intersect_and_warn(&a, &pre_loop->entry_set, &back_ls,
					      pre_loop->entry_pos,
					      TS_LEK_LOCKED_SOME_LOOP_ITERATIONS,
					      TS_LEK_LOCKED_SOME_LOOP_ITERATIONS,
					      NULL, 0, false, false, NULL);
			ts_fset_free(&back_ls);
		}
	}

		if (!need_retry)
			break;
	}

	ts_fset_free(&initial_entry_set);
	free(all_cond_calls);
	free(all_cond_blocks);
	if (seed_consumed) {
		for (unsigned int i = 0; i < nblocks; i++)
			ts_pending_list_free(&seed_consumed[i]);
		free(seed_consumed);
	}

	/* Exit verification */
	struct ts_block_info *final_bi = &a.binfo[a.cfg->exit->id];
	if (final_bi->reachable) {
		if (checking_trylock) {
			ts_verifier_verify_exits(a.verifier, &expected_exit, final_bi, visited);
		} else if (!unmodeled_try || !unmodeled_try_wildcard) {
			ts_intersect_and_warn(&a, &expected_exit, &final_bi->exit_set,
					      final_bi->exit_pos,
					      TS_LEK_LOCKED_AT_END_OF_FUNCTION,
					      TS_LEK_NOT_LOCKED_AT_END_OF_FUNCTION,
					      unmodeled_try ? unmodeled_try_caps : NULL,
					      unmodeled_try ? nr_unmodeled_try_caps : 0,
					      false, true, NULL);
		}
	}

	if (block_exit_pending) {
		if (!checking_trylock && final_bi->reachable)
			ts_warn_unreleased_pending(&a, &block_exit_pending[a.cfg->exit->id],
						   &expected_exit, &final_bi->exit_set,
						   final_bi->exit_pos,
						   TS_LEK_LOCKED_AT_END_OF_FUNCTION);
		for (unsigned int i = 0; i < nblocks; i++)
			ts_pending_list_free(&block_exit_pending[i]);
		free(block_exit_pending);
	}
	free(visited);
	ts_fset_free(&expected_exit);
	emit_diagnostics(&a.diags);

cleanup:
	if (a.verifier)
		ts_verifier_free(a.verifier);
	for (unsigned int i = 0; i < n_specs; i++)
		ts_rs_free(&exit_specs[i].success_set);
	free(exit_specs);
	free(unmodeled_try_caps);
	free(excl_acq);
	free(sh_acq);
	free(locks_rel);
	for (unsigned int i = 0; i < a.nr_switch_cache; i++) {
		ts_free_switch_table(a.switch_cache[i].table);
		free(a.switch_cache[i].table);
	}
	free(a.switch_cache);
	for (unsigned int i = 0; i < a.cap_term_cond_cache; i++) {
		if (!a.term_cond_cache[i].bb)
			continue;
		ts_rs_free(&a.term_cond_cache[i].res.true_set);
		ts_rs_free(&a.term_cond_cache[i].res.false_set);
		ts_rs_free(&a.term_cond_cache[i].res.short_circuit_true);
		ts_rs_free(&a.term_cond_cache[i].res.short_circuit_false);
	}
	free(a.term_cond_cache);
	free(a.last_cond_calls);
	free(a.last_cond_blocks);
	free(a.last_cond_in_loop);
	free(a.vars_being_translated);
	free(a.ref_stmt_exprs);
	for (unsigned int i = 0; i < nblocks; i++) {
		ts_fset_free(&a.binfo[i].entry_set);
		ts_fset_free(&a.binfo[i].exit_set);
	}
	free(a.binfo);
	vmap_free(&a.vmap, nblocks);
	sexpr_pool_free(&a);
	free(a.facts);
	ts_diag_list_free(&a.diags);
	ts_cfg_free(a.cfg);
}

/* ========================================================================
 * Entry Point: Analyze all defined functions (including unreferenced inline)
 * ======================================================================== */

struct ts_sym_set {
	struct symbol **slots;
	unsigned int nr;
	unsigned int cap;
};

static size_t ts_ptr_hash(const void *p)
{
	uint64_t x = (uintptr_t)p;
	x ^= x >> 17;
	x *= 0xbf58476d1ce4e5b9ULL;
	x ^= x >> 31;
	return (size_t)x;
}

static bool sym_set_insert(struct ts_sym_set *s, struct symbol *sym)
{
	if (s->nr * 2 >= s->cap) {
		unsigned int ncap = s->cap ? s->cap * 2 : 64;
		struct symbol **nt = ts_xcalloc(ncap, sizeof(*nt));

		for (unsigned int i = 0; i < s->cap; i++) {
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
	size_t h = ts_ptr_hash(sym) & mask;
	while (s->slots[h]) {
		if (s->slots[h] == sym)
			return false;
		h = (h + 1) & mask;
	}
	s->slots[h] = sym;
	s->nr++;
	return true;
}

static struct symbol_list *ts_deferred_gen0_inlines;
static struct ts_sym_set ts_analyzed_gen0;

bool ts_evaluate_inline_muted(struct symbol *sym)
{
	struct symbol_list *saved_used = translation_unit_used_list;
	struct symbol_list *muted_used = NULL;
	struct symbol *s;
	int saved_error = has_error;

	translation_unit_used_list = NULL;
	has_error &= ~ERROR_CURR_PHASE;
	mute_diagnostics(true);
	evaluate_symbol(sym);
	mute_diagnostics(false);
	bool eval_err = (has_error & ERROR_CURR_PHASE) != 0;
	has_error = saved_error;

	muted_used = translation_unit_used_list;
	translation_unit_used_list = saved_used;
	FOR_EACH_PTR(muted_used, s) {
		if (s && !s->evaluated)
			s->accessed = 0;
	} END_FOR_EACH_PTR(s);
	free_ptr_list(&muted_used);
	return !eval_err;
}

static void analyze_fn_once(struct symbol *sym, struct ts_sym_set *seen, bool defer_gen0)
{
	if (!sym || sym->type != SYM_NODE)
		return;
	struct symbol *fn = unwrap_node_type(sym);
	if (!fn || fn->type != SYM_FN)
		return;
	if (!fn->stmt && !fn->inline_stmt)
		return;
	if (sym->ts_had_error)
		return;
	if (ts_attr_list_has(ts_get_decl_attrs(sym), TS_ATTR_NO_THREAD_SAFETY_ANALYSIS))
		return;
	if (!Wthread_safety_analysis && !fn_has_ts_analysis_enabled(sym, fn))
		return;
	if (!sym_set_insert(seen, sym))
		return;

	/*
	 * Evaluate unevaluated inline functions so their AST has types &
	 * provenance. Without thread-safety analysis the body of an inline
	 * function that is not called is never evaluated. Hence do not report
	 * anything but thread-safety diagnostics for such a function.
	 *
	 * Defer unevaluated gen-0 (-include) inline functions until after all
	 * translation units have been parsed and evaluated so that calling or
	 * referencing them from a TU does not lose normal diagnostics.
	 */
	if (!fn->stmt && fn->inline_stmt) {
		if (defer_gen0 && !sym->evaluated &&
		    stream_tu_gen(sym->pos.stream) == 0) {
			add_symbol(&ts_deferred_gen0_inlines, sym);
			return;
		}
		if (!ts_evaluate_inline_muted(sym))
			return;
	}
	if (!fn->stmt)
		return;

	if (defer_gen0 && stream_tu_gen(sym->pos.stream) == 0)
		sym_set_insert(&ts_analyzed_gen0, sym);
	run_analysis(sym);
}

void check_thread_safety(struct symbol_list *list)
{
	if (!ts_analysis_enabled())
		return;

	struct ts_sym_set seen = { 0 };
	struct symbol *sym;

	ts_plain_records_reset();
	FOR_EACH_PTR(list, sym) {
		analyze_fn_once(sym, &seen, true);
	} END_FOR_EACH_PTR(sym);

	FOR_EACH_PTR(ts_inline_fn_list, sym) {
		analyze_fn_once(sym, &seen, true);
	} END_FOR_EACH_PTR(sym);

	free(seen.slots);
}

void ts_check_deferred_gen0_inlines(void)
{
	if (!ts_deferred_gen0_inlines) {
		free(ts_analyzed_gen0.slots);
		ts_analyzed_gen0.slots = NULL;
		ts_analyzed_gen0.cap = 0;
		ts_analyzed_gen0.nr = 0;
		return;
	}

	struct symbol_list *list = ts_deferred_gen0_inlines;
	struct symbol_list *pending = NULL;
	struct symbol *sym;
	ts_deferred_gen0_inlines = NULL;

	FOR_EACH_PTR(list, sym) {
		if (!sym || sym->type != SYM_NODE)
			continue;
		if (!sym_set_insert(&ts_analyzed_gen0, sym))
			continue;
		struct symbol *fn = unwrap_node_type(sym);
		if (!fn || fn->type != SYM_FN || (!fn->stmt && !fn->inline_stmt))
			continue;
		add_symbol(&pending, sym);
	} END_FOR_EACH_PTR(sym);
	free_ptr_list(&list);
	free(ts_analyzed_gen0.slots);
	ts_analyzed_gen0.slots = NULL;
	ts_analyzed_gen0.cap = 0;
	ts_analyzed_gen0.nr = 0;

	if (!pending)
		return;

	unsigned int saved_tu_gen = input_stream_tu_gen;
	input_stream_tu_gen = 0;
	ts_clear_tu_state();

	if (ts_analysis_enabled()) {
		struct ts_sym_set seen = { 0 };

		ts_plain_records_reset();
		FOR_EACH_PTR(pending, sym) {
			analyze_fn_once(sym, &seen, false);
		} END_FOR_EACH_PTR(sym);

		free(seen.slots);
	}

	free_ptr_list(&pending);
	ts_clear_tu_state();
	input_stream_tu_gen = saved_tu_gen;
}
