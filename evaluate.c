/*
 * sparse/evaluate.c
 *
 * Copyright (C) 2003 Transmeta Corp.
 *               2003-2004 Linus Torvalds
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * Evaluate constant expressions.
 */
#include <stdint.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <limits.h>

#include "evaluate.h"
#include "expand.h"
#include "simplify.h"
#include "lib.h"
#include "allocate.h"
#include "bits.h"
#include "ieee754.h"
#include "parse.h"
#include "scope.h"
#include "token.h"
#include "symbol.h"
#include "target.h"
#include "expression.h"
#include "utils.h"

struct symbol *current_fn;

struct ident bad_address_space = { .len = 6, .name = "bad AS", };

static struct symbol *evaluate_cast_expr(struct expression *expr,
					 bool suppress_warn, bool suppress_err);
static void freeze_or_capture_expr_layout(struct expression *expr, struct symbol *ctype);

static bool decl_in_same_function(const struct symbol *prev,
				  const struct symbol *sym)
{
	struct scope *s;

	if (!prev->scope || !sym->scope)
		return false;
	if (toplevel(prev->scope) && toplevel(sym->scope))
		return true;
	for (s = sym->scope; s; s = s->next) {
		if (s == prev->scope)
			return true;
		if (s->is_func_scope || s == s->next)
			break;
	}
	return false;
}

static void examine_fn_arguments(struct symbol *fn);

static bool has_unprototyped_fn_rec(struct symbol *sym, int depth,
				    struct sym_visit_set *vis)
{
	struct symbol *arg;

again:
	if (!sym || depth > 128)
		return false;

	switch (sym->type) {
	case SYM_NODE:
	case SYM_PTR:
	case SYM_ARRAY:
		sym = sym->ctype.base_type;
		depth++;
		goto again;
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		return true;
	case SYM_FN: {
		struct sym_visit_set local_vis;
		bool owns_vis = !vis;
		bool res = false;

		if (sym->no_proto && !sym->kr_args)
			return true;
		if (owns_vis) {
			sym_visit_init(&local_vis);
			vis = &local_vis;
		}
		if (!sym_visit_insert(vis, sym))
			goto out;
		if (has_unprototyped_fn_rec(sym->ctype.base_type, depth + 1, vis)) {
			res = true;
			goto out;
		}
		FOR_EACH_PTR(sym->arguments, arg) {
			if (has_unprototyped_fn_rec(arg, depth + 1, vis)) {
				res = true;
				break;
			}
		} END_FOR_EACH_PTR(arg);
out:
		if (owns_vis)
			sym_visit_free(&local_vis);
		return res;
	}
	default:
		return false;
	}
}

bool has_unprototyped_fn(struct symbol *sym, int depth)
{
	return has_unprototyped_fn_rec(sym, depth, NULL);
}

static void promote_kr_arg(struct ctype *c);
static struct symbol *cond_ptr_composite_align(struct symbol *ltype,
					       struct symbol *rtype,
					       struct symbol *lbase,
					       struct symbol *rbase);

static struct symbol *merge_composite_type(struct symbol *t1,
					   struct symbol *t2,
					   bool preserve_fn_args,
					   int depth)
{
	struct symbol *res;

	if (!t1 || !t2 || t1 == t2 || depth > 32)
		return t1;

	if (t1->type == SYM_NODE) {
		struct symbol *nb = merge_composite_type(t1->ctype.base_type, t2,
							 preserve_fn_args,
							 depth + 1);
		if (nb == t1->ctype.base_type)
			return t1;
		res = alloc_symbol(t1->pos, SYM_NODE);
		sym_copy(res, t1);
		res->expanding = 0;
		res->ctype.base_type = nb;
		return res;
	}
	if (t2->type == SYM_NODE)
		return merge_composite_type(t1, t2->ctype.base_type,
					    preserve_fn_args, depth + 1);
	if (t1->type != t2->type)
		return t1;

	switch (t1->type) {
	case SYM_PTR: {
		struct symbol *b1 = examine_pointer_target(t1);
		struct symbol *b2 = examine_pointer_target(t2);
		struct symbol *nb = merge_composite_type(b1, b2, false,
							 depth + 1);
		struct symbol *aligned = cond_ptr_composite_align(t1, t2,
								  b1, b2);
		if (nb == b1)
			return aligned;
		res = alloc_symbol(aligned->pos, SYM_PTR);
		sym_copy(res, aligned);
		res->aux = NULL;
		res->expanding = 0;
		res->ctype.base_type = nb;
		return res;
	}
	case SYM_ARRAY: {
		struct symbol *b1 = t1->ctype.base_type;
		struct symbol *b2 = t2->ctype.base_type;
		struct symbol *nb = merge_composite_type(b1, b2, false,
							 depth + 1);
		unsigned int td_align = (t1->typedef_alignment &&
					 t2->typedef_alignment) ?
			(t1->typedef_alignment < t2->typedef_alignment ?
			 t1->typedef_alignment : t2->typedef_alignment) : 0;
		unsigned int td_locked = !td_align ? 0 :
			(td_align == t1->typedef_alignment &&
			 td_align == t2->typedef_alignment ?
			 (t1->typedef_align_locked || t2->typedef_align_locked) :
			 (td_align == t1->typedef_alignment ?
			  t1->typedef_align_locked : t2->typedef_align_locked));
		unsigned long a1 = sym_access_align(t1);
		unsigned long a2 = sym_access_align(t2);
		unsigned long base_a = a1;
		unsigned long min_a;
		unsigned int ca_align;

		if (sym_extra_get(t1, container_align) && (!a1 || sym_extra_get(t1, container_align) < a1))
			a1 = sym_extra_get(t1, container_align);
		if (sym_extra_get(t2, container_align) && (!a2 || sym_extra_get(t2, container_align) < a2))
			a2 = sym_extra_get(t2, container_align);
		min_a = (!a1 || (a2 && a2 < a1)) ? a2 : a1;
		ca_align = (min_a && (!base_a || min_a < base_a)) ?
			   (unsigned int)min_a : 0;
		if (nb == b1 &&
		    td_align == t1->typedef_alignment &&
		    td_locked == t1->typedef_align_locked &&
		    ca_align == sym_extra_get(t1, container_align))
			return t1;
		res = alloc_symbol(t1->pos, SYM_ARRAY);
		sym_copy(res, t1);
		res->aux = NULL;
		sym_extra_set(res, orig_array, sym_extra_get(t1, orig_array) ? sym_extra_get(t1, orig_array) : t1);
		res->expanding = 0;
		res->ctype.base_type = nb;
		res->typedef_alignment = td_align;
		res->typedef_align_locked = td_locked;
		sym_extra_set(res, container_align, ca_align);
		sym_extra_set(res, vla_freezes, dup_symbol_list(sym_extra_get(t1, vla_freezes)));
		return res;
	}
	case SYM_FN: {
		struct symbol *r1 = t1->ctype.base_type;
		struct symbol *r2 = t2->ctype.base_type;
		struct symbol *nr = merge_composite_type(r1, r2, false,
							 depth + 1);

		unsigned int td_align =
			t1->typedef_alignment == t2->typedef_alignment ?
			t1->typedef_alignment : 0;
		unsigned int td_locked = td_align ?
			(t1->typedef_align_locked || t2->typedef_align_locked) : 0;

		if (t1->no_proto && !t1->kr_args &&
		    (!t2->no_proto || (!preserve_fn_args && t2->kr_args))) {
			if (!t2->no_proto && preserve_fn_args &&
			    !ptr_list_empty((struct ptr_list *)t2->arguments)) {
				if (nr == r1 &&
				    td_align == t1->typedef_alignment &&
				    td_locked == t1->typedef_align_locked)
					return t1;
				res = alloc_symbol(t1->pos, SYM_FN);
				sym_copy(res, t1);
				res->aux = NULL;
				res->expanding = 0;
				res->ctype.base_type = nr;
				res->typedef_alignment = td_align;
				res->typedef_align_locked = td_locked;
				return res;
			}
			res = alloc_symbol(t1->pos, SYM_FN);
			sym_copy(res, t1);
			res->aux = NULL;
			res->expanding = 0;
			res->ctype.base_type = nr;
			res->typedef_alignment = td_align;
			res->typedef_align_locked = td_locked;
			if (t2->no_proto && t2->kr_args) {
				res->arguments = t2->arguments;
				res->variadic = t2->variadic;
				res->no_proto = 1;
				res->kr_args = 1;
				sym_extra_set(res, kr_proto, sym_extra_get(t2, kr_proto));
			} else {
				res->arguments = preserve_fn_args ? t1->arguments
								  : t2->arguments;
				res->no_proto = 0;
			}
			return res;
		}
		if ((!t1->no_proto || t1->kr_args) &&
		    (!t2->no_proto || t2->kr_args)) {
			struct symbol_list *new_args = NULL;
			struct symbol *a1, *a2;
			unsigned int saved_exp1 = t1->expanding;
			unsigned int saved_exp2 = t2->expanding;
			bool force_proto = !preserve_fn_args &&
				(!t1->no_proto || !t2->no_proto) &&
				(t1->no_proto || t1->kr_args ||
				 t2->no_proto || t2->kr_args);
			bool promote_1 = !preserve_fn_args &&
				(!t1->no_proto || !t2->no_proto) &&
				t1->kr_args;
			bool promote_2 = (!t1->no_proto || !t2->no_proto) &&
				t2->kr_args;
			bool args_changed = false;

			t1->expanding = 1;
			t2->expanding = 1;
			examine_fn_arguments(t1);
			examine_fn_arguments(t2);
			PREPARE_PTR_LIST(t1->arguments, a1);
			PREPARE_PTR_LIST(t2->arguments, a2);
			while (a1 && a2) {
				struct symbol *ma1 = a1, *ma2 = a2;

				if (promote_1) {
					struct ctype c1 = a1->ctype;

					promote_kr_arg(&c1);
					if (c1.base_type != a1->ctype.base_type ||
					    c1.modifiers != a1->ctype.modifiers ||
					    c1.as != a1->ctype.as) {
						ma1 = alloc_symbol(a1->pos, SYM_NODE);
						sym_copy(ma1, a1);
						ma1->ctype = c1;
						ma1->examined = 0;
						examine_symbol_type(ma1);
					}
				}
				if (promote_2) {
					struct ctype c2 = a2->ctype;

					promote_kr_arg(&c2);
					if (c2.base_type != a2->ctype.base_type ||
					    c2.modifiers != a2->ctype.modifiers ||
					    c2.as != a2->ctype.as) {
						ma2 = alloc_symbol(a2->pos, SYM_NODE);
						sym_copy(ma2, a2);
						ma2->ctype = c2;
						ma2->examined = 0;
						examine_symbol_type(ma2);
					}
				}
				if (preserve_fn_args) {
					struct symbol *nb =
						merge_composite_type(
							ma1->ctype.base_type,
							ma2->ctype.base_type,
							false, depth + 1);
					if (ma1 == a1 && nb != a1->ctype.base_type)
						a1->ctype.base_type = nb;
				} else {
					struct symbol *na =
						merge_composite_type(
							ma1, ma2, false,
							depth + 1);
					if (na != a1)
						args_changed = true;
					add_symbol(&new_args, na);
				}
				NEXT_PTR_LIST(a1);
				NEXT_PTR_LIST(a2);
			}
			FINISH_PTR_LIST(a2);
			FINISH_PTR_LIST(a1);
			t2->expanding = saved_exp2;
			t1->expanding = saved_exp1;
			if (!args_changed && nr == r1 &&
			    td_align == t1->typedef_alignment &&
			    td_locked == t1->typedef_align_locked &&
			    !force_proto) {
				free_ptr_list(&new_args);
				return t1;
			}
			res = alloc_symbol(t1->pos, SYM_FN);
			sym_copy(res, t1);
			res->aux = NULL;
			res->expanding = 0;
			res->ctype.base_type = nr;
			res->typedef_alignment = td_align;
			res->typedef_align_locked = td_locked;
			if (force_proto) {
				res->no_proto = 0;
				res->kr_args = 0;
				sym_extra_set(res, kr_proto, NULL);
			}
			if (args_changed)
				res->arguments = new_args;
			else
				free_ptr_list(&new_args);
			return res;
		}
		if (nr == r1 && td_align == t1->typedef_alignment &&
		    td_locked == t1->typedef_align_locked)
			return t1;
		res = alloc_symbol(t1->pos, SYM_FN);
		sym_copy(res, t1);
		res->aux = NULL;
		res->expanding = 0;
		res->ctype.base_type = nr;
		res->typedef_alignment = td_align;
		res->typedef_align_locked = td_locked;
		return res;
	}
	default:
		return t1;
	}
}

/*
 * Per C11 6.2.7p3-p5, if a declaration containing an unprototyped function
 * type (directly or nested in pointers, arrays, return types, or parameters)
 * redeclares visible compatible declarations, form the recursive composite
 * type on fresh type nodes (so shared typedef nodes are not mutated) only
 * when compatible, so check_duplicates() still reports incompatible
 * redeclarations.
 */
static bool type_has_reduced_align_rec(struct symbol *sym, int depth,
				       struct sym_visit_set *vis)
{
	struct symbol *arg;

again:
	if (!sym || depth > 64)
		return false;
	if (sym_extra_get(sym, container_align) || sym->packed)
		return true;
	switch (sym->type) {
	case SYM_NODE:
	case SYM_PTR:
	case SYM_ARRAY:
		if (sym->typedef_alignment)
			return true;
		if (sym->explicit_alignment) {
			unsigned long base_a = sym_access_align(sym->ctype.base_type);

			if (!base_a || sym->explicit_alignment < base_a)
				return true;
		}
		sym = sym->ctype.base_type;
		depth++;
		goto again;
	case SYM_FN:
		if (!sym_visit_insert(vis, sym))
			return false;
		if (type_has_reduced_align_rec(sym->ctype.base_type,
					       depth + 1, vis))
			return true;
		FOR_EACH_PTR(sym->arguments, arg) {
			if (type_has_reduced_align_rec(arg, depth + 1, vis))
				return true;
		} END_FOR_EACH_PTR(arg);
		return false;
	default:
		return false;
	}
}

static bool has_align_redecl_prev(struct symbol *sym, struct symbol *td_src)
{
	struct sym_visit_set vis;
	bool found = false;
	int pass;

	sym_visit_init(&vis);
	if (type_has_reduced_align_rec(sym, 0, &vis)) {
		sym_visit_free(&vis);
		return true;
	}
	for (pass = 0; pass < 2 && !found; pass++) {
		struct symbol *prev = pass == 0 ? sym_extra_get(sym, visible_same) : td_src;

		for (; prev; prev = sym_extra_get(prev, visible_same)) {
			if (in_earlier_translation_unit(prev))
				continue;
			if (type_is_context_dependent(prev) &&
			    !decl_in_same_function(prev, sym))
				continue;
			if (type_has_reduced_align_rec(prev, 0, &vis)) {
				found = true;
				break;
			}
		}
	}
	sym_visit_free(&vis);
	return found;
}

struct symbol *inherit_composite_prototype(struct symbol *sym,
					   struct symbol *base_type)
{
	struct symbol *cur = base_type;
	struct symbol *prev;
	struct symbol *td_src;
	unsigned int saved_expanding;
	bool preserve_fn_args;
	bool is_kr;
	bool need_proto;
	bool check_align;
	int pass;

	td_src = (sym_extra_get(sym, typedef_source) && in_preamble(sym_extra_get(sym, typedef_source)) &&
		  sym_extra_get(sym_extra_get(sym, typedef_source), visible_same)) ? sym_extra_get(sym, typedef_source) : NULL;
	if (sym->type != SYM_NODE || sym->ctype.base_type != base_type ||
	    (!sym_extra_get(sym, visible_same) && !td_src))
		return base_type;

	is_kr = base_type->type == SYM_FN && base_type->kr_args;
	need_proto = has_unprototyped_fn(base_type, 0) ||
		     (is_kr && (!sym_extra_get(base_type, kr_proto) ||
				has_unprototyped_fn(sym_extra_get(base_type, kr_proto), 0)));
	check_align = (base_type->type == SYM_FN ||
		       base_type->type == SYM_PTR ||
		       base_type->type == SYM_ARRAY ||
		       base_type->type == SYM_BASETYPE ||
		       base_type->type == SYM_STRUCT ||
		       base_type->type == SYM_UNION) &&
		      has_align_redecl_prev(sym, td_src);
	if (!need_proto && !check_align)
		return base_type;

	saved_expanding = base_type->expanding;
	preserve_fn_args = base_type->type == SYM_FN &&
			   (base_type->stmt || base_type->inline_stmt);

	for (pass = 0; pass < 2; pass++) {
		prev = pass == 0 ? sym_extra_get(sym, visible_same) : td_src;
		for (; prev; prev = sym_extra_get(prev, visible_same)) {
			struct symbol *pbase, *merged;
			struct ctype cur_ctype;
			unsigned long ignore = 0;

			if (in_earlier_translation_unit(prev))
				continue;
			if (type_is_context_dependent(prev) &&
			    !decl_in_same_function(prev, sym))
				continue;
			refresh_preamble_fn_sig(prev);
			if (!prev->examined)
				clone_tu0_preamble_symbol_type(prev);
			examine_symbol_type(prev);
			pbase = get_base_type(prev);
			if (!pbase)
				continue;
			cur_ctype = sym->ctype;
			cur_ctype.base_type = cur;
			if (pass == 1)
				ignore = MOD_QUALIFIER | MOD_ATOMIC | MOD_FUN_ATTR;
			else if (sym->namespace != NS_TYPEDEF &&
				 cur->type == SYM_FN)
				ignore = MOD_FUN_ATTR;
			if (type_difference(&cur_ctype, &prev->ctype, ignore, ignore))
				break;
			merged = merge_composite_type(cur, pbase, preserve_fn_args, 0);
			if (merged != cur) {
				if (saved_expanding) {
					if (cur != base_type)
						cur->expanding = 0;
					merged->expanding = 1;
				}
				cur = merged;
				sym->ctype.base_type = cur;
				is_kr = cur->type == SYM_FN && cur->kr_args;
			}
			if (cur->type == SYM_ARRAY ||
			    cur->type == SYM_BASETYPE ||
			    cur->type == SYM_STRUCT ||
			    cur->type == SYM_UNION) {
				unsigned long max_exp = 0;
				unsigned long sa = sym_access_align(sym);
				struct symbol *q;

				if (decl_has_explicit_alignment(sym) && sa > max_exp)
					max_exp = sa;
				for (q = sym_extra_get(sym, visible_same); q; q = sym_extra_get(q, visible_same)) {
					unsigned long qa;

					if (in_earlier_translation_unit(q))
						continue;
					qa = sym_access_align(q);
					if (decl_has_explicit_alignment(q) && qa > max_exp)
						max_exp = qa;
				}
				if (max_exp) {
					if (!sa || max_exp < sa)
						sym_extra_set(sym, container_align, (unsigned int)max_exp);
					else
						sym_extra_set(sym, container_align, 0);
					if (prev->namespace == NS_SYMBOL &&
					    !in_earlier_translation_unit(prev) &&
					    !decl_has_explicit_alignment(prev)) {
						unsigned long pa = sym_access_align(prev);

						if (!pa || max_exp < pa)
							sym_extra_set(prev, container_align,
								      (unsigned int)max_exp);
						else
							sym_extra_set(prev, container_align, 0);
					}
				} else if (sym_extra_get(cur, container_align) &&
					   (!sa || sym_extra_get(cur, container_align) < sa) &&
					   (!sym_extra_get(sym, container_align) ||
					    sym_extra_get(cur, container_align) < sym_extra_get(sym, container_align))) {
					sym_extra_set(sym, container_align, sym_extra_get(cur, container_align));
				}
			}
			if (is_kr && pbase->type == SYM_FN &&
			    (!pbase->no_proto || sym_extra_get(cur, kr_proto))) {
				struct symbol *kp = sym_extra_get(cur, kr_proto);

				if (!kp) {
					kp = alloc_symbol(cur->pos, SYM_FN);
					sym_copy(kp, cur);
					kp->aux = NULL;
					kp->expanding = 0;
					kp->arguments = pbase->arguments;
					kp->variadic = pbase->variadic;
					kp->no_proto = 0;
					kp->kr_args = 0;
					kp->stmt = NULL;
					kp->inline_stmt = NULL;
					sym_extra_set(kp, kr_proto, NULL);
				}
				kp = merge_composite_type(kp, pbase, false, 0);
				sym_extra_set(cur, kr_proto, merge_composite_type(kp, cur, false, 0));
			}
			if (!check_align && !has_unprototyped_fn(cur, 0) &&
			    (!is_kr || (sym_extra_get(cur, kr_proto) &&
					!has_unprototyped_fn(sym_extra_get(cur, kr_proto), 0))))
				break;
		}
		if (!check_align && !has_unprototyped_fn(cur, 0) &&
		    (!is_kr || (sym_extra_get(cur, kr_proto) &&
				!has_unprototyped_fn(sym_extra_get(cur, kr_proto), 0))))
			break;
	}
	if (cur != base_type)
		cur->expanding = 0;
	return cur;
}

static inline int valid_expr_type(struct expression *expr)
{
	return expr && valid_type(expr->ctype);
}

static inline int valid_subexpr_type(struct expression *expr)
{
	return valid_expr_type(expr->left)
	    && valid_expr_type(expr->right);
}

static struct symbol *unqualify_type(struct symbol *ctype)
{
	if (!ctype)
		return ctype;
	if (ctype->type == SYM_NODE && (ctype->ctype.modifiers & MOD_QUALIFIER)) {
		struct symbol *unqual = alloc_symbol(ctype->pos, 0);

		sym_copy(unqual, ctype);
		unqual->ctype.modifiers &= ~MOD_QUALIFIER;
		return unqual;
	}
	return ctype;
}

static void freeze_or_capture_symbol(struct symbol *ctype);
static void refreeze_uneval_expr(struct expression *expr, int depth);
static void freeze_vm_type_vlas(struct symbol *type, int depth);
static void reevaluate_child(struct expression *e);
static bool type_needs_probe_clone(struct symbol *sym, int depth);

static unsigned char constexpr_value_flags(struct symbol *type)
{
	if (type && is_float_type(type))
		return CEF_SET_FLOAT;
	if (is_int_or_restricted_type(type))
		return CEF_SET_ICE;
	return CEF_ADDR;
}

static bool is_preamble_inline_def(const struct symbol *sym);

static struct symbol *maybe_clone_tu0_preamble_type(struct symbol *type)
{
	if (!input_stream_tu_gen && first_file_stream != INT_MAX && type)
		return clone_preamble_typeof_type(type);
	return type;
}

void clone_tu0_preamble_symbol_type(struct symbol *sym)
{
	if (input_stream_tu_gen || first_file_stream == INT_MAX ||
	    !sym || !in_preamble(sym) || sym->type != SYM_NODE ||
	    sym->namespace == NS_TYPEDEF || !sym->ctype.base_type ||
	    is_preamble_inline_def(sym))
		return;
	if (sym->ctype.base_type->type == SYM_FN) {
		struct symbol *fn = sym->ctype.base_type;
		struct symbol *arg;

		if (fn->ctype.base_type)
			fn->ctype.base_type =
				clone_preamble_typeof_type(fn->ctype.base_type);
		FOR_EACH_PTR(fn->arguments, arg) {
			if (arg->type == SYM_NODE && arg->ctype.base_type)
				arg->ctype.base_type =
					clone_preamble_typeof_type(arg->ctype.base_type);
		} END_FOR_EACH_PTR(arg);
	} else {
		sym->ctype.base_type =
			clone_preamble_typeof_type(sym->ctype.base_type);
	}
}

static struct symbol *evaluate_symbol_expression(struct expression *expr)
{
	struct expression *addr;
	struct symbol *sym = expr->symbol;
	struct symbol *base_type;

	if (!sym) {
		expression_error(expr, "undefined identifier '%s'", show_ident(expr->symbol_name));
		return NULL;
	}
	if (sym->underspecified) {
		expression_error(expr,
				 "underspecified symbol '%s' used in its own initializer",
				 show_ident(sym->ident));
		return NULL;
	}

	refresh_preamble_fn_sig(sym);

	if (!sym->evaluated &&
	    ((sym->uneval_decl && (parse_uneval_depth || unevaluated_expr_depth) &&
	      ((sym->ctype.modifiers & MOD_CONSTEXPR) ||
	       (!sym->examined && sym->ctype.base_type == &autotype_ctype))) ||
	     (inline_fn_body_depth && in_preamble(sym) &&
	      ((sym->ctype.modifiers & MOD_CONSTEXPR) ||
	       (!sym->examined &&
		(sym->ctype.base_type == &autotype_ctype ||
		 type_needs_probe_clone(sym->ctype.base_type, 0))))))) {
		unsigned int saved_uneval = unevaluated_expr_depth;
		struct symbol *probe = clone_probe_symbol(sym);

		if (!probe) {
			if (sym->ctype.modifiers & MOD_CONSTEXPR)
				expression_error(expr,
						 "initializer of constexpr symbol '%s' too complex to evaluate",
						 show_ident(sym->ident));
			return NULL;
		}
		probe->uneval_decl = 1;
		unevaluated_expr_depth++;
		if (probe->ctype.modifiers & MOD_CONSTEXPR)
			evaluate_symbol(probe);
		else
			examine_symbol_type(probe);
		unevaluated_expr_depth = saved_uneval;
		sym = probe;
	} else {
		if (!sym->examined)
			clone_tu0_preamble_symbol_type(sym);
		examine_symbol_type(sym);
		if (in_preamble(sym) && sym_extra_get(sym, visible_same) &&
		    sym->ctype.base_type)
			sym->ctype.base_type =
				inherit_composite_prototype(sym,
							    sym->ctype.base_type);
		if (!input_stream_tu_gen && first_file_stream != INT_MAX &&
		    in_preamble(sym))
			save_preamble_tu0_sig(sym);
		if (sym->evaluated && !sym->expanding &&
		    ((sym->ctype.modifiers &
		      (MOD_STATIC | MOD_TLS | MOD_TOPLEVEL | MOD_CONSTEXPR |
		       MOD_EXTERN)) ||
		     (sym->ctype.base_type &&
		      sym->ctype.base_type->type == SYM_FN)) &&
		    ((sym->suppressed_eval_warn && !eval_warnings_suppressed()) ||
		     (sym->suppressed_eval_err && !suppress_errors)))
			evaluate_symbol(sym);
		if (sym->ctype.modifiers & MOD_CONSTEXPR) {
			unsigned int saved_uneval = unevaluated_expr_depth;
			if (!sym->uneval_decl)
				unevaluated_expr_depth = 0;
			evaluate_symbol(sym);
			unevaluated_expr_depth = saved_uneval;
		} else if (sym->uneval_decl && sym->evaluated && !sym->ident &&
			   sym->initializer &&
			   sym->initializer->type == EXPR_INITIALIZER) {
			freeze_or_capture_symbol(sym);
		}
	}
	if (!sym->ident && sym->evaluated && sym->initializer &&
	    sym->initializer->needs_reeval)
		reevaluate_child(sym->initializer);

	base_type = get_base_type(sym);
	if (!base_type) {
		expression_error(expr, "identifier '%s' has no type", show_ident(expr->symbol_name));
		return NULL;
	}
	base_type = inherit_composite_prototype(sym, base_type);
	if (base_type->type == SYM_STRUCT || base_type->type == SYM_UNION)
		freeze_or_capture_expr_layout(expr, base_type);
	track_preamble_static_access(sym, !unevaluated_expr_depth);

	addr = alloc_expression(expr->pos, EXPR_SYMBOL);
	addr->symbol = sym;
	addr->symbol_name = expr->symbol_name;
	addr->ctype = &lazy_ptr_ctype;	/* Lazy evaluation: we need to do a proper job if somebody does &sym */
	addr->flags = expr->flags;
	expr->type = EXPR_PREOP;
	expr->op = '*';
	expr->unop = addr;
	expr->flags = CEF_NONE;
	if (sym->ctype.modifiers & MOD_CONSTEXPR)
		expr->flags = constexpr_value_flags(base_type);

	/* The type of a symbol is the symbol itself! */
	expr->ctype = sym;
	return sym;
}

static struct symbol *evaluate_string(struct expression *expr)
{
	struct symbol *sym = alloc_symbol(expr->pos, SYM_NODE);
	struct symbol *array = alloc_symbol(expr->pos, SYM_ARRAY);
	struct expression *addr = alloc_expression(expr->pos, EXPR_SYMBOL);
	struct expression *initstr = alloc_expression(expr->pos, EXPR_STRING);
	unsigned int length = expr->string->length;
	struct symbol *char_type = expr->wide ? wchar_ctype :
		(expr->utf8 && standard >= STANDARD_C23) ? &uchar_ctype : &char_ctype;

	sym->array_size = alloc_const_expression(expr->pos, length);
	sym->bit_size = length * char_type->bit_size;
	sym->ctype.alignment = char_type->ctype.alignment;
	sym->string = 1;
	sym->ctype.modifiers = MOD_STATIC;
	sym->ctype.base_type = array;
	sym->initializer = initstr;
	sym->examined = 1;
	sym->evaluated = 1;
	sym->evaluated_tag_gen = tag_def_gen;

	initstr->ctype = sym;
	initstr->wide = expr->wide;
	initstr->utf8 = expr->utf8;
	initstr->string = expr->string;

	array->array_size = sym->array_size;
	array->bit_size = sym->bit_size;
	array->ctype.alignment = char_type->ctype.alignment;
	array->ctype.modifiers = MOD_STATIC;
	array->ctype.base_type = char_type;
	array->examined = 1;
	array->evaluated = 1;
	
	addr->symbol = sym;
	addr->ctype = &lazy_ptr_ctype;
	addr->flags = CEF_ADDR;

	expr->type = EXPR_PREOP;
	expr->op = '*';
	expr->unop = addr;  
	expr->ctype = sym;
	return sym;
}

/* Integer promotion helper lives in symbol.h so linearize_switch matches. */

/*
 * After integer promotons:
 * If both types are the same
 *   -> no conversion needed
 * If the types have the same signedness (their rank must be different)
 *   -> convert to the type of the highest rank
 * If rank(unsigned type) >= rank(signed type)
 *   -> convert to the unsigned type
 * If size(signed type) > size(unsigned type)
 *   -> convert to the signed type
 * Otherwise
 *   -> convert to the unsigned type corresponding to the signed type.
 */
static struct symbol *bigger_int_type(struct symbol *left, struct symbol *right)
{
	static struct symbol *unsigned_types[] = {
		[0] = &uint_ctype,
		[1] = &ulong_ctype,
		[2] = &ullong_ctype,
		[3] = &uint128_ctype,
	};
	unsigned long lmod, rmod;
	struct symbol *stype, *utype;

	left = integer_promotion(left);
	right = integer_promotion(right);

	if (left == right)
		return left;

	if (is_bitint_type(left) || is_bitint_type(right)) {
		int lwidth = effective_int_width(left);
		int rwidth = effective_int_width(right);
		int lunsigned = (left->ctype.modifiers & MOD_UNSIGNED) != 0;
		int runsigned = (right->ctype.modifiers & MOD_UNSIGNED) != 0;
		int uwidth, swidth;

		if (lunsigned == runsigned) {
			if (lwidth > rwidth)
				return left;
			if (rwidth > lwidth)
				return right;
			return is_bitint_type(left) ? right : left;
		}

		if (lunsigned) {
			utype = left;
			stype = right;
			uwidth = lwidth;
			swidth = rwidth;
		} else {
			utype = right;
			stype = left;
			uwidth = rwidth;
			swidth = lwidth;
		}

		if (uwidth > swidth)
			return utype;
		if (uwidth == swidth) {
			if (!is_bitint_type(utype) || is_bitint_type(stype))
				return utype;
			return unsigned_types[stype->rank];
		}
		return stype;
	}

	lmod = left->ctype.modifiers;
	rmod = right->ctype.modifiers;
	if (((lmod ^ rmod) & MOD_UNSIGNED) == 0)
		return (left->rank > right->rank) ? left : right;
	if (lmod & MOD_UNSIGNED) {
		utype = left;
		stype = right;
	} else {
		stype = left;
		utype = right;
	}
	if (utype->rank >= stype->rank)
		return utype;
	if (stype->bit_size > utype->bit_size)
		return stype;
	utype = unsigned_types[stype->rank];
	return utype;
}

static struct symbol *base_type(struct symbol *node, unsigned long *modp, struct ident **asp)
{
	unsigned long mod = 0;
	struct ident *as = NULL;

	while (node) {
		mod |= node->ctype.modifiers;
		if (node->type != SYM_PTR)
			combine_address_space(node->pos, &as, node->ctype.as);
		if (node->type == SYM_NODE) {
			node = node->ctype.base_type;
			continue;
		}
		break;
	}
	*modp = mod & ~MOD_IGNORE;
	*asp = as;
	return node;
}

#define MOD_IGN (MOD_QUALIFIER | MOD_FUN_ATTR)

static inline struct symbol *symbol_tag_origin(struct symbol *t)
{
	struct symbol *b;
	int depth = 0;

	if (!t)
		return NULL;
	if (sym_extra_get(t, tag_origin))
		t = sym_extra_get(t, tag_origin);
	if (t->type != SYM_NODE && t->type != SYM_RESTRICT)
		return t;
	b = t->ctype.base_type;
	while (b && depth++ < 16) {
		if (b->type == SYM_NODE ||
		    ((b->type == SYM_TYPEOF || b->type == SYM_TYPEOF_UNQUAL) &&
		     !b->initializer)) {
			b = b->ctype.base_type;
			continue;
		}
		break;
	}
	if (b && b->type == SYM_ENUM &&
	    b->ctype.base_type &&
	    b->ctype.base_type->type == SYM_RESTRICT &&
	    b->ctype.base_type->enum_tag_restrict)
		t = b->ctype.base_type;
	return t;
}

static inline struct symbol *restrict_enum_base(struct symbol *r)
{
	struct symbol *b = r ? r->ctype.base_type : NULL;
	int depth = 0;

	while (b && depth++ < 16) {
		if (b->type == SYM_NODE ||
		    ((b->type == SYM_TYPEOF || b->type == SYM_TYPEOF_UNQUAL) &&
		     !b->initializer)) {
			b = b->ctype.base_type;
			continue;
		}
		break;
	}
	return (b && b->type == SYM_ENUM) ? b : NULL;
}

static struct symbol *unrestricted_type(struct symbol *type);

static inline bool same_restrict_type(struct symbol *a, struct symbol *b)
{
	struct symbol *ea, *eb;

	if (a == b)
		return true;
	if (!a || !b || a->type != b->type)
		return false;
	if (a->type == SYM_FOULED) {
		a = a->ctype.base_type;
		b = b->ctype.base_type;
	}
	if (!a || !b || a->type != SYM_RESTRICT || b->type != SYM_RESTRICT)
		return false;
	if (symbol_tag_origin(a) != symbol_tag_origin(b))
		return false;
	if (!a->examined)
		examine_symbol_type(a);
	if (!b->examined)
		examine_symbol_type(b);
	if (a->type == SYM_NODE && a->ctype.base_type &&
	    a->ctype.base_type->type == SYM_ENUM &&
	    a->ctype.base_type->ctype.base_type &&
	    a->ctype.base_type->ctype.base_type->type == SYM_RESTRICT)
		a = a->ctype.base_type->ctype.base_type;
	if (b->type == SYM_NODE && b->ctype.base_type &&
	    b->ctype.base_type->type == SYM_ENUM &&
	    b->ctype.base_type->ctype.base_type &&
	    b->ctype.base_type->ctype.base_type->type == SYM_RESTRICT)
		b = b->ctype.base_type->ctype.base_type;
	if (a == b)
		return true;
	if (a->type != SYM_RESTRICT || b->type != SYM_RESTRICT)
		return false;
	if (a->bit_size != b->bit_size || a->bit_size <= 0)
		return false;
	if (a->rank != b->rank)
		return false;
	if (is_bool_underlying_type(a) != is_bool_underlying_type(b))
		return false;
	if ((a->ctype.modifiers & (MOD_SIGNED | MOD_UNSIGNED | MOD_BITINT)) !=
	    (b->ctype.modifiers & (MOD_SIGNED | MOD_UNSIGNED | MOD_BITINT)))
		return false;
	if (a->bitint_width != b->bitint_width)
		return false;
	if (!a->enum_tag_restrict && !b->enum_tag_restrict) {
		ea = restrict_enum_base(a);
		eb = restrict_enum_base(b);
		if ((ea != NULL) != (eb != NULL))
			return false;
		if (ea && symbol_tag_origin(ea) != symbol_tag_origin(eb))
			return false;
		if (!ea && !a->bitint_width) {
			struct symbol *ua = unrestricted_type(a);
			struct symbol *ub = unrestricted_type(b);

			if (canonical_int_type(ua) != canonical_int_type(ub))
				return false;
		}
	}
	return true;
}

static int is_same_type(struct expression *expr, struct symbol *new)
{
	struct symbol *old = expr->ctype;
	unsigned long oldmod, newmod;
	struct ident *oldas, *newas;

	old = base_type(old, &oldmod, &oldas);
	new = base_type(new, &newmod, &newas);

	/* Same base type, same address space? */
	if ((old == new || same_restrict_type(old, new) ||
	     (old->type == SYM_ENUM && new->type == SYM_ENUM &&
	      symbol_tag_origin(old) == symbol_tag_origin(new) &&
	      old->ctype.base_type == new->ctype.base_type)) &&
	    oldas == newas) {
		unsigned long difmod;

		/* Check the modifier bits. */
		difmod = (oldmod ^ newmod) & ~MOD_NOCAST;

		/* Exact same type? */
		if (!difmod)
			return 1;

		/*
		 * Not the same type, but differs only in "const".
		 * Don't warn about MOD_NOCAST.
		 */
		if (difmod == MOD_CONST)
			return 0;
	}
	if (old->type == SYM_PTR && new->type == SYM_PTR && oldas == newas &&
	    (oldmod & MOD_NOCAST) == (newmod & MOD_NOCAST)) {
		if (!type_difference(&old->ctype, &new->ctype,
				     MOD_IGN | MOD_NODEREF, MOD_IGN | MOD_NODEREF) ||
		    ((oldmod & MOD_NOCAST) && is_void_type(new->ctype.base_type)))
			return 0;
	}
	if ((oldmod | newmod) & MOD_NOCAST) {
		const char *tofrom = "to/from";
		if (!(newmod & MOD_NOCAST))
			tofrom = "from";
		if (!(oldmod & MOD_NOCAST))
			tofrom = "to";
		warning(expr->pos, "implicit cast %s nocast type", tofrom);
	}
	return 0;
}

static void
warn_for_different_enum_types (struct position pos,
			       struct symbol *typea,
			       struct symbol *typeb)
{
	if (!Wenum_mismatch)
		return;
	if (typea->type == SYM_NODE)
		typea = typea->ctype.base_type;
	if (typeb->type == SYM_NODE)
		typeb = typeb->ctype.base_type;

	if (typea == typeb)
		return;

	if (typea->type == SYM_ENUM && typeb->type == SYM_ENUM) {
		if (symbol_tag_origin(typea) == symbol_tag_origin(typeb))
			return;
		warning(pos, "mixing different enum types:");
		info(pos, "   %s", show_typename(typea));
		info(pos, "   %s", show_typename(typeb));
	}
}

static int cast_flags(struct expression *expr, struct expression *target);
static struct symbol *cast_to_bool(struct expression *expr);

/*
 * This gets called for implicit casts in assignments and
 * integer promotion.
 */
static struct expression *cast_to_no_bool(struct expression *old,
					  struct symbol *type)
{
	struct expression *expr;

	warn_for_different_enum_types (old->pos, old->ctype, type);

	if (old->ctype != &null_ctype && is_same_type(old, type))
		return old;

	expr = alloc_expression(old->pos, EXPR_IMPLIED_CAST);
	expr->ctype = type;
	expr->cast_type = type;
	expr->cast_expression = old;
	expr->flags = cast_flags(expr, old);
	return expr;
}

static struct expression * cast_to(struct expression *old, struct symbol *type)
{
	struct expression *expr = cast_to_no_bool(old, type);

	if (expr != old && is_bool_underlying_type(type))
		cast_to_bool(expr);

	return expr;
}

static struct expression *force_cast_to(struct expression *old, struct symbol *type)
{
	struct expression *expr;

	expr = alloc_expression(old->pos, EXPR_FORCE_CAST);
	expr->ctype = type;
	expr->cast_type = type;
	expr->cast_expression = old;
	expr->flags = cast_flags(expr, old);

	if (is_bool_underlying_type(type) &&
	    !is_bool_underlying_type(old->ctype))
		cast_to_bool(expr);

	return expr;
}

enum {
	TYPE_NUM = 1,
	TYPE_BITFIELD = 2,
	TYPE_RESTRICT = 4,
	TYPE_FLOAT = 8,
	TYPE_PTR = 16,
	TYPE_COMPOUND = 32,
	TYPE_FOULED = 64,
	TYPE_FN = 128,
};

static inline int classify_type(struct symbol *type, struct symbol **base)
{
	static int type_class[SYM_BAD + 1] = {
		[SYM_PTR] = TYPE_PTR,
		[SYM_FN] = TYPE_PTR | TYPE_FN,
		[SYM_ARRAY] = TYPE_PTR | TYPE_COMPOUND,
		[SYM_STRUCT] = TYPE_COMPOUND,
		[SYM_UNION] = TYPE_COMPOUND,
		[SYM_BITFIELD] = TYPE_NUM | TYPE_BITFIELD,
		[SYM_RESTRICT] = TYPE_NUM | TYPE_RESTRICT,
		[SYM_FOULED] = TYPE_NUM | TYPE_RESTRICT | TYPE_FOULED,
	};
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	if (type->type == SYM_TYPEOF ||
	    type->type == SYM_TYPEOF_UNQUAL) {
		type = examine_symbol_type(type);
		if (type->type == SYM_NODE)
			type = type->ctype.base_type;
	}
	if (type->type == SYM_ENUM)
		type = type->ctype.base_type;
	if ((type->type == SYM_RESTRICT || type->type == SYM_FOULED) &&
	    (!type->ctype.base_type || type->ctype.base_type == &bad_ctype)) {
		if (base)
			*base = &bad_ctype;
		return 0;
	}
	if (base)
		*base = type;
	if (type->type == SYM_BASETYPE) {
		if (type->ctype.base_type == &int_type)
			return TYPE_NUM;
		if (type->ctype.base_type == &fp_type)
			return TYPE_NUM | TYPE_FLOAT;
	}
	return type_class[type->type];
}

#define is_int(class) ((class & (TYPE_NUM | TYPE_FLOAT)) == TYPE_NUM)

static inline int is_string_type(struct symbol *type)
{
	struct symbol *base;

	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	if (type->type != SYM_ARRAY)
		return 0;
	type = type->ctype.base_type;
	if (classify_type(type, &base) & TYPE_RESTRICT)
		return 0;
	return is_byte_type(type) || is_wchar_type(type);
}

static struct symbol *bad_expr_type(struct expression *expr)
{
	switch (expr->type) {
	case EXPR_BINOP:
	case EXPR_COMPARE:
		if (!valid_subexpr_type(expr))
			break;
		sparse_error(expr->pos, "incompatible types for operation (%s):", show_special(expr->op));
		info(expr->pos, "   %s", show_typename(expr->left->ctype));
		info(expr->pos, "   %s", show_typename(expr->right->ctype));
		break;
	case EXPR_PREOP:
	case EXPR_POSTOP:
		if (!valid_expr_type(expr->unop))
			break;
		sparse_error(expr->pos, "incompatible type for operation (%s):", show_special(expr->op));
		info(expr->pos, "   %s", show_typename(expr->unop->ctype));
		break;
	default:
		break;
	}

	expr->flags = CEF_NONE;
	return expr->ctype = &bad_ctype;
}

/*
 * Check whether @sym is an unsigned integer type. A bitwise type is not an
 * integer type itself but a SYM_RESTRICT symbol on top of an integer type.
 * A SYM_FOULED type is always an integer-promoted signed int. Hence stop at
 * SYM_FOULED (returning false), and look through the node, enum, bitwise and
 * bitfield layers to report whether the type is unsigned. Returns false for
 * signed integer types and for non-integer types.
 */
static bool is_unsigned_restricted_or_int(struct symbol *sym)
{
	while (sym) {
		if (sym->type == SYM_FOULED)
			return false;
		if (sym->type == SYM_NODE || sym->type == SYM_ENUM ||
		    sym->type == SYM_RESTRICT || sym->type == SYM_BITFIELD) {
			if (sym->ctype.modifiers & MOD_UNSIGNED)
				return true;
			if (sym->ctype.modifiers & MOD_SIGNED)
				return false;
			sym = sym->ctype.base_type;
			continue;
		}
		break;
	}
	return sym && (sym->ctype.modifiers & MOD_UNSIGNED);
}

/*
 * Check whether @v must be treated as a restricted value with respect to the
 * bitwise type @type. Returns 0 if @v is an unrestricted value, that is, a
 * value that may be mixed freely with @type because its meaning does not
 * depend on the bit or byte order, and 1 otherwise. The unrestricted values
 * are:
 * - The constant zero.
 * - A constant that has all bits set in @type, either after it has been
 *   extended according to its own signedness (-1, ~0) or after it has been
 *   truncated (~0U for a 16-bit type). ~0U is restricted for a 64-bit type
 *   since zero extension does not set the upper bits.
 * - A regular or forced cast to an integer or bitwise type of one of the
 *   above, except a nonzero value that is cast to an unsigned type that is
 *   narrower than @type.
 */
/* A two's complement integer of up to 128 bits. */
struct wide_int {
	unsigned long long lo, hi;
};

static bool cast_constant_value(struct expression *v, struct wide_int *val);

static int restricted_value_width(struct symbol *type)
{
	struct symbol *base = type;

	while (base && (base->type == SYM_NODE ||
			base->type == SYM_RESTRICT ||
			base->type == SYM_ENUM))
		base = base->ctype.base_type;
	if (base && is_bool_type(base))
		return 1;
	return effective_int_width(type);
}

static int restricted_value(struct expression *v, struct symbol *type)
{
	if (v->type == EXPR_CAST || v->type == EXPR_FORCE_CAST) {
		struct symbol *ctype;
		int cclass = classify_type(v->ctype, &ctype);
		struct expression *leaf = v->cast_expression;

		if (!is_int(cclass))
			return 1;
		if (is_bool_type(v->ctype) ||
		    (is_enum_type(v->ctype) && !(cclass & TYPE_RESTRICT)))
			return 1;
		if (restricted_value(v->cast_expression, ctype))
			return 1;
		while (leaf && (leaf->type == EXPR_CAST || leaf->type == EXPR_FORCE_CAST))
			leaf = leaf->cast_expression;
		if (leaf && leaf->type == EXPR_VALUE &&
		    leaf->value == 0 && leaf->value_hi == 0)
			return 0;
		if (restricted_value_width(ctype) < restricted_value_width(type) &&
		    is_unsigned_restricted_or_int(ctype))
			return 1;
		return 0;
	}
	if (v->type == EXPR_COMPARE) {
		struct symbol *ctype;
		int cclass = v->ctype ? classify_type(v->ctype, &ctype) : 0;
		struct expression *inner;
		struct wide_int rval, lval;

		/* cast_to_bool() lowers non-forced _Bool casts to x != 0. */
		if (v->op != SPECIAL_NOTEQUAL || !is_bool_underlying_type(v->ctype))
			return 1;
		if (!is_int(cclass))
			return 1;
		if (is_bool_type(v->ctype) ||
		    (is_enum_type(v->ctype) && !(cclass & TYPE_RESTRICT)))
			return 1;
		if (!cast_constant_value(v->right, &rval) ||
		    rval.lo != 0 || rval.hi != 0)
			return 1;
		inner = v->left;
		while (inner && inner->type == EXPR_IMPLIED_CAST) {
			if (is_bool_type(inner->ctype) ||
			    (is_enum_type(inner->ctype) &&
			     !is_restricted_type(inner->ctype)))
				return 1;
			inner = inner->cast_expression;
		}
		if (!inner || restricted_value(inner, ctype))
			return 1;
		if (cast_constant_value(v->left, &lval) &&
		    lval.lo == 0 && lval.hi == 0)
			return 0;
		if (restricted_value_width(ctype) < restricted_value_width(type) &&
		    is_unsigned_restricted_or_int(ctype))
			return 1;
		return 0;
	}
	if (v->type != EXPR_VALUE)
		return 1;
	{
		int vclass;

		if (!v->ctype)
			return 1;
		vclass = classify_type(v->ctype, NULL);
		if (!is_int(vclass))
			return 1;
		if (is_bool_type(v->ctype) ||
		    (is_enum_type(v->ctype) && !(vclass & TYPE_RESTRICT)))
			return 1;
	}
	if (v->value != 0 || v->value_hi != 0) {
		int vbits = v->ctype ? restricted_value_width(v->ctype) : 0;
		int tbits = type ? restricted_value_width(type) : 0;
		bool vsigned = v->ctype && !is_unsigned_restricted_or_int(v->ctype);
		unsigned long long lo, hi, tlo, thi, vlo, vhi;

		if (vbits <= 0 || tbits <= 0 || vbits > 128 || tbits > 128)
			return 1;
		vlo = bits_mask_lo(vbits);
		vhi = bits_mask_hi(vbits);
		tlo = bits_mask_lo(tbits);
		thi = bits_mask_hi(tbits);

		if (vbits <= 64) {
			lo = (unsigned long long)bits_extend(v->value, vbits, vsigned);
			hi = (vsigned && (lo & (1ULL << 63))) ? ~0ULL : 0ULL;
		} else {
			if (vsigned && v->value_neg && !v->value_hi) {
				lo = v->value;
				hi = ~0ULL;
			} else {
				lo = v->value;
				hi = v->value_hi;
				if (vbits < 128) {
					hi &= vhi;
					if (vsigned && (hi & (1ULL << (vbits - 65))))
						hi |= ~vhi;
				}
			}
		}

		if ((lo == tlo && hi == thi) || (lo == ~0ULL && hi == ~0ULL))
			return 0;
		if (vbits >= tbits && (lo & vlo) == vlo && (hi & vhi) == vhi)
			return 0;
		return 1;
	}
	return 0;
}

/*
 * Bitwise types can do ordered comparisons with the unrestricted values (all
 * zeroes and all ones), but not in general. The sign bit of a signed bitwise
 * type has no well-defined position, hence only allow ordered comparisons for
 * signed bitwise types if both operands are integer constant expressions, as
 * is the case for the Linux kernel is_signed_type() macro.
 */
/*
 * Convert @val into an integer that is @width bits wide: truncate it and
 * next extend it to 128 bits according to @is_signed.
 */
static void wide_int_convert(struct wide_int *val, int width, bool is_signed)
{
	bool neg;

	if (width <= 0 || width >= 128)
		return;
	if (width > 64) {
		neg = val->hi & sign_bit_hi(width);
		val->hi &= bits_mask_hi(width);
		if (is_signed && neg)
			val->hi |= ~bits_mask_hi(width);
	} else {
		neg = val->lo & (1ULL << (width - 1));
		val->lo &= bits_mask(width);
		val->hi = 0;
		if (is_signed && neg) {
			val->lo |= ~bits_mask(width);
			val->hi = ~0ULL;
		}
	}
}

/*
 * Compute the value of @v if @v is an integer constant to which zero or
 * more casts to an integer or a bitwise type have been applied. This
 * function is called before casts are expanded. Hence, apply the
 * truncation and the zero or sign extension of each cast, starting from
 * the innermost cast. Returns false if the value of @v is not known.
 */
static bool cast_constant_value(struct expression *v, struct wide_int *val);

static int cond_const_truth(struct expression *cond)
{
	struct wide_int cval;

	if (!cond)
		return -1;
	if (cast_constant_value(cond, &cval))
		return (cval.lo || cval.hi) ? 1 : 0;
	if (cond->flags & CEF_ICE)
		return expr_truth_value(cond);
	return -1;
}

static bool cast_constant_value(struct expression *v, struct wide_int *val)
{
	struct symbol *type = v->ctype;
	int width;

	switch (v->type) {
	case EXPR_VALUE:
		val->lo = v->value;
		val->hi = v->value_hi;
		if (v->value_neg && !v->value_hi && v->ctype &&
		    !is_unsigned_restricted_or_int(v->ctype))
			val->hi = ~0ULL;
		break;
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		if (!cast_constant_value(v->cast_expression, val))
			return false;
		break;
	case EXPR_PREOP:
		if (v->op == '(')
			return cast_constant_value(v->unop, val);
		if (v->op == '*' && (v->flags & CEF_ICE)) {
			struct expression tmp = *v;

			expand_constexpr_initializer(&tmp);
			if (tmp.type != EXPR_VALUE)
				return false;
			val->lo = tmp.value;
			val->hi = tmp.value_hi;
			if (tmp.value_neg && !tmp.value_hi && v->ctype &&
			    !is_unsigned_restricted_or_int(v->ctype))
				val->hi = ~0ULL;
			break;
		}
		if (v->op != '~' || !cast_constant_value(v->unop, val))
			return false;
		val->lo = ~val->lo;
		val->hi = ~val->hi;
		break;
	case EXPR_COMPARE: {
		struct wide_int rval;

		/* cast_to_bool() lowers non-forced _Bool casts to x != 0. */
		if (v->op != SPECIAL_NOTEQUAL || !is_bool_underlying_type(v->ctype))
			return false;
		if (!cast_constant_value(v->right, &rval) ||
		    rval.lo != 0 || rval.hi != 0)
			return false;
		if (!cast_constant_value(v->left, val))
			return false;
		break;
	}
	case EXPR_BINOP: {
		struct wide_int rval;

		if (v->op != '|' && v->op != '^' && v->op != '&')
			return false;
		if (!cast_constant_value(v->left, val) ||
		    !cast_constant_value(v->right, &rval))
			return false;
		if (v->op == '|') {
			val->lo |= rval.lo;
			val->hi |= rval.hi;
		} else if (v->op == '^') {
			val->lo ^= rval.lo;
			val->hi ^= rval.hi;
		} else {
			val->lo &= rval.lo;
			val->hi &= rval.hi;
		}
		break;
	}
	case EXPR_CONDITIONAL:
	case EXPR_SELECT: {
		int truth = cond_const_truth(v->conditional);
		struct expression *arm;

		if (truth < 0)
			return false;
		if (truth)
			arm = v->cond_true ?: v->conditional;
		else
			arm = v->cond_false;
		if (!arm || !cast_constant_value(arm, val))
			return false;
		break;
	}
	default:
		return false;
	}
	while (type && (type->type == SYM_NODE || type->type == SYM_ENUM ||
			type->type == SYM_RESTRICT))
		type = type->ctype.base_type;
	if (!type)
		return false;
	if (type->type == SYM_FOULED) {
		/* A fouled type is always an integer-promoted signed int. */
		width = effective_int_width(v->ctype);
		if (width <= 0 || width > 128)
			return false;
		wide_int_convert(val, width, true);
		return true;
	}
	if (type == &bool_ctype) {
		val->lo = (val->lo || val->hi) ? 1 : 0;
		val->hi = 0;
		return true;
	}
	if (type->ctype.base_type != &int_type)
		return false;
	width = effective_int_width(v->ctype);
	if (width <= 0 || width > 128)
		return false;
	wide_int_convert(val, width, !is_unsigned_restricted_or_int(v->ctype));
	return true;
}

static bool fouled_expr_from_unsigned_restrict(struct expression *v,
					       struct symbol *et, int depth)
{
	struct symbol *vt;

	if (!v || !et || depth > 32)
		return false;
	while (v && v->type == EXPR_PREOP && v->op == '(')
		v = v->unop;
	if (!v)
		return false;
	if (v->type == EXPR_IMPLIED_CAST)
		return fouled_expr_from_unsigned_restrict(v->cast_expression,
							  et, depth + 1);
	vt = v->ctype;
	while (vt && (vt->type == SYM_NODE || vt->type == SYM_ENUM))
		vt = vt->ctype.base_type;
	if (vt == et)
		return true;
	switch (v->type) {
	case EXPR_PREOP:
		if (v->op == '~')
			return fouled_expr_from_unsigned_restrict(v->unop, et,
								  depth + 1);
		return false;
	case EXPR_BINOP: {
		bool l_ok, r_ok;

		if (v->op != '|' && v->op != '^' && v->op != '&')
			return false;
		l_ok = fouled_expr_from_unsigned_restrict(v->left, et, depth + 1);
		r_ok = fouled_expr_from_unsigned_restrict(v->right, et, depth + 1);
		if (!l_ok && !r_ok)
			return false;
		if (!l_ok) {
			struct expression *l = v->left;

			while (l && ((l->type == EXPR_PREOP && l->op == '(') ||
				     l->type == EXPR_IMPLIED_CAST))
				l = (l->type == EXPR_PREOP) ? l->unop :
				    l->cast_expression;
			if (!l || !l->ctype || is_fouled_type(l->ctype) ||
			    is_restricted_type(l->ctype))
				return false;
		}
		if (!r_ok) {
			struct expression *r = v->right;

			while (r && ((r->type == EXPR_PREOP && r->op == '(') ||
				     r->type == EXPR_IMPLIED_CAST))
				r = (r->type == EXPR_PREOP) ? r->unop :
				    r->cast_expression;
			if (!r || !r->ctype || is_fouled_type(r->ctype) ||
			    is_restricted_type(r->ctype))
				return false;
		}
		return true;
	}
	case EXPR_CONDITIONAL:
	case EXPR_SELECT: {
		int truth = cond_const_truth(v->conditional);
		struct expression *arm;

		if (truth < 0)
			return false;
		arm = truth ?
		      (v->cond_true ?: v->conditional) : v->cond_false;
		if (!arm)
			return false;
		if (fouled_expr_from_unsigned_restrict(arm, et, depth + 1))
			return true;
		while (arm && ((arm->type == EXPR_PREOP && arm->op == '(') ||
			       arm->type == EXPR_IMPLIED_CAST))
			arm = (arm->type == EXPR_PREOP) ? arm->unop :
			      arm->cast_expression;
		return arm && arm->ctype && !is_fouled_type(arm->ctype) &&
		       !is_restricted_type(arm->ctype);
	}
	default:
		return false;
	}
}

/*
 * Whether the sign of the restricted constant @v of signed bitwise type
 * @type is the same in both byte orders, that is, whether the most
 * significant bit of its first byte equals that of its last byte.
 */
static bool sign_is_byte_order_independent(struct expression *v, struct symbol *type)
{
	struct symbol *t = type;
	int w;
	struct wide_int val;
	bool lo, hi;

	while (t && t->type == SYM_NODE)
		t = t->ctype.base_type;
	if (t && t->type == SYM_FOULED) {
		struct symbol *et = t->ctype.base_type;

		while (et && et->type == SYM_NODE)
			et = et->ctype.base_type;
		if (et && et->type == SYM_RESTRICT &&
		    is_unsigned_restricted_or_int(et) &&
		    fouled_expr_from_unsigned_restrict(v, et, 0))
			return cast_constant_value(v, &val);
	}

	w = effective_int_width(type);
	if (!cast_constant_value(v, &val))
		return false;
	if (w <= 8)
		return true;
	if (w > 128 || (w & 7))
		return false;
	wide_int_convert(&val, w, true);
	lo = val.lo & 0x80;
	if (w <= 64)
		hi = val.lo & (1ULL << (w - 1));
	else
		hi = val.hi & (1ULL << (w - 65));
	return lo == hi;
}

/*
 * Whether the non-restricted constant @v has a signed integer type and value 0
 * or -1. For signed bitwise types, keep warning on ordered comparisons with
 * unsigned or wider positive constants (e.g. 0U, ~0U, 0xffff), which either
 * force an unsigned comparison or only represent all-bits-set after truncation
 * to the bitwise width.
 */
static bool is_signed_zero_or_minus_one(struct expression *v)
{
	struct wide_int val;

	if (!v->ctype || is_unsigned_restricted_or_int(v->ctype))
		return false;
	if (!cast_constant_value(v, &val))
		return false;
	return (val.lo == 0 && val.hi == 0) ||
	       (val.lo == ~0ULL && val.hi == ~0ULL);
}

static bool can_order_signed_operand(struct expression *v)
{
	struct symbol *vtype;

	if (!v->ctype)
		return false;
	if (classify_type(v->ctype, &vtype) & TYPE_RESTRICT)
		return true;
	return is_signed_zero_or_minus_one(v);
}

static bool can_order(struct symbol *type, struct expression *left, struct expression *right)
{
	bool l = restricted_value(left, type), r = restricted_value(right, type);

	if (l && r)
		return false;
	if (is_unsigned_restricted_or_int(type))
		return true;
	if (!(left->flags & right->flags & CEF_ICE))
		return false;
	if (!can_order_signed_operand(left) || !can_order_signed_operand(right))
		return false;
	if (l)
		return sign_is_byte_order_independent(left, type);
	if (r)
		return sign_is_byte_order_independent(right, type);
	return true;
}

static int restricted_binop(int op, struct symbol *type, struct expression *left, struct expression *right)
{
	switch (op) {
		case '&':
		case '=':
		case SPECIAL_AND_ASSIGN:
		case SPECIAL_OR_ASSIGN:
		case SPECIAL_XOR_ASSIGN:
			return 1;	/* unfoul */
		case '|':
		case '^':
		case '?':
			return 2;	/* keep fouled */
		case '<':
		case '>':
		case SPECIAL_LTE:
		case SPECIAL_GTE:
			if (can_order(type, left, right))
				return 3;
			return 0;
		case SPECIAL_EQUAL:
		case SPECIAL_NOTEQUAL:
			return 3;	/* warn if fouled */
		default:
			return 0;	/* warn */
	}
}

static int restricted_unop(int op, struct symbol **type)
{
	if (op == '~') {
		if (!is_bitint_type(*type) && (*type)->bit_size < bits_in_int) {
			struct symbol *fouled = befoul(*type);
			if (!fouled)
				return -1;
			*type = fouled;
		}
		return 0;
	}
	return 1;
}

/* type should be SYM_FOULED */
static inline struct symbol *unfoul(struct symbol *type)
{
	return type->ctype.base_type;
}

static struct symbol *unrestricted_type(struct symbol *type);

static bool wider_upper_bits_set(struct expression *v, struct symbol *target,
				 struct symbol **res_type)
{
	struct symbol *tbase, *res;
	struct wide_int val;
	int twidth, rwidth;
	unsigned long long lo, hi;

	if (!v || !v->ctype || !target)
		return false;
	tbase = unrestricted_type(target);
	if (!tbase || tbase->ctype.base_type != &int_type)
		return false;
	twidth = restricted_value_width(target);
	res = bigger_int_type(tbase, v->ctype);
	if (!res)
		return false;
	rwidth = effective_int_width(res);
	if (twidth <= 0 || twidth > 128 || rwidth <= twidth || rwidth > 128)
		return false;
	if (!cast_constant_value(v, &val))
		return false;
	lo = val.lo & bits_mask_lo(rwidth);
	hi = val.hi & bits_mask_hi(rwidth);
	lo &= ~bits_mask_lo(twidth);
	hi &= ~bits_mask_hi(twidth);
	if (lo == 0 && hi == 0)
		return false;
	*res_type = res;
	return true;
}

static bool signed_const_mismatches_type(struct expression *v,
					 struct symbol *target)
{
	struct symbol *tbase, *res;
	struct wide_int val;
	int twidth, rwidth;
	unsigned long long mask_lo, mask_hi;

	if (!v || !v->ctype || !target)
		return false;
	tbase = unrestricted_type(target);
	if (!tbase || tbase->ctype.base_type != &int_type ||
	    !is_signed_type(tbase))
		return false;
	twidth = restricted_value_width(target);
	res = bigger_int_type(tbase, v->ctype);
	if (!res)
		return false;
	if (!is_signed_type(res))
		return true;
	if (is_zero_constant(v))
		return false;
	rwidth = effective_int_width(res);
	if (twidth <= 0 || twidth > 128 || rwidth <= twidth || rwidth > 128)
		return false;
	if (!cast_constant_value(v, &val))
		return false;
	mask_lo = bits_mask_lo(rwidth) & ~bits_mask_lo(twidth);
	mask_hi = bits_mask_hi(rwidth) & ~bits_mask_hi(twidth);
	return (val.lo & mask_lo) != mask_lo || (val.hi & mask_hi) != mask_hi;
}

static bool const_promoted_degrades_fouled(struct expression *v)
{
	struct symbol *res;

	if (!v || !v->ctype)
		return false;
	res = bigger_int_type(&int_ctype, v->ctype);
	return !res || res->bit_size > bits_in_int ||
	       res->rank > int_ctype.rank ||
	       (res->ctype.modifiers & MOD_UNSIGNED);
}

static struct symbol *restricted_binop_type(int op,
					struct expression *left,
					struct expression *right,
					int lclass, int rclass,
					struct symbol *ltype,
					struct symbol *rtype)
{
	struct symbol *ctype = NULL;
	if (lclass & TYPE_RESTRICT) {
		if (rclass & TYPE_RESTRICT) {
			if (same_restrict_type(ltype, rtype)) {
				ctype = ltype;
			} else if (lclass & TYPE_FOULED) {
				if (same_restrict_type(unfoul(ltype), rtype))
					ctype = ltype;
			} else if (rclass & TYPE_FOULED) {
				if (same_restrict_type(unfoul(rtype), ltype))
					ctype = rtype;
			}
		} else {
			if (!restricted_value(right, ltype))
				ctype = ltype;
		}
	} else if (!restricted_value(left, rtype))
		ctype = rtype;

	if (ctype) {
		switch (restricted_binop(op, ctype, left, right)) {
		case 1:
			if ((lclass ^ rclass) & TYPE_FOULED) {
				struct expression *other =
					(lclass & TYPE_FOULED) ? right : left;

				if (lclass & rclass & TYPE_RESTRICT)
					ctype = unfoul(ctype);
				else if (const_promoted_degrades_fouled(other))
					ctype = NULL;
				else if (is_zero_constant(other))
					ctype = unfoul(ctype);
			} else if (!((lclass & rclass) & TYPE_RESTRICT)) {
				struct expression *other =
					(lclass & TYPE_RESTRICT) ? right : left;

				if (signed_const_mismatches_type(other, ctype))
					ctype = NULL;
			}
			break;
		case 2:
			if ((lclass | rclass) & TYPE_FOULED) {
				if (!(lclass & rclass & TYPE_RESTRICT)) {
					struct expression *other =
						(lclass & TYPE_FOULED) ? right : left;

					if (const_promoted_degrades_fouled(other))
						ctype = NULL;
				}
			} else if (!((lclass & rclass) & TYPE_RESTRICT)) {
				struct expression *other =
					(lclass & TYPE_RESTRICT) ? right : left;
				struct symbol *res;

				if (signed_const_mismatches_type(other, ctype)) {
					ctype = NULL;
				} else if (wider_upper_bits_set(other, ctype, &res)) {
					if (!is_bitint_type(ctype) &&
					    ctype->bit_size > 0 &&
					    ctype->bit_size < bits_in_int &&
					    effective_int_width(res) <= bits_in_int &&
					    res->rank <= int_ctype.rank &&
					    !(res->ctype.modifiers & MOD_UNSIGNED))
						ctype = befoul(ctype);
					else
						ctype = NULL;
				}
			}
			break;
		case 3:
			if (!((lclass | rclass) & TYPE_FOULED))
				break;
			if (((lclass ^ rclass) & TYPE_FOULED) &&
			    !((lclass & rclass) & TYPE_RESTRICT)) {
				struct expression *fe =
					(lclass & TYPE_FOULED) ? left : right;
				if (fe->flags & CEF_ICE)
					break;
			}
		case 0:
			ctype = NULL;
		default:
			break;
		}
	}

	return ctype;
}

static struct symbol *unrestricted_type(struct symbol *type)
{
	int depth = 0;

	while (type && depth++ < 64) {
		switch (type->type) {
		case SYM_FOULED:
		case SYM_RESTRICT:
		case SYM_NODE:
		case SYM_ENUM:
			type = type->ctype.base_type;
			continue;
		case SYM_TYPEOF:
		case SYM_TYPEOF_UNQUAL: {
			struct symbol *next = examine_symbol_type(type);

			if (!next || next == type ||
			    next->type == SYM_TYPEOF ||
			    next->type == SYM_TYPEOF_UNQUAL)
				return &bad_ctype;
			type = next;
			continue;
		}
		default:
			return type;
		}
	}
	return type ? &bad_ctype : NULL;
}

static inline void unrestrict(struct expression *expr,
			      int class, struct symbol **ctype)
{
	if (class & TYPE_RESTRICT) {
		if (class & TYPE_FOULED)
			*ctype = unfoul(*ctype);
		warning(expr->pos, "%s degrades to integer",
			show_typename(*ctype));
		*ctype = unrestricted_type(*ctype); /* get to arithmetic type */
	}
}

static struct symbol *usual_conversions(int op,
					struct expression *left,
					struct expression *right,
					int lclass, int rclass,
					struct symbol *ltype,
					struct symbol *rtype)
{
	struct symbol *ctype;

	warn_for_different_enum_types(right->pos, left->ctype, right->ctype);

	if ((lclass | rclass) & TYPE_RESTRICT)
		goto Restr;

Normal:
	if (!(lclass & TYPE_FLOAT)) {
		if (!(rclass & TYPE_FLOAT))
			return bigger_int_type(ltype, rtype);
		else
			return rtype;
	} else if (rclass & TYPE_FLOAT) {
		if (rtype->rank > ltype->rank)
			return rtype;
		else
			return ltype;
	} else
		return ltype;

Restr:
	ctype = restricted_binop_type(op, left, right,
				      lclass, rclass, ltype, rtype);
	if (ctype)
		return ctype;

	unrestrict(left, lclass, &ltype);
	unrestrict(right, rclass, &rtype);

	goto Normal;
}

static inline int lvalue_expression(struct expression *expr)
{
	return expr->type == EXPR_PREOP && expr->op == '*';
}

static struct symbol *evaluate_ptr_add(struct expression *expr, struct symbol *itype)
{
	struct expression *index = expr->right;
	struct symbol *ctype, *base;
	int multiply;

	classify_type(degenerate(expr->left), &ctype);
	base = examine_pointer_target(ctype);

	/*
	 * An address constant +/- an integer constant expression
	 * yields an address constant again [6.6(7)].
	 */
	if ((expr->left->flags & CEF_ADDR) && (expr->right->flags & CEF_ICE))
		expr->flags = CEF_ADDR;

	if (!base) {
		expression_error(expr, "missing type information");
		return NULL;
	}
	if (is_function(base)) {
		expression_error(expr, "arithmetics on pointers to functions");
		return NULL;
	}
	if (!is_void_type(base) && base->bit_size < 0) {
		expression_error(expr, "arithmetics on pointers to incomplete type");
		return NULL;
	}

	/* Get the size of whatever the pointer points to */
	if (!is_void_type(base))
		freeze_or_capture_expr_layout(expr, base);
	multiply = is_void_type(base) ? 1 : bits_to_bytes(base->bit_size);

	if (ctype == &null_ctype)
		ctype = &ptr_ctype;
	expr->ctype = ctype;

	if (multiply == 1 && effective_int_width(itype) == bits_in_pointer)
		return ctype;

	if (index->type == EXPR_VALUE) {
		struct expression *val = alloc_expression(expr->pos, EXPR_VALUE);
		unsigned long long v = index->value;
		int width = effective_int_width(itype);

		if (!width)
			width = itype->bit_size;
		if (width > 0 && width <= 64)
			v = bits_extend(v, width, is_signed_type(itype));
		v *= multiply;
		v &= bits_mask(bits_in_pointer);
		val->value = v;
		val->ctype = ssize_t_ctype;
		expr->right = val;
		return ctype;
	}

	if (effective_int_width(itype) != bits_in_pointer)
		index = cast_to(index, ssize_t_ctype);

	if (multiply > 1) {
		struct expression *val = alloc_expression(expr->pos, EXPR_VALUE);
		struct expression *mul = alloc_expression(expr->pos, EXPR_BINOP);

		val->ctype = ssize_t_ctype;
		val->value = multiply;

		mul->op = '*';
		mul->ctype = ssize_t_ctype;
		mul->left = index;
		mul->right = val;
		index = mul;
	}

	expr->right = index;
	return ctype;
}

/*
 * Whether the default argument promotions change @type. Arguments of
 * such a type are not compatible with an unprototyped function type.
 */
static bool changed_by_default_promotions(struct symbol *type)
{
	while (type && (type->type == SYM_NODE || type->type == SYM_ENUM ||
			type->type == SYM_RESTRICT))
		type = type->ctype.base_type;
	if (!type || type->type == SYM_FOULED)
		return false;
	if (type == &float_ctype || type == &bool_ctype)
		return true;
	return type->ctype.base_type == &int_type &&
		!(type->ctype.modifiers & MOD_BITINT) &&
		type->bit_size > 0 && type->bit_size < bits_in_int;
}

/*
 * Compare the parameters of two function types of which at least one has
 * been declared with an empty parameter list in a C version before C23,
 * e.g. 'int f();'. See also C11 6.7.6.3p15.
 */
static const char *unprototyped_difference(struct symbol *t1, struct symbol *t2)
{
	static char argdiff[80];
	struct symbol *proto, *arg;
	int i = 1;

	proto = t1->no_proto && !t1->kr_args ? t2 : t1;
	/* Neither function type has a parameter type list. */
	if (proto->no_proto)
		return NULL;
	if (proto->variadic)
		return "incompatible variadic arguments";
	{
		unsigned int saved_expanding = proto->expanding;
		const char *ret = NULL;

		proto->expanding = 1;
		examine_fn_arguments(proto);
		FOR_EACH_PTR(proto->arguments, arg) {
			if (changed_by_default_promotions(arg)) {
				sprintf(argdiff, "incompatible argument %d (default argument promotion)", i);
				ret = argdiff;
				break;
			}
			i++;
		} END_FOR_EACH_PTR(arg);
		proto->expanding = saved_expanding;
		return ret;
	}
}

/*
 * Promote K&R 'float' and narrow integer parameter types for function-type
 * compatibility (C11 6.7.6.3p15 & 6.5.2.2p6) without mutating the
 * parameter's declared type inside the function body (C11 6.9.1p7/p10).
 */
static void promote_kr_arg(struct ctype *c)
{
	struct symbol *t = c->base_type;
	unsigned long mod = 0;
	struct ident *as = c->as;

	while (t && t->type == SYM_NODE) {
		mod |= t->ctype.modifiers;
		if (t->ctype.as)
			as = t->ctype.as;
		t = t->ctype.base_type;
	}
	/* Narrow enumerations and restricted types are promoted too. */
	while (t && (t->type == SYM_ENUM || t->type == SYM_RESTRICT ||
		     t->type == SYM_NODE))
		t = t->ctype.base_type;
	if (t == &float_ctype) {
		c->modifiers |= mod;
		c->as = as;
		c->base_type = &double_ctype;
	} else if (t == &bool_ctype ||
		   (t && t->ctype.base_type == &int_type &&
		    !(t->ctype.modifiers & MOD_BITINT) &&
		    t->bit_size > 0 && t->bit_size < bits_in_int)) {
		c->modifiers &= ~MOD_SIGNEDNESS;
		c->modifiers |= mod & ~MOD_SIGNEDNESS;
		c->as = as;
		c->base_type = &int_ctype;
	}
}

const char *type_difference(struct ctype *c1, struct ctype *c2,
	unsigned long mod1, unsigned long mod2)
{
	struct ident *as1 = c1->as, *as2 = c2->as;
	struct symbol *t1 = c1->base_type;
	struct symbol *t2 = c2->base_type;
	int move1 = 1, move2 = 1;
	mod1 |= c1->modifiers;
	mod2 |= c2->modifiers;
	for (;;) {
		unsigned long diff;
		int type;
		struct symbol *base1, *base2;

		/*
		 * FIXME! Collect alignment and context too here!
		 */
		if (move1) {
			if (t1 && t1->type != SYM_PTR) {
				mod1 |= t1->ctype.modifiers;
				combine_address_space(t1->pos, &as1, t1->ctype.as);
			}
			move1 = 0;
		}

		if (move2) {
			if (t2 && t2->type != SYM_PTR) {
				mod2 |= t2->ctype.modifiers;
				combine_address_space(t2->pos, &as2, t2->ctype.as);
			}
			move2 = 0;
		}

		if (t1 == t2 || same_restrict_type(t1, t2))
			break;
		if (!t1 || !t2)
			return "different types";

		base1 = t1->ctype.base_type;
		base2 = t2->ctype.base_type;

		if (t1->type == SYM_NODE || t1->type == SYM_ENUM) {
			t1 = base1;
			move1 = 1;
			if (!t1)
				return "bad types";
			continue;
		}

		if (t2->type == SYM_NODE || t2->type == SYM_ENUM) {
			t2 = base2;
			move2 = 1;
			if (!t2)
				return "bad types";
			continue;
		}

		move1 = move2 = 1;
		type = t1->type;
		if (type != t2->type)
			return "different base types";

		switch (type) {
		default:
			sparse_error(t1->pos,
				     "internal error: bad type in derived(%d)",
				     type);
			return "bad types";
		case SYM_RESTRICT:
		case SYM_FOULED:
			return "different base types";
		case SYM_UNION:
		case SYM_STRUCT:
			/* allow definition of incomplete structs and unions */
			if (t1->ident == t2->ident)
			  return NULL;
			return "different base types";
		case SYM_ARRAY:
			/* XXX: we ought to compare sizes */
			break;
		case SYM_PTR:
			if (as1 != as2)
				return "different address spaces";
			/* MOD_SPECIFIER is due to idiocy in parse.c */
			if ((mod1 ^ mod2) & ~MOD_IGNORE & ~MOD_SPECIFIER)
				return "different modifiers";
			/* we could be lazier here */
			base1 = examine_pointer_target(t1);
			base2 = examine_pointer_target(t2);
			mod1 = t1->ctype.modifiers;
			as1 = t1->ctype.as;
			mod2 = t2->ctype.modifiers;
			as2 = t2->ctype.as;
			break;
		case SYM_FN: {
			struct symbol *arg1, *arg2;
			int i;

			if (as1 != as2)
				return "different address spaces";
			if ((mod1 ^ mod2) & ~MOD_IGNORE & ~MOD_SIGNEDNESS)
				return "different modifiers";
			mod1 = t1->ctype.modifiers;
			as1 = t1->ctype.as;
			mod2 = t2->ctype.modifiers;
			as2 = t2->ctype.as;

			if ((t1->no_proto && !t1->kr_args) ||
			    (t2->no_proto && !t2->kr_args)) {
				const char *diffstr = unprototyped_difference(t1, t2);

				if (diffstr)
					return diffstr;
				break;
			}
			if (t1->variadic != t2->variadic)
				return "incompatible variadic arguments";
			{
				unsigned int saved_exp1 = t1->expanding;
				unsigned int saved_exp2 = t2->expanding;
				const char *fn_diff = NULL;

				t1->expanding = 1;
				t2->expanding = 1;
				examine_fn_arguments(t1);
				examine_fn_arguments(t2);
				PREPARE_PTR_LIST(t1->arguments, arg1);
				PREPARE_PTR_LIST(t2->arguments, arg2);
				i = 1;
				for (;;) {
					const char *diffstr;
					struct ctype ac1, ac2;

					if (!arg1 && !arg2)
						break;
					if (!arg1 || !arg2) {
						fn_diff = "different argument counts";
						break;
					}
					ac1 = arg1->ctype;
					ac2 = arg2->ctype;
					if (t1->kr_args)
						promote_kr_arg(&ac1);
					if (t2->kr_args)
						promote_kr_arg(&ac2);
					diffstr = type_difference(&ac1, &ac2,
								  MOD_IGN, MOD_IGN);
					if (diffstr) {
						static char argdiff[200];
						char buf[sizeof(argdiff)];

						/*
						 * @diffstr points at @argdiff if a
						 * nested function type differs. Hence
						 * the intermediate buffer.
						 */
						snprintf(buf, sizeof(buf),
							 "incompatible argument %d (%s)",
							 i, diffstr);
						strcpy(argdiff, buf);
						fn_diff = argdiff;
						break;
					}
					NEXT_PTR_LIST(arg1);
					NEXT_PTR_LIST(arg2);
					i++;
				}
				FINISH_PTR_LIST(arg2);
				FINISH_PTR_LIST(arg1);
				t2->expanding = saved_exp2;
				t1->expanding = saved_exp1;
				if (fn_diff)
					return fn_diff;
			}
			break;
		}
		case SYM_BASETYPE:
			if (as1 != as2)
				return "different address spaces";
			if (base1 != base2)
				return "different base types";
			if (!base1 && t1->bit_size != t2->bit_size)
				return "different base types";
			if (is_bitint_type(t1) || is_bitint_type(t2)) {
				if (!is_bitint_type(t1) || !is_bitint_type(t2))
					return "different base types";
				if (t1->bitint_width != t2->bitint_width)
					return "different bit widths";
			} else {
				if (t1->rank != t2->rank)
					return "different type sizes";
			}
			diff = (mod1 ^ mod2) & ~MOD_IGNORE;
			if (!diff)
				return NULL;
			else if (diff & ~MOD_SIGNEDNESS)
				return "different modifiers";
			else
				return "different signedness";
		}
		t1 = base1;
		t2 = base2;
	}
	if (as1 != as2)
		return "different address spaces";
	if ((mod1 ^ mod2) & ~MOD_IGNORE & ~MOD_SIGNEDNESS)
		return "different modifiers";
	return NULL;
}

static void bad_null(struct expression *expr)
{
	if (Wnon_pointer_null)
		warning(expr->pos, "Using plain integer as NULL pointer");
}

static unsigned long target_qualifiers(struct symbol *type)
{
	unsigned long mod = type->ctype.modifiers & MOD_IGN;
	if (type->ctype.base_type && type->ctype.base_type->type == SYM_ARRAY)
		mod = 0;
	return mod;
}

static unsigned long cond_target_qualifiers(struct symbol *type)
{
	unsigned long mod = type->ctype.modifiers & (MOD_IGN | MOD_NODEREF | MOD_NOCAST);
	if (type->ctype.base_type && type->ctype.base_type->type == SYM_ARRAY)
		mod = 0;
	return mod;
}

static struct symbol *evaluate_ptr_sub(struct expression *expr)
{
	const char *typediff;
	struct symbol *ltype, *rtype;
	struct expression *l = expr->left;
	struct expression *r = expr->right;
	struct symbol *lbase;

	classify_type(degenerate(l), &ltype);
	classify_type(degenerate(r), &rtype);

	lbase = examine_pointer_target(ltype);
	examine_pointer_target(rtype);
	typediff = type_difference(&ltype->ctype, &rtype->ctype,
				   target_qualifiers(rtype),
				   target_qualifiers(ltype));
	if (typediff)
		expression_error(expr, "subtraction of different types can't work (%s)", typediff);

	if (is_function(lbase)) {
		expression_error(expr, "subtraction of functions? Share your drugs");
		return NULL;
	}
	if (!is_void_type(lbase) && lbase->bit_size < 0) {
		expression_error(expr, "subtraction of pointers to incomplete type");
		return NULL;
	}

	if (!is_void_type(lbase))
		freeze_or_capture_expr_layout(expr, lbase);
	expr->ctype = ssize_t_ctype;
	if (lbase->bit_size > bits_in_char) {
		struct expression *sub = alloc_expression(expr->pos, EXPR_BINOP);
		struct expression *div = expr;
		struct expression *val = alloc_expression(expr->pos, EXPR_VALUE);
		unsigned long value = bits_to_bytes(lbase->bit_size);

		val->ctype = size_t_ctype;
		val->value = value;

		if (value & (value-1)) {
			if (Wptr_subtraction_blows) {
				warning(expr->pos, "potentially expensive pointer subtraction");
				info(expr->pos, "    '%s' has a non-power-of-2 size: %lu", show_typename(lbase), value);
			}
		}

		sub->op = '-';
		sub->ctype = ssize_t_ctype;
		sub->left = l;
		sub->right = r;

		div->op = '/';
		div->left = sub;
		div->right = val;
	}
		
	return ssize_t_ctype;
}

#define is_safe_type(type) ((type)->ctype.modifiers & MOD_SAFE)

static void warn_fouled_degrade(struct position pos, struct symbol *ctype)
{
	struct symbol *ft = ctype;

	if (!Wbitwise)
		return;
	while (ft && (ft->type == SYM_NODE || ft->type == SYM_ENUM))
		ft = ft->ctype.base_type;
	if (ft && ft->type == SYM_FOULED && ft->ctype.base_type)
		warning(pos, "%s degrades to integer",
			show_typename(ft->ctype.base_type));
}

static struct symbol *evaluate_conditional(struct expression *expr, int iterator)
{
	struct symbol *ctype;

	if (!expr)
		return NULL;

	if (!iterator && expr->type == EXPR_ASSIGNMENT && expr->op == '=')
		warning(expr->pos, "assignment expression in conditional");

	ctype = evaluate_expression(expr);
	if (!valid_type(ctype))
		return NULL;
	if (is_safe_type(ctype))
		warning(expr->pos, "testing a 'safe expression'");
	if (is_func_type(ctype)) {
		if (Waddress)
			warning(expr->pos, "the address of %s will always evaluate as true", "a function");
	} else if (is_array_type(ctype)) {
		if (Waddress)
			warning(expr->pos, "the address of %s will always evaluate as true", "an array");
	} else if (!is_scalar_type(ctype)) {
		sparse_error(expr->pos, "non-scalar type in conditional:");
		info(expr->pos, "   %s", show_typename(ctype));
		return NULL;
	}

	ctype = degenerate(expr);
	if (is_fouled_type(ctype))
		warn_fouled_degrade(expr->pos, ctype);
	return ctype;
}

static struct symbol *evaluate_logical(struct expression *expr)
{
	if (!evaluate_conditional(expr->left, 0))
		return NULL;
	if (!evaluate_conditional(expr->right, 0))
		return NULL;

	/* the result is int [6.5.13(3), 6.5.14(3)] */
	expr->ctype = &int_ctype;
	expr->flags = expr->left->flags & expr->right->flags;
	expr->flags &= ~(CEF_CONST_MASK | CEF_ADDR);
	return &int_ctype;
}

static struct symbol *evaluate_binop(struct expression *expr)
{
	struct symbol *ltype, *rtype, *ctype;
	int lclass = classify_type(expr->left->ctype, &ltype);
	int rclass = classify_type(expr->right->ctype, &rtype);
	int op = expr->op;

	/* number op number */
	if (lclass & rclass & TYPE_NUM) {
		expr->flags = expr->left->flags & expr->right->flags;
		expr->flags &= ~CEF_CONST_MASK;

		if ((lclass | rclass) & TYPE_FLOAT) {
			switch (op) {
			case '+': case '-': case '*': case '/':
				break;
			default:
				return bad_expr_type(expr);
			}
		}

		if (op == SPECIAL_LEFTSHIFT || op == SPECIAL_RIGHTSHIFT) {
			// shifts do integer promotions, but that's it.
			unrestrict(expr->left, lclass, &ltype);
			unrestrict(expr->right, rclass, &rtype);
			ctype = ltype = integer_promotion(ltype);
			rtype = integer_promotion(rtype);
		} else {
			// The rest do usual conversions
			const unsigned left_not  = expr->left->type == EXPR_PREOP
			                           && expr->left->op == '!';
			const unsigned right_not = expr->right->type == EXPR_PREOP
			                           && expr->right->op == '!';
			if ((op == '&' || op == '|') && (left_not || right_not))
				warning(expr->pos, "dubious: %sx %c %sy",
				        left_not ? "!" : "",
					op,
					right_not ? "!" : "");

			ltype = usual_conversions(op, expr->left, expr->right,
						  lclass, rclass, ltype, rtype);
			ctype = rtype = ltype;

			if (op == '&' && is_bool_underlying_type(ctype) &&
			    ((lclass | rclass) & TYPE_FOULED ||
			     !((lclass & rclass) & TYPE_RESTRICT))) {
				struct expression *inner =
					alloc_expression(expr->pos, EXPR_BINOP);

				*inner = *expr;
				inner->left = cast_to(expr->left, &int_ctype);
				inner->right = cast_to(expr->right, &int_ctype);
				inner->ctype = &int_ctype;
				expr->type = EXPR_IMPLIED_CAST;
				expr->cast_type = ctype;
				expr->cast_expression = inner;
				expr->ctype = ctype;
				return ctype;
			}
		}

		expr->left = cast_to(expr->left, ltype);
		expr->right = cast_to(expr->right, rtype);
		expr->ctype = ctype;
		return ctype;
	}

	/* pointer (+|-) integer */
	if (lclass & TYPE_PTR && is_int(rclass) && (op == '+' || op == '-')) {
		unrestrict(expr->right, rclass, &rtype);
		return evaluate_ptr_add(expr, rtype);
	}

	/* integer + pointer */
	if (rclass & TYPE_PTR && is_int(lclass) && op == '+') {
		struct expression *index = expr->left;
		unrestrict(index, lclass, &ltype);
		expr->left = expr->right;
		expr->right = index;
		return evaluate_ptr_add(expr, ltype);
	}

	/* pointer - pointer */
	if (lclass & rclass & TYPE_PTR && expr->op == '-')
		return evaluate_ptr_sub(expr);

	return bad_expr_type(expr);
}

static struct symbol *evaluate_comma(struct expression *expr)
{
	expr->ctype = unqualify_type(degenerate(expr->right));
	if (expr->ctype == &null_ctype)
		expr->ctype = &ptr_ctype;
	expr->flags &= expr->left->flags & expr->right->flags;
	return expr->ctype;
}

static int modify_for_unsigned(int op)
{
	if (op == '<')
		op = SPECIAL_UNSIGNED_LT;
	else if (op == '>')
		op = SPECIAL_UNSIGNED_GT;
	else if (op == SPECIAL_LTE)
		op = SPECIAL_UNSIGNED_LTE;
	else if (op == SPECIAL_GTE)
		op = SPECIAL_UNSIGNED_GTE;
	return op;
}

enum null_constant_type {
	NON_NULL,
	NULL_PTR,
	NULL_ZERO,
};

static inline int is_null_pointer_constant(struct expression *e)
{
	if (e->ctype == &null_ctype ||
	    (e->ctype && e->ctype->type == SYM_NODE && e->ctype->ctype.base_type == &null_ctype))
		return NULL_PTR;
	if (is_nullptr_type(e->ctype) &&
	    (e->type == EXPR_VALUE || (e->flags & CEF_ADDR)))
		return NULL_PTR;
	if (!(e->flags & CEF_ICE))
		return NON_NULL;
	if (e->ctype) {
		struct symbol *ctype;

		if (classify_type(e->ctype, &ctype) & TYPE_RESTRICT)
			return NON_NULL;
	}
	return is_zero_constant(e) ? NULL_ZERO : NON_NULL;
}

static struct symbol *evaluate_compare(struct expression *expr)
{
	struct expression *left = expr->left, *right = expr->right;
	struct symbol *ltype, *rtype, *lbase, *rbase;
	int lclass = classify_type(degenerate(left), &ltype);
	int rclass = classify_type(degenerate(right), &rtype);
	struct symbol *ctype;
	const char *typediff;

	/* Type types? */
	if (is_type_type(ltype) && is_type_type(rtype)) {
		/*
		 * __builtin_types_compatible_p() yields an integer
		 * constant expression
		 */
		expr->flags = CEF_SET_ICE;
		goto OK;
	}

	if (is_safe_type(left->ctype) || is_safe_type(right->ctype))
		warning(expr->pos, "testing a 'safe expression'");

	expr->flags = left->flags & right->flags & ~CEF_CONST_MASK & ~CEF_ADDR;

	/* number on number */
	if (lclass & rclass & TYPE_NUM) {
		struct symbol *ltarget, *rtarget;

		ctype = usual_conversions(expr->op, expr->left, expr->right,
					  lclass, rclass, ltype, rtype);
		ltarget = rtarget = ctype;
		if (ctype->type == SYM_RESTRICT || ctype->type == SYM_FOULED) {
			struct symbol *lb = unrestricted_type(ltype);
			struct symbol *rb = unrestricted_type(rtype);

			if (lb && lb->type == SYM_BITFIELD)
				lb = unrestricted_type(integer_promotion(lb));
			if (rb && rb->type == SYM_BITFIELD)
				rb = unrestricted_type(integer_promotion(rb));
			if (lb && rb) {
				struct symbol *utype = bigger_int_type(lb, rb);

				if (ctype->type == SYM_RESTRICT &&
				    canonical_int_type(utype) ==
				    canonical_int_type(unrestricted_type(ctype))) {
					if (!same_restrict_type(ltype, ctype))
						ltarget = utype;
					if (!same_restrict_type(rtype, ctype))
						rtarget = utype;
				} else {
					ltarget = rtarget = utype;
				}
				ctype = utype;
			}
		}
		expr->left = cast_to(expr->left, ltarget);
		expr->right = cast_to(expr->right, rtarget);
		if (ctype->ctype.modifiers & MOD_UNSIGNED)
			expr->op = modify_for_unsigned(expr->op);
		goto OK;
	}

	/* nullptr_t equality comparisons [C23 6.5.9] */
	if (ltype == &nullptr_ctype || rtype == &nullptr_ctype) {
		int is_null1, is_null2;

		if (expr->op != SPECIAL_EQUAL && expr->op != SPECIAL_NOTEQUAL)
			return bad_expr_type(expr);

		is_null1 = is_null_pointer_constant(left);
		is_null2 = is_null_pointer_constant(right);
		if (ltype == &nullptr_ctype && rtype == &nullptr_ctype) {
			if (is_null1 && is_null2)
				expr->flags |= CEF_ACE;
			goto OK;
		}
		if (ltype == &nullptr_ctype) {
			if (rclass & TYPE_PTR) {
				if (is_null1 && is_null2) {
					if (is_null2 == NULL_ZERO)
						bad_null(right);
					expr->flags |= CEF_ACE;
				}
				if (rtype == &null_ctype) {
					expr->left = cast_to(left, &ptr_ctype);
					expr->right = cast_to(right, &ptr_ctype);
				} else {
					expr->left = cast_to(left, rtype);
				}
				goto OK;
			}
			if (is_null2) {
				if (is_null2 == NULL_ZERO)
					bad_null(right);
				if (is_null1)
					expr->flags |= CEF_ACE;
				expr->right = cast_to(right, &nullptr_ctype);
				goto OK;
			}
			return bad_expr_type(expr);
		}
		if (lclass & TYPE_PTR) {
			if (is_null1 && is_null2) {
				if (is_null1 == NULL_ZERO)
					bad_null(left);
				expr->flags |= CEF_ACE;
			}
			if (ltype == &null_ctype) {
				expr->left = cast_to(left, &ptr_ctype);
				expr->right = cast_to(right, &ptr_ctype);
			} else {
				expr->right = cast_to(right, ltype);
			}
			goto OK;
		}
		if (is_null1) {
			if (is_null1 == NULL_ZERO)
				bad_null(left);
			if (is_null2)
				expr->flags |= CEF_ACE;
			expr->left = cast_to(left, &nullptr_ctype);
			goto OK;
		}
		return bad_expr_type(expr);
	}

	/* at least one must be a pointer */
	if (!((lclass | rclass) & TYPE_PTR))
		return bad_expr_type(expr);

	/* equality comparisons can be with null pointer constants */
	if (expr->op == SPECIAL_EQUAL || expr->op == SPECIAL_NOTEQUAL) {
		int is_null1 = is_null_pointer_constant(left);
		int is_null2 = is_null_pointer_constant(right);
		if (is_null1 == NULL_ZERO)
			bad_null(left);
		if (is_null2 == NULL_ZERO)
			bad_null(right);
		if (is_null1 && is_null2) {
			expr->left = cast_to(left, &ptr_ctype);
			expr->right = cast_to(right, &ptr_ctype);
			goto OK;
		}
		if (is_null1 && (rclass & TYPE_PTR)) {
			expr->left = cast_to(left, rtype);
			goto OK;
		}
		if (is_null2 && (lclass & TYPE_PTR)) {
			expr->right = cast_to(right, ltype);
			goto OK;
		}
	}
	/* both should be pointers */
	if (!(lclass & rclass & TYPE_PTR))
		return bad_expr_type(expr);
	expr->op = modify_for_unsigned(expr->op);

	lbase = examine_pointer_target(ltype);
	rbase = examine_pointer_target(rtype);

	/* they also have special treatment for pointers to void */
	if (expr->op == SPECIAL_EQUAL || expr->op == SPECIAL_NOTEQUAL) {
		if (ltype->ctype.as == rtype->ctype.as) {
			if (lbase == &void_ctype) {
				expr->right = cast_to(right, ltype);
				goto OK;
			}
			if (rbase == &void_ctype) {
				expr->left = cast_to(left, rtype);
				goto OK;
			}
		}
	}

	typediff = type_difference(&ltype->ctype, &rtype->ctype,
				   target_qualifiers(rtype),
				   target_qualifiers(ltype));
	if (!typediff)
		goto OK;

	expression_error(expr, "incompatible types in comparison expression (%s):", typediff);
	info(expr->pos, "   %s", show_typename(ltype));
	info(expr->pos, "   %s", show_typename(rtype));
	return NULL;

OK:
	/* the result is int [6.5.8(6), 6.5.9(3)]*/
	expr->ctype = &int_ctype;
	return &int_ctype;
}

/*
 * NOTE! The degenerate case of "x ? : y", where we don't
 * have a true case, this will possibly promote "x" to the
 * same type as "y", and thus _change_ the conditional
 * test in the expression. But since promotion is "safe"
 * for testing, that's OK.
 */
static unsigned int cond_ptr_access_align(const struct symbol *ptr,
					  const struct symbol *target)
{
	return ptr_target_access_align(ptr, target);
}

static struct symbol *cond_ptr_composite_align(struct symbol *ltype,
					       struct symbol *rtype,
					       struct symbol *lbase,
					       struct symbol *rbase)
{
	unsigned int td_align = (ltype->typedef_alignment &&
				 rtype->typedef_alignment) ?
		(ltype->typedef_alignment < rtype->typedef_alignment ?
		 ltype->typedef_alignment : rtype->typedef_alignment) : 0;
	unsigned int td_locked = !td_align ? 0 :
		(td_align == ltype->typedef_alignment &&
		 td_align == rtype->typedef_alignment ?
		 (ltype->typedef_align_locked || rtype->typedef_align_locked) :
		 (td_align == ltype->typedef_alignment ?
		  ltype->typedef_align_locked : rtype->typedef_align_locked));
	unsigned long base_align = sym_access_align(lbase);
	unsigned int la = cond_ptr_access_align(ltype, lbase);
	unsigned int ra = cond_ptr_access_align(rtype, rbase);
	unsigned int min_align = (!la || (ra && ra < la)) ? ra : la;
	unsigned int ca_align = (min_align &&
				 (!base_align || min_align < base_align)) ?
				min_align : 0;
	struct symbol *sym;

	if (td_align == ltype->typedef_alignment &&
	    td_locked == ltype->typedef_align_locked &&
	    ca_align == sym_extra_get(ltype, container_align))
		return ltype;
	sym = alloc_symbol(ltype->pos, SYM_PTR);
	sym_copy(sym, ltype);
	sym->aux = NULL;
	sym->typedef_alignment = td_align;
	sym->typedef_align_locked = td_locked;
	sym_extra_set(sym, container_align, ca_align);
	return sym;
}

static struct symbol *evaluate_conditional_expression(struct expression *expr)
{
	struct expression **cond;
	struct symbol *ctype, *ltype, *rtype, *lbase, *rbase;
	int lclass, rclass;
	const char * typediff;
	int qual;

	if (!evaluate_conditional(expr->conditional, 0))
		return NULL;
	if (!evaluate_expression(expr->cond_false))
		return NULL;

	ctype = degenerate(expr->conditional);
	rtype = degenerate(expr->cond_false);

	cond = &expr->conditional;
	ltype = ctype;
	if (expr->cond_true) {
		if (!evaluate_expression(expr->cond_true))
			return NULL;
		ltype = degenerate(expr->cond_true);
		cond = &expr->cond_true;
	}

	expr->flags = (expr->conditional->flags & (*cond)->flags &
			expr->cond_false->flags & ~CEF_CONST_MASK);
	/*
	 * In the standard, it is defined that an integer constant expression
	 * shall only have operands that are themselves constant [6.6(6)].
	 * While this definition is very clear for expressions that need all
	 * their operands to be evaluated, for conditional expressions with a
	 * constant condition things are much less obvious.
	 * So, as an extension, do the same as GCC seems to do:
	 *	Consider a conditional expression with a constant condition
	 *	as having the same constantness as the argument corresponding
	 *	to the truth value (including in the case of address constants
	 *	which are defined more stricly [6.6(9)]).
	 */
	if (expr->conditional->flags & (CEF_ACE | CEF_ADDR)) {
		int is_true = expr_truth_value(expr->conditional);
		struct expression *arg = is_true ? *cond : expr->cond_false;
		expr->flags = arg->flags & ~CEF_CONST_MASK;
		if (!(expr->conditional->flags & CEF_ICE))
			expr->flags &= ~CEF_CLR_ICE;
	}

	lclass = classify_type(ltype, &ltype);
	rclass = classify_type(rtype, &rtype);

	/*
	 * GNU extension supported by gcc and clang: if exactly one of the
	 * second and third operands has type void, the result has type void
	 * and the other operand is only evaluated for its side effects.
	 * ISO C forbids this [6.5.15(3)].
	 */
	if ((ltype == &void_ctype) != (rtype == &void_ctype)) {
		struct symbol *other_type = (ltype == &void_ctype) ? rtype : ltype;

		if (!valid_type(other_type)) {
			expr->flags = CEF_NONE;
			expr->ctype = &bad_ctype;
			return NULL;
		}
		if (other_type == &incomplete_ctype || other_type->bit_size < 0 ||
		    ((other_type->type == SYM_STRUCT || other_type->type == SYM_UNION) &&
		     !other_type->defined)) {
			expression_error(expr, "expression has incomplete type '%s'",
					 show_typename(other_type));
			return NULL;
		}
		if (Wpedantic)
			warning(expr->pos, "ISO C forbids conditional expression with only one void side");
		if (expr->cond_true)
			*cond = cast_to(*cond, &void_ctype);
		expr->cond_false = cast_to(expr->cond_false, &void_ctype);
		ctype = &void_ctype;
		goto out;
	}

	if (lclass & rclass & TYPE_NUM) {
		ctype = usual_conversions('?', *cond, expr->cond_false,
					  lclass, rclass, ltype, rtype);
		*cond = cast_to(*cond, ctype);
		expr->cond_false = cast_to(expr->cond_false, ctype);
		goto out;
	}

	if (ltype == &nullptr_ctype || rtype == &nullptr_ctype) {
		if (ltype == &nullptr_ctype && rtype == &nullptr_ctype) {
			ctype = &nullptr_ctype;
			goto out;
		}
		if (ltype == &nullptr_ctype && (rclass & TYPE_PTR)) {
			ctype = (rtype == &null_ctype) ? &ptr_ctype : rtype;
			*cond = cast_to(*cond, ctype);
			if (rtype == &null_ctype)
				expr->cond_false = cast_to(expr->cond_false, ctype);
			goto out;
		}
		if (rtype == &nullptr_ctype && (lclass & TYPE_PTR)) {
			ctype = (ltype == &null_ctype) ? &ptr_ctype : ltype;
			if (ltype == &null_ctype)
				*cond = cast_to(*cond, ctype);
			expr->cond_false = cast_to(expr->cond_false, ctype);
			goto out;
		}
		typediff = "different types";
		goto Err;
	}

	if ((lclass | rclass) & TYPE_PTR) {
		int is_null1 = is_null_pointer_constant(*cond);
		int is_null2 = is_null_pointer_constant(expr->cond_false);

		if (is_null1 && is_null2) {
			*cond = cast_to(*cond, &ptr_ctype);
			expr->cond_false = cast_to(expr->cond_false, &ptr_ctype);
			ctype = &ptr_ctype;
			goto out;
		}
		if (is_null1 && (rclass & TYPE_PTR)) {
			if (is_null1 == NULL_ZERO)
				bad_null(*cond);
			*cond = cast_to(*cond, rtype);
			ctype = rtype;
			goto out;
		}
		if (is_null2 && (lclass & TYPE_PTR)) {
			if (is_null2 == NULL_ZERO)
				bad_null(expr->cond_false);
			expr->cond_false = cast_to(expr->cond_false, ltype);
			ctype = ltype;
			goto out;
		}
		if (!(lclass & rclass & TYPE_PTR)) {
			typediff = "different types";
			goto Err;
		}
		/* OK, it's pointer on pointer */
		if (ltype->ctype.as != rtype->ctype.as) {
			typediff = "different address spaces";
			goto Err;
		}

		/* need to be lazier here */
		lbase = examine_pointer_target(ltype);
		rbase = examine_pointer_target(rtype);
		qual = cond_target_qualifiers(ltype) | cond_target_qualifiers(rtype);

		if (lbase == &void_ctype) {
			/* XXX: pointers to function should warn here */
			ctype = ltype;
			goto Qual;

		}
		if (rbase == &void_ctype) {
			/* XXX: pointers to function should warn here */
			ctype = rtype;
			goto Qual;
		}
		/* XXX: that should be pointer to composite */
		typediff = type_difference(&ltype->ctype, &rtype->ctype,
					   qual, qual);
		if (!typediff) {
			struct symbol *nbase = merge_composite_type(lbase, rbase,
								    false, 0);

			ctype = cond_ptr_composite_align(ltype, rtype,
							 lbase, rbase);
			if (nbase != lbase) {
				if (ctype == ltype) {
					struct symbol *sym =
						alloc_symbol(ltype->pos, SYM_PTR);

					sym_copy(sym, ltype);
					sym->aux = NULL;
					ctype = sym;
				}
				ctype->ctype.base_type = nbase;
			}
			goto Qual;
		}
		goto Err;
	}

	/* void on void, struct on same struct, union on same union */
	if (ltype == rtype) {
		ctype = ltype;
		goto out;
	}
	typediff = "different base types";

Err:
	expression_error(expr, "incompatible types in conditional expression (%s):", typediff);
	info(expr->pos, "   %s", show_typename(ltype));
	info(expr->pos, "   %s", show_typename(rtype));
	/*
	 * if the condition is constant, the type is in fact known
	 * so use it, as gcc & clang do.
	 */
	switch (expr_truth_value(expr->conditional)) {
	case 1:	expr->ctype = ltype;
		break;
	case 0: expr->ctype = rtype;
		break;
	default:
		break;
	}
	return NULL;

out:
	/*
	 * An integer constant expression shall have integer type [6.6(6)],
	 * even if the selected operand is an integer constant expression,
	 * e.g. (0 ? 2.0 : 3) has type double.
	 */
	if (!is_int_type(ctype) && !is_restricted_type(ctype) &&
	    !is_fouled_type(ctype))
		expr->flags &= ~CEF_CLR_ICE;
	expr->ctype = ctype;
	return ctype;

Qual:
	if (qual & ~ctype->ctype.modifiers) {
		struct symbol *sym = alloc_symbol(ctype->pos, SYM_PTR);
		sym_copy(sym, ctype);
		sym->ctype.modifiers |= qual;
		ctype = sym;
	}
	*cond = cast_to(*cond, ctype);
	expr->cond_false = cast_to(expr->cond_false, ctype);
	goto out;
}

/* FP assignments can not do modulo or bit operations */
static int compatible_float_op(int op)
{
	return	op == SPECIAL_ADD_ASSIGN ||
		op == SPECIAL_SUB_ASSIGN ||
		op == SPECIAL_MUL_ASSIGN ||
		op == SPECIAL_DIV_ASSIGN;
}

static int evaluate_assign_op(struct expression *expr)
{
	struct symbol *target = expr->left->ctype;
	struct symbol *source = expr->right->ctype;
	struct symbol *t, *s;
	int tclass = classify_type(target, &t);
	int sclass = classify_type(source, &s);
	int op = expr->op;

	if (tclass & sclass & TYPE_NUM) {
		if (((tclass | sclass) & TYPE_FLOAT) && !compatible_float_op(op)) {
			expression_error(expr, "invalid assignment");
			return 0;
		}
		if (tclass & TYPE_RESTRICT) {
			if (!restricted_binop(op, t, expr->left, expr->right)) {
				warning(expr->pos, "bad assignment (%s) to %s",
					show_special(op), show_typename(t));
				expr->right = cast_to(expr->right, target);
				return 0;
			}
			/* allowed assignments unfoul */
			if (sclass & TYPE_FOULED &&
			    same_restrict_type(unfoul(s), t)) {
				if (is_bool_underlying_type(t)) {
					if (op != SPECIAL_AND_ASSIGN)
						warning(expr->right->pos,
							"%s degrades to integer",
							show_typename(t));
					expr->op_ctype = &int_ctype;
					target = &int_ctype;
					goto Cast;
				}
				target = t;
				goto Cast;
			}
			if (!restricted_value(expr->right, t)) {
				if (is_bool_underlying_type(t)) {
					struct wide_int val;

					if (op == SPECIAL_XOR_ASSIGN &&
					    cast_constant_value(expr->right, &val) &&
					    (val.hi != 0 ||
					     (val.lo != 0 && val.lo != 1)))
						warning(expr->right->pos,
							"%s degrades to integer",
							show_typename(t));
					expr->op_ctype = &int_ctype;
					target = &int_ctype;
					goto Cast;
				}
				target = t;
				goto Cast;
			}
		} else if (op == SPECIAL_SHR_ASSIGN || op == SPECIAL_SHL_ASSIGN) {
			// shifts do integer promotions, but that's it.
			unrestrict(expr->left, tclass, &t);
			target = integer_promotion(t);

			unrestrict(expr->right, sclass, &s);
			source = integer_promotion(s);
			expr->right = cast_to(expr->right, source);
			expr->op_ctype = target;
			expr->shift_count_type = source;

			if (!is_bitint_type(target) && !is_bitint_type(source)) {
				// both gcc & clang seems to do this, so ...
				if (target->bit_size > source->bit_size &&
				    source->bit_size <= uint_ctype.bit_size)
					expr->right = cast_to(expr->right, &uint_ctype);

				if (source->bit_size > target->bit_size)
					return 1;

				goto Cast;
			}
			return 1;
		} else if (!(sclass & TYPE_RESTRICT))
			goto usual;
		/* source and target would better be identical restricted */
		if (same_restrict_type(t, s))
			return 1;
		warning(expr->pos, "invalid assignment: %s", show_special(op));
		info(expr->pos, "   left side has type %s", show_typename(t));
		info(expr->pos, "   right side has type %s", show_typename(s));
		expr->right = cast_to(expr->right, target);
		return 0;
	}
	if (tclass == TYPE_PTR && is_int(sclass)) {
		if (op == SPECIAL_ADD_ASSIGN || op == SPECIAL_SUB_ASSIGN) {
			unrestrict(expr->right, sclass, &s);
			evaluate_ptr_add(expr, s);
			return 1;
		}
		expression_error(expr, "invalid pointer assignment");
		return 0;
	}

	expression_error(expr, "invalid assignment");
	return 0;

usual:
	target = usual_conversions(op, expr->left, expr->right,
				tclass, sclass, t, s);
Cast:
	expr->right = cast_to(expr->right, target);
	return 1;
}

static int whitelist_pointers(struct symbol *t1, struct symbol *t2)
{
	if (t1 == t2)
		return 0;	/* yes, 0 - we don't want a cast_to here */
	if (t1 == &void_ctype)
		return 1;
	if (t2 == &void_ctype)
		return 1;
	if (classify_type(t1, &t1) != TYPE_NUM)
		return 0;
	if (classify_type(t2, &t2) != TYPE_NUM)
		return 0;
	if (t1 == t2)
		return 1;
	if (is_bitint_type(t1) || is_bitint_type(t2)) {
		if (!is_bitint_type(t1) || !is_bitint_type(t2))
			return 0;
		if (t1->bitint_width != t2->bitint_width)
			return 0;
		return !Wtypesign;
	}
	if (t1->rank == -2 && t2->rank == -2)
		return !Wtypesign && !Wpedantic && standard < STANDARD_C23;
	if (t1->rank != t2->rank)
		return 0;
	return !Wtypesign;
}

static int check_assignment_types(struct symbol *target, struct expression **rp,
	const char **typediff)
{
	struct symbol *source = degenerate(*rp);
	struct symbol *t, *s;
	int tclass = classify_type(target, &t);
	int sclass = classify_type(source, &s);

	if (t == &nullptr_ctype) {
		int is_null;
		if (s == &nullptr_ctype)
			return 1;
		is_null = is_null_pointer_constant(*rp);
		if (is_null) {
			if (is_null == NULL_ZERO)
				bad_null(*rp);
			goto Cast;
		}
		*typediff = "different base types";
		return 0;
	}

	if (tclass & sclass & TYPE_NUM) {
		if (tclass & TYPE_RESTRICT) {
			/* allowed assignments unfoul */
			if (sclass & TYPE_FOULED &&
			    same_restrict_type(unfoul(s), t)) {
				if (is_bool_underlying_type(t))
					warning((*rp)->pos, "%s degrades to integer",
						show_typename(t));
				goto Cast;
			}
			if (!restricted_value(*rp, target))
				goto Cast;
			if (same_restrict_type(s, t))
				return 1;
		} else if (!(sclass & TYPE_RESTRICT))
			goto Cast;
		if (is_bool_type(t)) {
			if (is_fouled_type(s))
				warning((*rp)->pos, "%s degrades to integer",
					show_typename(s->ctype.base_type));
			goto Cast;
		}
		*typediff = "different base types";
		return 0;
	}

	if (tclass == TYPE_PTR) {
		unsigned long mod1, mod2;
		unsigned long modl, modr;
		struct symbol *b1, *b2;
		// NULL pointer is always OK
		int is_null = is_null_pointer_constant(*rp);
		if (is_null) {
			if (is_null == NULL_ZERO)
				bad_null(*rp);
			goto Cast;
		}
		if (s == &nullptr_ctype) {
			if (t == &null_ctype) {
				*typediff = "different base types";
				return 0;
			}
			goto Cast;
		}
		if (!(sclass & TYPE_PTR)) {
			*typediff = "different base types";
			return 0;
		}
		if (t == &null_ctype && s != &null_ctype) {
			*typediff = "different base types";
			return 0;
		}
		b1 = examine_pointer_target(t);
		b2 = examine_pointer_target(s);
		mod1 = t->ctype.modifiers & (MOD_IGN | MOD_NODEREF);
		mod2 = s->ctype.modifiers & (MOD_IGN | MOD_NODEREF);
		if (whitelist_pointers(b1, b2)) {
			/*
			 * assignments to/from void * are OK, provided that
			 * we do not remove qualifiers from pointed to [C]
			 * or mix address spaces [sparse].
			 */
			if (t->ctype.as != s->ctype.as) {
				*typediff = "different address spaces";
				return 0;
			}
			/*
			 * If this is a function pointer assignment, it is
			 * actually fine to assign a pointer to const data to
			 * it, as a function pointer points to const data
			 * implicitly, i.e., dereferencing it does not produce
			 * an lvalue.
			 */
			if (b1->type == SYM_FN)
				mod1 |= MOD_CONST;
			if (mod2 & ~mod1 & ~MOD_FUN_ATTR) {
				*typediff = "different modifiers";
				return 0;
			}
			goto Cast;
		}
		/* It's OK if the target is more volatile or const than the source */
		/* It's OK if the source is more pure/noreturn than the target */
		modr = mod1 & ~MOD_REV_QUAL;
		modl = mod2 &  MOD_REV_QUAL;
		*typediff = type_difference(&t->ctype, &s->ctype, modl, modr);
		if (*typediff)
			return 0;
		return 1;
	}

	if ((tclass & TYPE_COMPOUND) && s == t)
		return 1;

	if (tclass & TYPE_NUM) {
		/* XXX: need to turn into comparison with NULL */
		if (is_bool_type(t) && ((sclass & TYPE_PTR) || s == &nullptr_ctype))
			goto Cast;
		*typediff = "different base types";
		return 0;
	}
	*typediff = "invalid types";
	return 0;

Cast:
	*rp = cast_to(*rp, target);
	return 1;
}

static int compatible_assignment_types(struct expression *expr, struct symbol *target,
	struct expression **rp, const char *where)
{
	const char *typediff;

	if (!check_assignment_types(target, rp, &typediff)) {
		struct symbol *source = *rp ? (*rp)->ctype : NULL;
		warning(expr->pos, "incorrect type in %s (%s)", where, typediff);
		info(expr->pos, "   expected %s", show_typename(target));
		info(expr->pos, "   got %s", show_typename(source));
		*rp = cast_to(*rp, target);
		return 0;
	}

	return 1;
}

static int compatible_transparent_union(struct symbol *target,
	struct expression **rp)
{
	struct symbol *t, *member;
	classify_type(target, &t);
	if (t->type != SYM_UNION || !t->transparent_union)
		return 0;

	FOR_EACH_PTR(t->symbol_list, member) {
		const char *typediff;
		if (check_assignment_types(member, rp, &typediff))
			return 1;
	} END_FOR_EACH_PTR(member);

	return 0;
}

static int compatible_argument_type(struct expression *expr, struct symbol *target,
	struct expression **rp, const char *where)
{
	if (compatible_transparent_union(target, rp))
		return 1;

	return compatible_assignment_types(expr, target, rp, where);
}

static void mark_addressable(struct expression *expr)
{
	while (expr->type == EXPR_BINOP && expr->op == '+')
		expr = expr->left;
	if (expr->type == EXPR_SYMBOL) {
		struct symbol *sym = expr->symbol;
		sym->ctype.modifiers |= MOD_ADDRESSABLE;
	}
}

static void mark_assigned(struct expression *expr)
{
	struct symbol *sym;

	if (!expr)
		return;
	switch (expr->type) {
	case EXPR_SYMBOL:
		sym = expr->symbol;
		if (!sym)
			return;
		if (sym->type != SYM_NODE)
			return;
		sym->ctype.modifiers |= MOD_ASSIGNED;
		return;

	case EXPR_BINOP:
		mark_assigned(expr->left);
		mark_assigned(expr->right);
		return;
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
		mark_assigned(expr->cast_expression);
		return;
	case EXPR_SLICE:
		mark_assigned(expr->base);
		return;
	default:
		/* Hmm? */
		return;
	}
}

static void evaluate_assign_to(struct expression *left, struct symbol *type)
{
	if (type->ctype.modifiers & MOD_CONST)
		expression_error(left, "assignment to const expression");

	/* We know left is an lvalue, so it's a "preop-*" */
	mark_assigned(left->unop);
}

static struct symbol *evaluate_assignment(struct expression *expr)
{
	struct expression *left = expr->left;
	struct symbol *ltype;

	if (!lvalue_expression(left)) {
		expression_error(expr, "not an lvalue");
		return NULL;
	}

	ltype = left->ctype;

	if (expr->op != '=') {
		if (!evaluate_assign_op(expr))
			return NULL;
	} else {
		if (!compatible_assignment_types(expr, ltype, &expr->right, "assignment"))
			return NULL;
	}

	evaluate_assign_to(left, ltype);

	expr->ctype = ltype;
	return ltype;
}

static bool examining_fn_args;

static void examine_fn_arguments(struct symbol *fn)
{
	unsigned int saved_expanding = fn->expanding;
	bool saved_examining = examining_fn_args;
	struct symbol *s;

	fn->expanding = 1;
	examining_fn_args = true;
	FOR_EACH_PTR(fn->arguments, s) {
		struct symbol *arg = evaluate_symbol(s);
		/* Array/function arguments silently degenerate into pointers */
		if (arg) {
			struct symbol *ptr;
			switch(arg->type) {
			case SYM_ARRAY:
			case SYM_FN:
				ptr = alloc_symbol(s->pos, SYM_PTR);
				if (arg->type == SYM_ARRAY) {
					init_decayed_array_ptr(ptr, s->pos, s, arg);
					sym_extra_set(s, decayed_array, arg);
				} else {
					ptr->ctype.base_type = arg;
					combine_address_space(s->pos,
							      &ptr->ctype.as,
							      s->ctype.as);
					ptr->ctype.modifiers |=
						s->ctype.modifiers & MOD_PTRINHERIT;
				}

				s->ctype.base_type = ptr;
				s->ctype.as = NULL;
				s->ctype.modifiers &= ~MOD_PTRINHERIT;
				if (!s->explicit_alignment)
					s->ctype.alignment = 0;
				s->bit_size = 0;
				s->examined = 0;
				examine_symbol_type(s);
				break;
			default:
				/* nothing */
				break;
			}
		}
		if (s->needs_reexam ||
		    (sym_extra_get(s, decayed_array) && sym_extra_get(s, decayed_array)->needs_reexam))
			fn->needs_reexam = 1;
	} END_FOR_EACH_PTR(s);
	fn->expanding = saved_expanding;
	examining_fn_args = saved_examining;
}

static struct symbol *convert_to_as_mod(struct symbol *sym, struct ident *as, int mod)
{
	/* Take the modifiers of the pointer, and apply them to the member */
	mod |= sym->ctype.modifiers;
	if (sym->ctype.as != as || sym->ctype.modifiers != mod) {
		struct symbol *newsym = alloc_symbol(sym->pos, SYM_NODE);
		sym_copy(newsym, sym);
		newsym->ctype.as = as;
		newsym->ctype.modifiers = mod;
		sym = newsym;
	}
	return sym;
}

static struct symbol *create_pointer(struct expression *expr, struct symbol *sym, int degenerate)
{
	struct symbol *node = alloc_symbol(expr->pos, SYM_NODE);
	struct symbol *ptr = alloc_symbol(expr->pos, SYM_PTR);

	node->ctype.base_type = ptr;
	ptr->bit_size = bits_in_pointer;
	ptr->ctype.alignment = pointer_alignment;

	node->bit_size = bits_in_pointer;
	node->ctype.alignment = pointer_alignment;

	if (!expand_uneval_depth)
		access_symbol(sym);
	if (sym->ctype.modifiers & MOD_REGISTER) {
		if (sym->ident)
			warning(expr->pos, "taking address of 'register' variable '%s'", show_ident(sym->ident));
		else
			warning(expr->pos, "taking address of 'register' compound literal");
		sym->ctype.modifiers &= ~MOD_REGISTER;
	}
	unsigned int td_align = 0;
	unsigned long src_align = 0;
	bool td_locked = false;

	if (sym->type == SYM_NODE && !sym->ident && sym->initializer)
		ptr->ptr_cl_pointee = 1;

	if (degenerate &&
	    (sym->type == SYM_ARRAY ||
	     (sym->type == SYM_NODE && sym->ctype.base_type &&
	      sym->ctype.base_type->type == SYM_ARRAY))) {
		struct symbol *array = sym->type == SYM_ARRAY ?
			sym : sym->ctype.base_type;

		init_decayed_array_ptr(ptr, sym->pos, sym, array);
		if (array->suppressed_type_warn || sym->suppressed_type_warn) {
			sym_extra_set(ptr, decayed_array, array);
			ptr->suppressed_type_warn = 1;
			node->suppressed_type_warn = 1;
		}
		return node;
	}
	bool orig_sup = sym->suppressed_type_warn;
	if (sym->type == SYM_NODE) {
		unsigned long na = sym_access_align(sym);

		src_align = sym_extra_get(sym, container_align);
		if (na && (!src_align || na < src_align))
			src_align = na;
		td_align = sym->typedef_alignment;
		td_locked = sym->typedef_align_locked;
		combine_address_space(sym->pos, &ptr->ctype.as, sym->ctype.as);
		ptr->ctype.modifiers |= sym->ctype.modifiers & MOD_PTRINHERIT;
		sym = sym->ctype.base_type;
	} else {
		src_align = sym_extra_get(sym, container_align);
	}
	inherit_target_typedef_alignment(ptr, sym, td_align, td_locked);
	if (src_align) {
		unsigned long base_a = sym_access_align(sym);

		if (!base_a || src_align < base_a)
			sym_extra_set(ptr, container_align, (unsigned int)src_align);
	}
	ptr->ctype.base_type = sym;
	if (orig_sup || (sym && sym->suppressed_type_warn)) {
		ptr->suppressed_type_warn = 1;
		node->suppressed_type_warn = 1;
	}

	return node;
}

/* Arrays degenerate into pointers on pointer arithmetic */
struct symbol *degenerate(struct expression *expr)
{
	struct symbol *ctype, *base;

	if (!expr)
		return NULL;
	ctype = expr->ctype;
	if (!ctype)
		return NULL;
	base = examine_symbol_type(ctype);
	if (ctype->type == SYM_NODE)
		base = ctype->ctype.base_type;
	/*
	 * Arrays degenerate into pointers to the entries, while
	 * functions degenerate into pointers to themselves.
	 * If array was part of non-lvalue compound, we create a copy
	 * of that compound first and then act as if we were dealing with
	 * the corresponding field in there.
	 */
	switch (base->type) {
	case SYM_ARRAY:
		if (expr->type == EXPR_SLICE) {
			struct symbol *a = alloc_symbol(expr->pos, SYM_NODE);
			struct expression *e0, *e1, *e2, *e3, *e4;

			a->ctype.base_type = expr->base->ctype;
			a->bit_size = expr->base->ctype->bit_size;
			a->array_size = expr->base->ctype->array_size;

			e0 = alloc_expression(expr->pos, EXPR_SYMBOL);
			e0->symbol = a;
			e0->ctype = &lazy_ptr_ctype;

			e1 = alloc_expression(expr->pos, EXPR_PREOP);
			e1->unop = e0;
			e1->op = '*';
			e1->ctype = expr->base->ctype;	/* XXX */

			e2 = alloc_expression(expr->pos, EXPR_ASSIGNMENT);
			e2->left = e1;
			e2->right = expr->base;
			e2->op = '=';
			e2->ctype = expr->base->ctype;

			if (expr->r_bitpos) {
				e3 = alloc_expression(expr->pos, EXPR_BINOP);
				e3->op = '+';
				e3->left = e0;
				e3->right = alloc_const_expression(expr->pos,
							bits_to_bytes(expr->r_bitpos));
				e3->ctype = &lazy_ptr_ctype;
			} else {
				e3 = e0;
			}

			e4 = alloc_expression(expr->pos, EXPR_COMMA);
			e4->left = e2;
			e4->right = e3;
			e4->ctype = &lazy_ptr_ctype;

			expr->unop = e4;
			expr->type = EXPR_PREOP;
			expr->op = '*';
		}
	case SYM_FN:
		if (expr->op != '*' || expr->type != EXPR_PREOP) {
			expression_error(expr, "strange non-value function or array");
			return &bad_ctype;
		}
		if (ctype->builtin)
			sparse_error(expr->pos, "taking the address of built-in function '%s'", show_ident(ctype->ident)); 
		*expr = *expr->unop;
		ctype = create_pointer(expr, ctype, 1);
		expr->ctype = ctype;
		mark_addressable(expr);
	default:
		/* nothing */;
	}
	return ctype;
}

static struct symbol *evaluate_addressof(struct expression *expr)
{
	struct expression *op = expr->unop;
	struct symbol *ctype;

	if (op->op != '*' || op->type != EXPR_PREOP) {
		expression_error(expr, "not addressable");
		return NULL;
	}
	ctype = op->ctype;
	if (ctype->builtin)
		sparse_error(expr->pos, "taking the address of built-in function '%s'", show_ident(ctype->ident));
	*expr = *op->unop;

	mark_addressable(expr);

	/*
	 * symbol expression evaluation is lazy about the type
	 * of the sub-expression, so we may have to generate
	 * the type here if so..
	 */
	if (expr->ctype == &lazy_ptr_ctype) {
		ctype = create_pointer(expr, ctype, 0);
		expr->ctype = ctype;
	}
	return expr->ctype;
}


static struct symbol *evaluate_dereference(struct expression *expr)
{
	struct expression *op = expr->unop;
	struct symbol *ctype = op->ctype, *node, *target;
	unsigned int td_align = 0;

	/* Simplify: *&(expr) => (expr) */
	if (op->type == EXPR_PREOP && op->op == '&') {
		*expr = *op->unop;
		expr->flags = CEF_NONE;
		return expr->ctype;
	}

	examine_symbol_type(ctype);

	unsigned int outer_ca = sym_extra_get(ctype, container_align);

	/* Dereferencing a node drops all the node information. */
	if (ctype->type == SYM_NODE) {
		unsigned long na = sym_access_align(ctype);

		if (na && (!outer_ca || na < outer_ca))
			outer_ca = (unsigned int)na;
		ctype = ctype->ctype.base_type;
	}

	target = ctype->ctype.base_type;

	switch (ctype->type) {
	default:
		expression_error(expr, "cannot dereference this type");
		return NULL;
	case SYM_FN:
		*expr = *op;
		return expr->ctype;
	case SYM_PTR:
		examine_symbol_type(target);
		if (!ctype->typedef_align_locked && target->type == SYM_NODE)
			td_align = node_resolved_typedef_alignment(target);
		node = alloc_symbol(expr->pos, SYM_NODE);
		node->ctype.modifiers = target->ctype.modifiers & MOD_SPECIFIER;
		merge_type(node, ctype);
		break;

	case SYM_ARRAY: {
		unsigned long arr_align;
		unsigned long target_align;

		if (!lvalue_expression(op)) {
			expression_error(op, "non-lvalue array??");
			return NULL;
		}

		/* Do the implied "addressof" on the array */
		*op = *op->unop;

		/*
		 * When an array is dereferenced, we need to pick
		 * up the attributes of the original node too..
		 */
		node = alloc_symbol(expr->pos, SYM_NODE);
		merge_type(node, op->ctype);
		merge_type(node, ctype);
		arr_align = sym_access_align(ctype);
		if (outer_ca && (!arr_align || outer_ca < arr_align))
			arr_align = outer_ca;
		target_align = sym_access_align(target);
		if (arr_align && (!target_align || arr_align < target_align) &&
		    (!sym_extra_get(node, container_align) ||
		     arr_align < sym_extra_get(node, container_align)))
			sym_extra_set(node, container_align, (unsigned int)arr_align);
		break;
	}
	}

	if (ctype->typedef_alignment > td_align)
		td_align = ctype->typedef_alignment;
	if (td_align && node->ctype.base_type &&
	    node->ctype.base_type->type != SYM_FN) {
		set_node_typedef_alignment(node, td_align);
		if (ctype->typedef_align_locked)
			node->typedef_align_locked = 1;
	}
	if (sym_extra_get(ctype, container_align) &&
	    (!sym_extra_get(node, container_align) ||
	     sym_extra_get(ctype, container_align) < sym_extra_get(node, container_align)))
		sym_extra_set(node, container_align, sym_extra_get(ctype, container_align));

	if (target && !is_void_type(target))
		freeze_or_capture_expr_layout(expr, target);
	node->bit_size = target->bit_size;
	node->array_size = target->array_size;

	expr->ctype = node;
	return node;
}

/*
 * Unary post-ops: x++ and x--
 */
static struct symbol *evaluate_postop(struct expression *expr)
{
	struct expression *op = expr->unop;
	struct symbol *ctype = op->ctype;
	int class = classify_type(ctype, &ctype);
	int multiply = 0;

	if (!class || class & TYPE_COMPOUND) {
		expression_error(expr, "need scalar for ++/--");
		return NULL;
	}
	if (!lvalue_expression(expr->unop)) {
		expression_error(expr, "need lvalue expression for ++/--");
		return NULL;
	}

	unrestrict(expr, class, &ctype);

	if (class & TYPE_NUM) {
		multiply = 1;
	} else if (class == TYPE_PTR) {
		struct symbol *target = examine_pointer_target(ctype);
		if (!is_function(target)) {
			if (target && !is_void_type(target))
				freeze_or_capture_expr_layout(expr, target);
			multiply = bits_to_bytes(target->bit_size);
		}
	}

	if (multiply) {
		evaluate_assign_to(op, op->ctype);
		expr->op_value = multiply;
		expr->ctype = ctype;
		return ctype;
	}

	expression_error(expr, "bad argument type for ++/--");
	return NULL;
}

static struct symbol *evaluate_sign(struct expression *expr)
{
	struct symbol *ctype = expr->unop->ctype;
	int class = classify_type(ctype, &ctype);
	unsigned char flags = expr->unop->flags & ~CEF_CONST_MASK;

	/* should be an arithmetic type */
	if (!(class & TYPE_NUM))
		return bad_expr_type(expr);
	if (class & TYPE_RESTRICT)
		goto Restr;
Normal:
	if (!(class & TYPE_FLOAT)) {
		ctype = integer_promotion(ctype);
		expr->unop = cast_to(expr->unop, ctype);
	} else if (expr->op != '~') {
		/* no conversions needed */
	} else {
		return bad_expr_type(expr);
	}
	if (expr->op == '+') {
		*expr = *expr->unop;
		expr->flags = flags;
		expr->ctype = ctype;
		return ctype;
	}
	expr->flags = flags;
	expr->ctype = ctype;

	/*
	 * We simplify sign ops of constants early, turning
	 * a constant with a sign into just a plain constant
	 * rather than a preop.
	 */
	early_simplify_preop(expr);
	return ctype;
Restr: {
	int r = restricted_unop(expr->op, &ctype);
	if (r < 0)
		return bad_expr_type(expr);
	if (r)
		unrestrict(expr, class, &ctype);
	goto Normal;
}
}

static struct symbol *evaluate_preop(struct expression *expr)
{
	struct symbol *ctype = expr->unop->ctype;

	switch (expr->op) {
	case '(':
		*expr = *expr->unop;
		return ctype;

	case '+':
	case '-':
	case '~':
		return evaluate_sign(expr);

	case '*':
		return evaluate_dereference(expr);

	case '&':
		return evaluate_addressof(expr);

	case SPECIAL_INCREMENT:
	case SPECIAL_DECREMENT:
		/*
		 * From a type evaluation standpoint the preops are
		 * the same as the postops
		 */
		return evaluate_postop(expr);

	case '!':
		ctype = degenerate(expr->unop);
		expr->flags = expr->unop->flags & ~CEF_CONST_MASK;
		/*
		 * A logical negation never yields an address constant
		 * [6.6(9)], though negating an address constant yields
		 * an arithmetic constant expression.
		 */
		if (expr->unop->flags & CEF_ADDR) {
			expr->flags &= ~CEF_ADDR;
			expr->flags |= CEF_ACE;
		}

		if (is_safe_type(ctype))
			warning(expr->pos, "testing a 'safe expression'");
		if (is_float_type(ctype)) {
			struct expression *arg = expr->unop;
			expr->type = EXPR_COMPARE;
			expr->op = SPECIAL_EQUAL;
			expr->left = arg;
			expr->right = alloc_expression(expr->pos, EXPR_FVALUE);
			expr->right->ctype = ctype;
			if (is_binary128_float_type(ctype))
				expr->right->fvalue_b128 = 1;
			expr->right->fvalue = 0;
		} else if (is_fouled_type(ctype)) {
			warn_fouled_degrade(expr->pos, ctype);
		}
		/* the result is int [6.5.3.3(5)]*/
		ctype = &int_ctype;
		break;

	default:
		break;
	}
	expr->ctype = ctype;
	return ctype;
}

static struct symbol *find_identifier_rec(struct ident *ident,
					  struct symbol_list *_list,
					  int *offset,
					  const struct sym_visit_frame *active)
{
	struct ptr_list *head = (struct ptr_list *)_list;
	struct ptr_list *list = head;

	if (!head)
		return NULL;
	do {
		int i;
		for (i = 0; i < list->nr; i++) {
			struct symbol *sym = (struct symbol *) list->list[i];
			if (sym->ident) {
				if (sym->ident != ident)
					continue;
				*offset = sym->offset;
				return sym;
			} else {
				struct symbol *ctype = sym->ctype.base_type;
				struct sym_visit_frame frame;
				struct symbol *sub;
				if (!ctype)
					continue;
				if (ctype->type != SYM_UNION && ctype->type != SYM_STRUCT)
					continue;
				/* Skip cyclic anonymous members. */
				if (sym_visit_active(active, ctype))
					continue;
				frame.sym = ctype;
				frame.prev = active;
				sub = find_identifier_rec(ident,
							  ctype->symbol_list,
							  offset, &frame);
				if (!sub)
					continue;
				*offset += sym->offset;
				return sub;
			}	
		}
	} while ((list = list->next) != head);
	return NULL;
}

static struct symbol *find_identifier(struct ident *ident,
				      struct symbol_list *_list, int *offset)
{
	return find_identifier_rec(ident, _list, offset, NULL);
}

static struct expression *evaluate_offset(struct expression *expr, unsigned long offset)
{
	struct expression *add;

	/*
	 * Create a new add-expression
	 *
	 * NOTE! Even if we just add zero, we need a new node
	 * for the member pointer, since it has a different
	 * type than the original pointer. We could make that
	 * be just a cast, but the fact is, a node is a node,
	 * so we might as well just do the "add zero" here.
	 */
	add = alloc_expression(expr->pos, EXPR_BINOP);
	add->op = '+';
	add->left = expr;
	add->right = alloc_expression(expr->pos, EXPR_VALUE);
	add->right->ctype = &int_ctype;
	add->right->value = offset;

	/*
	 * The ctype of the pointer will be lazily evaluated if
	 * we ever take the address of this member dereference..
	 */
	add->ctype = &lazy_ptr_ctype;
	/*
	 * The resulting address of a member access through an address
	 * constant is an address constant again [6.6(9)].
	 */
	add->flags = expr->flags;

	return add;
}

/* structure/union dereference */
static struct symbol *evaluate_member_dereference(struct expression *expr)
{
	int offset;
	struct symbol *ctype, *member;
	struct expression *deref = expr->deref, *add;
	struct ident *ident = expr->member;
	struct ident *address_space;
	unsigned int mod, c_align;

	if (!evaluate_expression(deref))
		return NULL;
	if (!ident) {
		expression_error(expr, "bad member name");
		return NULL;
	}

	ctype = deref->ctype;
	examine_symbol_type(ctype);
	c_align = sym_extra_get(ctype, container_align);
	{
		unsigned long access_align = sym_access_align(ctype);

		if (access_align && (!c_align || access_align < c_align))
			c_align = (unsigned int)access_align;
	}
	address_space = ctype->ctype.as;
	mod = ctype->ctype.modifiers;
	if (ctype->type == SYM_NODE) {
		ctype = ctype->ctype.base_type;
		if (sym_extra_get(ctype, container_align) &&
		    (!c_align || sym_extra_get(ctype, container_align) < c_align))
			c_align = sym_extra_get(ctype, container_align);
		combine_address_space(deref->pos, &address_space, ctype->ctype.as);
		mod |= ctype->ctype.modifiers;
	}
	if (!ctype || (ctype->type != SYM_STRUCT && ctype->type != SYM_UNION)) {
		expression_error(expr, "expected structure or union");
		return NULL;
	}
	freeze_or_capture_expr_layout(expr, ctype);
	offset = 0;
	member = ctype->defined ? find_identifier(ident, ctype->symbol_list, &offset) : NULL;
	if (!member) {
		const char *type = ctype->type == SYM_STRUCT ? "struct" : "union";
		const char *name = "<unnamed>";
		int namelen = 9;
		if (ctype->ident) {
			name = ctype->ident->name;
			namelen = ctype->ident->len;
		}
		if (ctype->defined && ctype->symbol_list)
			expression_error(expr, "no member '%s' in %s %.*s",
				show_ident(ident), type, namelen, name);
		else
			expression_error(expr, "using member '%s' in "
				"incomplete %s %.*s", show_ident(ident),
				type, namelen, name);
		return NULL;
	}

	/*
	 * The member needs to take on the address space and modifiers of
	 * the "parent" type.
	 */
	member = convert_to_as_mod(member, address_space,
				    mod & (MOD_PTRINHERIT | MOD_CONSTEXPR));
	if (c_align) {
		unsigned int clamped = clamp_align_by_offset(c_align, offset);
		unsigned long mem_align = sym_access_align(member);

		if (clamped &&
		    (!mem_align || clamped < mem_align) &&
		    (!sym_extra_get(member, container_align) ||
		     clamped < sym_extra_get(member, container_align))) {
			struct symbol *mcopy = alloc_symbol(member->pos,
							    member->type);

			sym_copy(mcopy, member);
			sym_extra_set(mcopy, container_align, clamped);
			member = mcopy;
		}
	}
	ctype = get_base_type(member);

	if (!lvalue_expression(deref)) {
		if (deref->type != EXPR_SLICE) {
			expr->base = deref;
			expr->r_bitpos = 0;
		} else {
			expr->base = deref->base;
			expr->r_bitpos = deref->r_bitpos;
		}
		expr->r_bitpos += bytes_to_bits(offset);
		expr->type = EXPR_SLICE;
		expr->r_bitpos += member->bit_offset;
		expr->ctype = member;
		return member;
	}

	deref = deref->unop;
	expr->deref = deref;

	add = evaluate_offset(deref, offset);
	expr->type = EXPR_PREOP;
	expr->op = '*';
	expr->unop = add;
	if (mod & MOD_CONSTEXPR)
		expr->flags = constexpr_value_flags(ctype);

	expr->ctype = member;
	return member;
}

static int is_promoted(struct expression *expr)
{
	while (1) {
		switch (expr->type) {
		case EXPR_BINOP:
		case EXPR_SELECT:
		case EXPR_CONDITIONAL:
			return 1;
		case EXPR_COMMA:
			expr = expr->right;
			continue;
		case EXPR_IMPLIED_CAST:
			expr = expr->cast_expression;
			continue;
		case EXPR_PREOP:
			switch (expr->op) {
			case '(':
				expr = expr->unop;
				continue;
			case '+':
			case '-':
			case '~':
				return 1;
			default:
				return 0;
			}
		default:
			return 0;
		}
	}
}


static struct symbol *evaluate_type_information(struct expression *expr)
{
	struct symbol *sym = expr->cast_type;
	if (!sym) {
		unevaluated_expr_depth++;
		sym = evaluate_expression(expr->cast_expression);
		unevaluated_expr_depth--;
		if (!sym)
			return NULL;
		/*
		 * Expressions of restricted types will possibly get
		 * promoted - check that here
		 */
		if (is_restricted_type(sym)) {
			if (!is_bitint_type(sym) && sym->bit_size < bits_in_int &&
			    is_promoted(expr->cast_expression))
				sym = &int_ctype;
		} else if (is_fouled_type(sym)) {
			sym = &int_ctype;
		}
	} else {
		sym = maybe_clone_tu0_preamble_type(sym);
		expr->cast_type = sym;
	}
	unevaluated_expr_depth++;
	examine_symbol_type(sym);
	unevaluated_expr_depth--;
	if (typeof_reaches_resolving(sym, 0)) {
		sparse_error(expr->pos, "recursive typeof");
		return NULL;
	}
	if (is_bitfield_type(sym)) {
		expression_error(expr, "trying to examine bitfield type");
		return NULL;
	}
	return sym;
}

static struct symbol *evaluate_sizeof(struct expression *expr)
{
	struct symbol_list **saved_vla_defer = sizeof_vla_defer_list;
	struct symbol_list *vla_defers = NULL;
	struct symbol *type;
	int size;

	if (expr->sizing)
		return NULL;
	expr->sizing = 1;
	sizeof_type_info_depth++;
	sizeof_vla_defer_list = &vla_defers;
	type = evaluate_type_information(expr);
	sizeof_vla_defer_list = saved_vla_defer;
	sizeof_type_info_depth--;
	if (!type) {
		finish_sizeof_vla_bitwise(&vla_defers, NULL, false,
					  saved_vla_defer);
		expr->sizing = 0;
		return NULL;
	}

	size = type->bit_size;

	if (size < 0 && is_void_type(type)) {
		if (Wpointer_arith)
			warning(expr->pos, "expression using sizeof(void)");
		size = bits_in_char;
	}

	if (is_bool_underlying_type(type)) {
		if (Wsizeof_bool && cbase_type(type) == &bool_ctype)
			warning(expr->pos, "expression using sizeof _Bool");
		size = bits_to_bytes(bits_in_bool) * bits_in_char;
	}

	if (is_function(type->ctype.base_type)) {
		if (Wpointer_arith)
			warning(expr->pos, "expression using sizeof on a function");
		size = bits_in_char;
	}

	if (has_flexible_array(type) && Wflexible_array_sizeof)
		warning(expr->pos, "using sizeof on a flexible structure");

	if (is_array_type(type) && size < 0) {	// VLA, 1-dimension only
		struct expression *base, *size;
		struct symbol *base_type;
		struct symbol *size_res;

		if (type->type == SYM_NODE)
			type = type->ctype.base_type;	// strip the SYM_NODE
		if (!type->array_size || type->vla_sizing ||
		    type->array_size->sizing)
			goto error;
		base_type = get_base_type(type);
		if (!base_type)
			goto error;
		type->vla_sizing = 1;
		if (base_type->bit_size <= 0) {
			base = alloc_expression(expr->pos, EXPR_SIZEOF);
			base->cast_type = base_type;
			if (!evaluate_sizeof(base)) {
				type->vla_sizing = 0;
				goto error;
			}
		} else {
			freeze_or_capture_expr_layout(expr, base_type);
			base = alloc_expression(expr->pos, EXPR_VALUE);
			base->value = bits_to_bytes(base_type->bit_size);
			base->ctype = size_t_ctype;
		}
		size = alloc_expression(expr->pos, EXPR_CAST);
		size->cast_type = size_t_ctype;
		/*
		 * The size expression of a VLA type from the -include preamble
		 * is shared by all translation units and is only evaluated
		 * once. Let freeze_vm_type_vlas() evaluate it so that the
		 * layout freezes are recorded in type->vla_freezes and
		 * reapplied in later translation units.
		 */
		if (!unevaluated_expr_depth && in_preamble(type) &&
		    type->array_size && !type->array_size->vla_evaluated)
			freeze_vm_type_vlas(type, 0);
		if (unevaluated_expr_depth && type->array_size &&
		    !type->array_size->vla_evaluated) {
			size->cast_expression = clone_probe_expr(type->array_size);
		} else {
			size->cast_expression = type->array_size;
			if (!unevaluated_expr_depth && type->array_size)
				type->array_size->vla_evaluated = 1;
		}
		size_res = evaluate_cast_expr(size, type->array_size_probed,
					      type->array_size_probed_error);
		type->vla_sizing = 0;
		{
			bool direct_unsup = size_res && size->cast_expression &&
					    valid_type(size->cast_expression->ctype) &&
					    !suppress_warnings &&
					    !(has_error && !Wsparse_error);

			finish_sizeof_vla_bitwise(&vla_defers, type,
						  direct_unsup,
						  saved_vla_defer);
		}
		if (!size_res || !size->cast_expression ||
		    !valid_type(size->cast_expression->ctype))
			goto error;
		if (!unevaluated_expr_depth)
			freeze_vm_type_vlas(type, 0);
		expr->left = size;
		expr->right = base;
		expr->type = EXPR_BINOP;
		expr->op = '*';
		expr->sizing = 0;
		return expr->ctype = size_t_ctype;
	}

error:
	finish_sizeof_vla_bitwise(&vla_defers, NULL, false, saved_vla_defer);
	expr->sizing = 0;
	if ((size < 0) || (size & (bits_in_char - 1)))
		expression_error(expr, "cannot size expression");

	expr_set_value(expr, bits_to_bytes(size));
	expr->ctype = size_t_ctype;
	return size_t_ctype;
}

static struct symbol *evaluate_ptrsizeof(struct expression *expr)
{
	struct symbol *type;
	int size;

	type = evaluate_type_information(expr);
	if (!type)
		return NULL;

	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	if (!type)
		return NULL;
	switch (type->type) {
	case SYM_ARRAY:
		break;
	case SYM_PTR:
		type = get_base_type(type);
		if (type)
			break;
	default:
		expression_error(expr, "expected pointer expression");
		return NULL;
	}
	size = type->bit_size;
	if (size & (bits_in_char-1))
		size = 0;
	expr_set_value(expr, bits_to_bytes(size));
	expr->ctype = size_t_ctype;
	return size_t_ctype;
}

static bool is_incomplete_alignof_type(struct symbol *type, bool is_type)
{
	while (type && type->type == SYM_NODE)
		type = type->ctype.base_type;
	while (type && type->type == SYM_ARRAY) {
		if (is_type && !type->array_size)
			return true;
		type = type->ctype.base_type;
		while (type && type->type == SYM_NODE)
			type = type->ctype.base_type;
	}
	return !type || (type->bit_size < 0 && type->type != SYM_FN);
}

static struct symbol *evaluate_alignof(struct expression *expr)
{
	struct symbol *type;
	bool is_type = expr->cast_type != NULL;

	type = evaluate_type_information(expr);
	if (!type)
		return NULL;

	if (is_incomplete_alignof_type(type, is_type))
		expression_error(expr, "cannot size alignment of incomplete type");

	expr_set_value(expr, type->ctype.alignment);
	expr->ctype = size_t_ctype;
	return size_t_ctype;
}

static int evaluate_fn_arguments(struct symbol_list *argtypes,
				 struct expression_list *head, bool kr_args)
{
	struct expression *expr;
	struct symbol *argtype;
	int i = 1;

	PREPARE_PTR_LIST(argtypes, argtype);
	FOR_EACH_PTR (head, expr) {
		struct expression **p = THIS_ADDRESS(expr);
		struct symbol *ctype, *target;
		ctype = evaluate_expression(expr);

		if (!ctype)
			return 0;

		target = argtype;
		if (!target) {
			struct symbol *type, *promoted;
			int class = classify_type(ctype, &type);
			if (is_int(class)) {
				promoted = integer_promotion(type);
				if ((class & TYPE_FOULED) ||
				    (Wbitwise_variadic &&
				     (class & TYPE_RESTRICT) &&
				     !is_restricted_type(promoted)))
					unrestrict(expr, class, &type);
				*p = cast_to(expr, integer_promotion(type));
			} else if (class & TYPE_FLOAT) {
				if (type->rank < 0)
					*p = cast_to(expr, &double_ctype);
			} else if (class & TYPE_PTR) {
				if (expr->ctype == &null_ctype)
					*p = cast_to(expr, &ptr_ctype);
				else
					degenerate(expr);
			} else if (type == &nullptr_ctype) {
				degenerate(expr);
			}
		} else if (!target->forced_arg){
			static char where[30];
			examine_symbol_type(target);
			if (kr_args) {
				struct symbol *promoted = kr_promoted_param_type(target);
				if (promoted) {
					unsigned long keep = 0;
					struct ident *as = NULL;
					struct symbol *cur = target;

					while (cur && cur->type == SYM_NODE) {
						keep |= cur->ctype.modifiers &
							(MOD_NOCAST | MOD_NODEREF | MOD_SAFE);
						if (!as && cur->ctype.as)
							as = cur->ctype.as;
						cur = cur->ctype.base_type;
					}
					if (keep || as) {
						struct symbol *wrapped = alloc_symbol(target->pos, SYM_NODE);
						wrapped->ctype.base_type = promoted;
						wrapped->ctype.modifiers = keep;
						wrapped->ctype.as = as;
						wrapped->bit_size = promoted->bit_size;
						wrapped->ctype.alignment = promoted->ctype.alignment;
						wrapped->examined = 1;
						target = wrapped;
					} else {
						target = promoted;
					}
				}
			}
			sprintf(where, "argument %d", i);
			compatible_argument_type(expr, target, p, where);
		} else {
			struct symbol *t, *s;
			int tclass, sclass;

			examine_symbol_type(target);
			degenerate(expr);
			tclass = classify_type(target, &t);
			sclass = classify_type(expr->ctype, &s);
			if ((tclass || t == &nullptr_ctype) &&
			    (sclass || s == &nullptr_ctype) &&
			    !(tclass & TYPE_COMPOUND) &&
			    !(sclass & TYPE_COMPOUND))
				*p = force_cast_to(expr, target);
		}

		i++;
		NEXT_PTR_LIST(argtype);
	} END_FOR_EACH_PTR(expr);
	FINISH_PTR_LIST(argtype);
	return 1;
}

int evaluate_arguments(struct symbol_list *argtypes, struct expression_list *head)
{
	return evaluate_fn_arguments(argtypes, head, false);
}

static bool collect_member_union_steps(struct symbol *agg,
				       struct symbol *target,
				       unsigned int base_off,
				       struct init_union_step **out,
				       const struct sym_visit_frame *active)
{
	struct sym_visit_frame frame;
	struct symbol *m;

	if (!agg || !target)
		return false;
	if (agg->type == SYM_NODE)
		agg = agg->ctype.base_type;
	if (!agg || (agg->type != SYM_STRUCT && agg->type != SYM_UNION))
		return false;
	/* Do not recurse forever into cyclic anonymous members. */
	if (sym_visit_active(active, agg))
		return false;
	frame.sym = agg;
	frame.prev = active;

	FOR_EACH_PTR(agg->symbol_list, m) {
		if (m == target) {
			if (agg->type == SYM_UNION) {
				struct init_union_step *step = __alloc_init_union_step(0);
				step->offset = base_off;
				step->union_type = agg;
				step->member = m;
				step->next = NULL;
				*out = step;
			} else {
				*out = NULL;
			}
			return true;
		}
		if (!m->ident) {
			struct init_union_step *sub = NULL;

			if (collect_member_union_steps(m->ctype.base_type, target,
						       base_off + m->offset,
						       &sub, &frame)) {
				if (agg->type == SYM_UNION) {
					struct init_union_step *step = __alloc_init_union_step(0);
					step->offset = base_off;
					step->union_type = agg;
					step->member = m;
					step->next = sub;
					*out = step;
				} else {
					*out = sub;
				}
				return true;
			}
		}
	} END_FOR_EACH_PTR(m);
	return false;
}

static void convert_index(struct expression *e)
{
	struct expression *child = e->idx_expression;
	unsigned from = e->idx_from;
	unsigned to = e->idx_to + 1;
	e->type = EXPR_POS;
	e->init_offset = from * bits_to_bytes(e->ctype->bit_size);
	e->init_nr = to - from;
	e->init_expr = child;
	e->pos_union_steps = NULL;
}

static void convert_ident(struct expression *e, struct symbol *parent_ctype)
{
	struct expression *child = e->ident_expression;
	struct symbol *field = e->field;
	struct init_union_step *steps = NULL;
	int offset = e->offset;

	collect_member_union_steps(parent_ctype, field, 0, &steps, NULL);
	e->type = EXPR_POS;
	e->init_offset = offset;
	e->init_nr = 1;
	e->init_expr = child;
	e->pos_union_steps = steps;
}

static void convert_designators(struct expression *e, struct symbol *ctype)
{
	while (e) {
		if (e->type == EXPR_INDEX) {
			convert_index(e);
			ctype = e->ctype;
		} else if (e->type == EXPR_IDENTIFIER) {
			convert_ident(e, ctype);
			ctype = e->ctype;
		} else {
			break;
		}
		e = e->init_expr;
	}
}

static void excess(struct expression *e, const char *s)
{
	warning(e->pos, "excessive elements in %s initializer", s);
}

/*
 * implicit designator for the first element
 */
static struct expression *first_subobject(struct symbol *ctype, int class,
					  struct expression **v,
					  bool *bounds_err,
					  unsigned long long base_offset)
{
	struct expression *e = *v, *new;

	if (ctype->type == SYM_NODE)
		ctype = ctype->ctype.base_type;

	if (class & TYPE_PTR) { /* array */
		struct symbol *elem = ctype->ctype.base_type;

		if (!ctype->bit_size)
			return NULL;
		if (elem && elem->bit_size >= 0) {
			unsigned long long elem_bytes =
				bits_to_bytes(elem->bit_size);

			if (base_offset > (unsigned long long)INT_MAX ||
			    (elem_bytes &&
			     1ULL > ((unsigned long long)INT_MAX - base_offset) /
				    elem_bytes)) {
				expression_error(e, "index out of bounds in initializer");
				if (bounds_err)
					*bounds_err = true;
				return NULL;
			}
		}
		new = alloc_expression(e->pos, EXPR_INDEX);
		new->idx_expression = e;
		new->ctype = elem;
	} else  {
		struct symbol *field, *p;
		PREPARE_PTR_LIST(ctype->symbol_list, p);
		while (p && !p->ident && is_bitfield_type(p))
			NEXT_PTR_LIST(p);
		field = p;
		FINISH_PTR_LIST(p);
		if (!field)
			return NULL;
		new = alloc_expression(e->pos, EXPR_IDENTIFIER);
		new->ident_expression = e;
		new->field = new->ctype = field;
		new->offset = field->offset;
	}
	*v = new;
	return new;
}

/*
 * sanity-check explicit designators; return the innermost one or NULL
 * in case of error.  Assign types.
 */
static struct expression *check_designators(struct expression *e,
					    struct symbol *ctype,
					    unsigned long long base_offset)
{
	struct expression *last = NULL;
	const char *err;
	while (1) {
		if (ctype->type == SYM_NODE)
			ctype = ctype->ctype.base_type;
		if (e->type == EXPR_INDEX) {
			struct symbol *type;
			if (ctype->type != SYM_ARRAY) {
				err = "array index in non-array";
				break;
			}
			type = ctype->ctype.base_type;
			if (e->idx_neg || e->idx_huge || e->idx_from > e->idx_to) {
				err = "index out of bounds in";
				break;
			}
			if (type->bit_size >= 0) {
				unsigned long long elem_bits = array_element_offset(type->bit_size, 1);
				unsigned long long elem_bytes = bits_to_bytes(type->bit_size);
				unsigned long long offset = elem_bits * e->idx_to;

				if (base_offset > (unsigned long long)INT_MAX ||
				    (elem_bytes &&
				     (e->idx_to + 1ULL) >
				     ((unsigned long long)INT_MAX - base_offset) / elem_bytes) ||
				    (ctype->bit_size >= 0 &&
				     offset >= (unsigned long long)ctype->bit_size)) {
					err = "index out of bounds in";
					break;
				}
				base_offset += elem_bytes * e->idx_to;
			}
			e->ctype = ctype = type;
			ctype = type;
			last = e;
			if (!e->idx_expression) {
				err = "invalid";
				break;
			}
			e = e->idx_expression;
		} else if (e->type == EXPR_IDENTIFIER) {
			int offset = 0;
			if (ctype->type != SYM_STRUCT && ctype->type != SYM_UNION) {
				err = "field name not in struct or union";
				break;
			}
			ctype = find_identifier(e->expr_ident, ctype->symbol_list, &offset);
			if (!ctype) {
				err = "unknown field name in";
				break;
			}
			e->offset = offset;
			e->field = e->ctype = ctype;
			base_offset += (unsigned long long)offset;
			last = e;
			if (!e->ident_expression) {
				err = "invalid";
				break;
			}
			e = e->ident_expression;
		} else if (e->type == EXPR_POS) {
			err = "internal front-end error: EXPR_POS in";
			break;
		} else
			return last;
	}
	expression_error(e, "%s initializer", err);
	return NULL;
}

/*
 * choose the next subobject to initialize.
 *
 * Get designators for next element, switch old ones to EXPR_POS.
 * Return the resulting expression or NULL if we'd run out of subobjects.
 * The innermost designator is returned in *v.  Designators in old
 * are assumed to be already sanity-checked.
 */
static struct expression *next_designators_rec(struct expression *old,
			     struct symbol *ctype,
			     struct expression *e, struct expression **v,
			     bool *bounds_err, unsigned long long base_offset)
{
	struct expression *new = NULL;

	if (!old)
		return NULL;
	if (old->type == EXPR_INDEX) {
		struct expression *copy;
		unsigned long long elem_bytes;
		unsigned n;

		elem_bytes = old->ctype->bit_size >= 0 ?
			(unsigned long long)bits_to_bytes(old->ctype->bit_size) : 0;
		copy = next_designators_rec(old->idx_expression,
					    old->ctype, e, v, bounds_err,
					    base_offset + elem_bytes * old->idx_to);
		if (!copy) {
			unsigned long long next_idx;

			if (*bounds_err) {
				convert_index(old);
				return NULL;
			}
			next_idx = (unsigned long long)old->idx_to + 1ULL;
			if (ctype->bit_size >= 0 && old->ctype->bit_size >= 0) {
				unsigned long long elem_bits =
					array_element_offset(old->ctype->bit_size, 1);

				if (elem_bits ?
				    (next_idx <= (unsigned long long)ctype->bit_size / elem_bits &&
				     elem_bits * next_idx == (unsigned long long)ctype->bit_size) :
				    ctype->bit_size == 0) {
					convert_index(old);
					return NULL;
				}
			}
			if (next_idx > INT_MAX ||
			    base_offset > (unsigned long long)INT_MAX ||
			    (elem_bytes &&
			     next_idx + 1ULL >
			     ((unsigned long long)INT_MAX - base_offset) / elem_bytes)) {
				expression_error(e, "index out of bounds in initializer");
				*bounds_err = true;
				convert_index(old);
				return NULL;
			}
			n = (unsigned)next_idx;
			copy = e;
			*v = new = alloc_expression(e->pos, EXPR_INDEX);
		} else {
			n = old->idx_to;
			new = alloc_expression(e->pos, EXPR_INDEX);
		}

		new->idx_from = new->idx_to = n;
		new->idx_expression = copy;
		new->ctype = old->ctype;
		convert_index(old);
	} else if (old->type == EXPR_IDENTIFIER) {
		struct expression *copy;
		struct symbol *field;
		int offset = 0;

		copy = next_designators_rec(old->ident_expression,
					    old->ctype, e, v, bounds_err,
					    base_offset + (unsigned long long)old->offset);
		if (!copy) {
			if (*bounds_err) {
				convert_ident(old, ctype);
				return NULL;
			}
			field = old->field->next_subobject;
			if (!field) {
				convert_ident(old, ctype);
				return NULL;
			}
			copy = e;
			*v = new = alloc_expression(e->pos, EXPR_IDENTIFIER);
			/*
			 * We can't necessarily trust "field->offset",
			 * because the field might be in an anonymous
			 * union, and the field offset is then the offset
			 * within that union.
			 *
			 * The "old->offset - old->field->offset"
			 * would be the offset of such an anonymous
			 * union.
			 */
			offset = old->offset - old->field->offset;
		} else {
			field = old->field;
			new = alloc_expression(e->pos, EXPR_IDENTIFIER);
		}

		new->field = field;
		new->expr_ident = field->ident;
		new->ident_expression = copy;
		new->ctype = field;
		new->offset = field->offset + offset;
		convert_ident(old, ctype);
	}
	return new;
}

static struct expression *next_designators(struct expression *old,
			     struct symbol *ctype,
			     struct expression *e, struct expression **v,
			     bool *bounds_err, unsigned long long base_offset)
{
	*bounds_err = false;
	return next_designators_rec(old, ctype, e, v, bounds_err, base_offset);
}

static unsigned long long designator_chain_offset(struct expression *start,
						  struct expression *stop)
{
	unsigned long long off = 0;
	struct expression *cur = start;

	while (cur) {
		if (cur->type == EXPR_IDENTIFIER) {
			off += (unsigned long long)cur->offset;
			if (cur == stop)
				break;
			cur = cur->ident_expression;
		} else if (cur->type == EXPR_INDEX) {
			if (cur->ctype && cur->ctype->bit_size > 0)
				off += (unsigned long long)bits_to_bytes(cur->ctype->bit_size) *
				       (unsigned long long)cur->idx_to;
			if (cur == stop)
				break;
			cur = cur->idx_expression;
		} else {
			break;
		}
	}
	return off;
}

static int handle_initializer(struct expression **ep, int nested,
		int class, struct symbol *ctype, unsigned long mods,
		unsigned long long base_offset);

/*
 * deal with traversing subobjects [6.7.8(17,18,20)]
 */
static void handle_list_initializer(struct expression *expr,
		int class, struct symbol *ctype, unsigned long mods,
		unsigned long long base_offset)
{
	struct symbol *struct_sym = ctype->type == SYM_NODE ? ctype->ctype.base_type : ctype;
	struct expression *e, *last = NULL, *top = NULL, *next;
	struct symbol_list *descended = NULL;
	int jumped = 0;	// has the last designator multiple levels?

	if (expr->zero_init)
		free_ptr_list(&expr->expr_list);

	FOR_EACH_PTR(expr->expr_list, e) {
		struct expression **v;
		struct symbol *type;
		int lclass;

		free_ptr_list(&descended);
		if (e->type != EXPR_INDEX && e->type != EXPR_IDENTIFIER) {
			bool bounds_err = false;

			if (!top) {
				top = e;
				last = first_subobject(ctype, class, &top,
						       &bounds_err,
						       base_offset);
				if (!last && bounds_err)
					top = NULL;
			} else {
				last = next_designators(last, ctype, e, &top,
							&bounds_err,
							base_offset);
			}
			if (!last) {
				if (!bounds_err)
					excess(e, class & TYPE_PTR ? "array" :
								"struct or union");
				DELETE_CURRENT_PTR(e);
				continue;
			}
			if (Wdesignated_init && struct_sym->designated_init)
				warning(e->pos, "%s%.*s%spositional init of field in %s %s, declared with attribute designated_init",
					ctype->ident ? "in initializer for " : "",
					ctype->ident ? ctype->ident->len : 0,
					ctype->ident ? ctype->ident->name : "",
					ctype->ident ? ": " : "",
					get_type_name(struct_sym->type),
					show_ident(struct_sym->ident));
			if (jumped && Wpast_deep_designator) {
				warning(e->pos, "advancing past deep designator");
				jumped = 0;
			}
			REPLACE_CURRENT_PTR(e, last);
		} else {
			next = check_designators(e, ctype, base_offset);
			if (!next) {
				DELETE_CURRENT_PTR(e);
				continue;
			}
			top = next;
			/* deeper than one designator? */
			jumped = top != e;
			convert_designators(last, ctype);
			last = e;
		}

found:
		lclass = classify_type(top->ctype, &type);
		if (top->type == EXPR_INDEX)
			v = &top->idx_expression;
		else
			v = &top->ident_expression;

		mods |= ctype->ctype.modifiers & (MOD_STORAGE | MOD_TLS | MOD_CONSTEXPR);
		if (handle_initializer(v, 1, lclass, top->ctype, mods,
				       base_offset +
				       designator_chain_offset(last, top)))
			continue;

		if (!(lclass & TYPE_COMPOUND)) {
			warning(e->pos, "bogus scalar initializer");
			DELETE_CURRENT_PTR(e);
			continue;
		}

		/*
		 * Do not descend forever into a struct or union that
		 * (invalidly) contains itself through its first member.
		 */
		if (type == struct_sym ||
		    lookup_ptr_list_entry((struct ptr_list *)descended, type)) {
			warning(e->pos, "bogus initializer for self-containing %s",
				show_typename(type));
			DELETE_CURRENT_PTR(e);
			continue;
		}
		add_symbol(&descended, type);

		{
			bool bounds_err = false;

			next = first_subobject(type, lclass, v, &bounds_err,
					       base_offset +
					       designator_chain_offset(last, top));
			if (next) {
				warning(e->pos, "missing braces around initializer");
				top = next;
				goto found;
			}

			DELETE_CURRENT_PTR(e);
			if (!bounds_err)
				excess(e, lclass & TYPE_PTR ? "array" : "struct or union");
		}

	} END_FOR_EACH_PTR(e);
	free_ptr_list(&descended);

	convert_designators(last, ctype);
	expr->ctype = ctype;
}

static int is_string_literal(struct expression **v)
{
	struct expression *e = *v;
	while (e && e->type == EXPR_PREOP && e->op == '(')
		e = e->unop;
	if (!e || e->type != EXPR_STRING)
		return 0;
	if (e != *v && Wparen_string)
		warning(e->pos,
			"array initialized from parenthesized string constant");
	*v = e;
	return 1;
}

/*
 * We want a normal expression, possibly in one layer of braces.  Warn
 * if the latter happens inside a list (it's legal, but likely to be
 * an effect of screwup).  In case of anything not legal, we are definitely
 * having an effect of screwup, so just fail and let the caller warn.
 */
static struct expression *handle_scalar(struct expression *e, int nested,
					int class, struct symbol *ctype)
{
	struct expression *v = NULL, *p;
	int count = 0;

	/* normal case */
	if (e->type != EXPR_INITIALIZER)
		return e;

	FOR_EACH_PTR(e->expr_list, p) {
		if (!v)
			v = p;
		count++;
	} END_FOR_EACH_PTR(p);
	if (count == 0) {
		if (standard >= STANDARD_C23) {
			v = alloc_const_expression(e->pos, 0);
			if (class & TYPE_PTR)
				v->ctype = &null_ctype;
			else if (is_nullptr_type(ctype)) {
				v->ctype = &nullptr_ctype;
				v->flags = CEF_ADDR;
			}
			return v;
		}
		return NULL;
	}
	if (count != 1)
		return NULL;
	switch(v->type) {
	case EXPR_INITIALIZER:
	case EXPR_INDEX:
	case EXPR_IDENTIFIER:
		return NULL;
	default:
		break;
	}
	if (nested)
		warning(e->pos, "braces around scalar initializer");
	return v;
}

/*
 * deal with the cases that don't care about subobjects:
 * scalar <- assignment expression, possibly in braces [6.7.8(11)]
 * character array <- string literal, possibly in braces [6.7.8(14)]
 * struct or union <- assignment expression of compatible type [6.7.8(13)]
 * compound type <- initializer list in braces [6.7.8(16)]
 * The last one punts to handle_list_initializer() which, in turn will call
 * us for individual elements of the list.
 *
 * We do not handle 6.7.8(15) (wide char array <- wide string literal) for
 * the lack of support of wide char stuff in general.
 *
 * One note: we need to take care not to evaluate a string literal until
 * we know that we *will* handle it right here.  Otherwise we would screw
 * the cases like struct { struct {char s[10]; ...} ...} initialized with
 * { "string", ...} - we need to preserve that string literal recognizable
 * until we dig into the inner struct.
 */
static void normalize_constexpr_int128(const struct expression *expr, int sw,
				       bool is_signed, unsigned long long *hi,
				       long long *lo)
{
	if (sw > 64) {
		*lo = (long long)expr->value;
		*hi = (expr->value_neg && !expr->value_hi) ?
		      ~0ULL : expr->value_hi;
		if (sw < 128)
			*hi = (unsigned long long)bits_extend(
				(long long)*hi, sw - 64, is_signed);
	} else {
		*lo = sw > 0 ? bits_extend(expr->value, sw, is_signed) : 0;
		*hi = (is_signed && *lo < 0) ? ~0ULL : 0ULL;
	}
}

static bool is_bool_or_restricted_bool(struct symbol *type)
{
	return is_bool_underlying_type(type);
}

static void check_constexpr_scalar_init(struct expression *orig,
					struct symbol *target)
{
	struct symbol *ttype, *stype;
	int tclass = classify_type(target, &ttype);
	int sclass = classify_type(orig->ctype, &stype);
	struct expression tmp;

	if (!valid_type(target) || !valid_type(orig->ctype))
		return;

	if ((tclass & TYPE_PTR) || is_nullptr_type(ttype)) {
		if (!(orig->flags & (CEF_ACE | CEF_ADDR))) {
			sparse_error(orig->pos,
				     "non-constant initializer for constexpr object");
			return;
		}
		tmp = *orig;
		if (!is_null_pointer_constant(&tmp) &&
		    !(((sclass & TYPE_PTR) || is_nullptr_type(stype)) &&
		      is_zero_constant(&tmp)))
			sparse_error(orig->pos,
				     "constexpr pointer initializer is not null");
		return;
	}

	if (is_int(tclass)) {
		int sw, tw;
		bool s_unsigned, t_unsigned, s_neg;
		unsigned long long shi;
		long long slo;
		bool bad = false;

		if (!(orig->flags & (CEF_ACE | CEF_ADDR))) {
			sparse_error(orig->pos,
				     "non-constant initializer for constexpr object");
			return;
		}
		if (!(orig->flags & CEF_ICE) || !is_int(sclass)) {
			sparse_error(
				orig->pos,
				"constexpr integer initializer is not an integer constant expression");
			return;
		}
		tmp = *orig;
		expand_constexpr_initializer(&tmp);
		if (tmp.type != EXPR_VALUE) {
			sparse_error(orig->pos,
				     "non-constant initializer for constexpr object");
			return;
		}
		sw = effective_int_width(stype);
		s_unsigned = (stype->ctype.modifiers & MOD_UNSIGNED) != 0;
		normalize_constexpr_int128(&tmp, sw, !s_unsigned, &shi, &slo);
		s_neg = !s_unsigned && ((shi >> 63) != 0);
		if (is_bool_or_restricted_bool(ttype)) {
			unsigned long long ulo = (unsigned long long)slo;

			if (s_neg || shi != 0 || (ulo != 0 && ulo != 1))
				sparse_error(
					orig->pos,
					"constexpr initializer not representable in target type");
			return;
		}
		tw = effective_int_width(ttype);
		t_unsigned = (ttype->ctype.modifiers & MOD_UNSIGNED) != 0;
		if (s_neg) {
			if (t_unsigned || tw <= 0)
				bad = true;
			else if (tw <= 64)
				bad = shi != ~0ULL || slo >= 0 ||
				      (tw < 64 && slo < -(1LL << (tw - 1)));
			else if (tw < 128)
				bad = (long long)shi < -(1LL << (tw - 65));
		} else {
			unsigned long long ulo = (unsigned long long)slo;
			int max_bits = t_unsigned ? tw : (tw - 1);

			if (max_bits <= 0)
				bad = shi != 0 || ulo != 0;
			else if (max_bits < 64)
				bad = shi != 0 || (ulo >> max_bits) != 0;
			else if (max_bits == 64)
				bad = shi != 0;
			else if (max_bits < 128)
				bad = (shi >> (max_bits - 64)) != 0;
		}
		if (bad)
			sparse_error(
				orig->pos,
				"constexpr initializer not representable in target type");
		return;
	}

	if (tclass & TYPE_FLOAT) {
		if (!(orig->flags & CEF_ACE) || !(sclass & TYPE_NUM)) {
			sparse_error(orig->pos,
				     "non-constant initializer for constexpr object");
			return;
		}
		tmp = *orig;
		expand_constexpr_initializer(&tmp);
		if (sclass & TYPE_FLOAT) {
			if (tmp.type != EXPR_FVALUE) {
				sparse_error(
					orig->pos,
					"non-constant initializer for constexpr object");
				return;
			}
			if (tmp.fvalue_b128 || tmp.fvalue_dd) {
				bool ok = tmp.fvalue_dd ?
					ibm_dd_exact_in_float(
							tmp.fvalue_b128_hi,
							tmp.fvalue_b128_lo,
							ttype) :
					binary128_exact_in_float(
							tmp.fvalue_b128_hi,
							tmp.fvalue_b128_lo,
							ttype);
				if (!ok)
					sparse_error(
						orig->pos,
						"constexpr initializer not representable in target type");
			} else if (tmp.fvalue == tmp.fvalue) {
				long double fv = tmp.fvalue;
				bool ok = true;

				/*
				 * Dispatch on the target format rather than on
				 * its rank: _Float32x has the rank of float
				 * but is binary64, and IBM double-double / x87
				 * can share bit_size == 128 with _Float128.
				 */
				if (ttype->bit_size == 32) {
					ok = (long double)(float)fv == fv;
				} else if (ttype->bit_size == 64) {
					ok = (long double)(double)fv == fv;
				} else if (is_extended80_float_type(ttype) ||
					   is_binary128_float_type(ttype) ||
					   is_ibm_double_double_type(ttype)) {
					unsigned long long hi, lo;

					encode_binary128(fv, &hi, &lo);
					ok = binary128_exact_in_float(hi, lo,
								      ttype);
				}
				if (!ok)
					sparse_error(
						orig->pos,
						"constexpr initializer not representable in target type");
			}
		} else if (is_int(sclass)) {
			int sw = effective_int_width(stype);
			bool is_signed = is_signed_type(stype);
			unsigned long long ihi;
			long long ilo;

			if (tmp.type != EXPR_VALUE) {
				sparse_error(
					orig->pos,
					"non-constant initializer for constexpr object");
				return;
			}
			normalize_constexpr_int128(&tmp, sw, is_signed, &ihi,
						   &ilo);
			if (!int128_exact_in_float(ilo, ihi, is_signed, ttype))
				sparse_error(
					orig->pos,
					"constexpr initializer not representable in target type");
		}
	}
}

static int handle_initializer(struct expression **ep, int nested,
		int class, struct symbol *ctype, unsigned long mods,
		unsigned long long base_offset)
{
	struct expression *e = *ep, *p;
	struct symbol *type;

	if (!e)
		return 0;

	/* scalar */
	if (!(class & TYPE_COMPOUND)) {
		struct expression orig;

		e = handle_scalar(e, nested, class, ctype);
		if (!e)
			return 0;
		*ep = e;
		if (!evaluate_expression(e))
			return 1;
		degenerate(e);
		orig = *e;
		compatible_assignment_types(e, ctype, ep, "initializer");
		/*
		 * Initializers for static storage duration objects
		 * shall be constant expressions or a string literal [6.7.8(4)].
		 */
		mods |= ctype->ctype.modifiers;
		if (mods & MOD_CONSTEXPR) {
			check_constexpr_scalar_init(&orig, ctype);
		} else if ((mods & (MOD_TOPLEVEL | MOD_STATIC | MOD_TLS)) &&
			   valid_type(ctype->ctype.base_type) &&
			   !(e->flags & (CEF_ACE | CEF_ADDR))) {
			if (standard >= STANDARD_C23)
				sparse_error(e->pos, "non-constant initializer for static object");
			else if (Wconstexpr_not_const)
				warning(e->pos, "non-constant initializer for static object");
		}

		return 1;
	}

	/*
	 * sublist; either a string, or we dig in; the latter will deal with
	 * pathologies, so we don't need anything fancy here.
	 */
	if (e->type == EXPR_INITIALIZER) {
		if (is_string_type(ctype)) {
			struct expression *v = NULL;
			int count = 0;

			FOR_EACH_PTR(e->expr_list, p) {
				if (!v)
					v = p;
				count++;
			} END_FOR_EACH_PTR(p);
			if (count == 1 && is_string_literal(&v)) {
				*ep = e = v;
				goto String;
			}
		}
		handle_list_initializer(e, class, ctype, mods, base_offset);
		return 1;
	}

	/* string */
	if (is_string_literal(&e)) {
		/* either we are doing array of char, or we'll have to dig in */
		if (is_string_type(ctype)) {
			*ep = e;
			goto String;
		}
		return 0;
	}
	/* struct or union can be initialized by compatible */
	if (class != TYPE_COMPOUND)
		return 0;
	type = evaluate_expression(e);
	if (!type)
		return 0;
	mods |= ctype->ctype.modifiers;
	if (ctype->type == SYM_NODE)
		ctype = ctype->ctype.base_type;
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	if (ctype == type) {
		if ((mods & MOD_CONSTEXPR) && !(e->flags & (CEF_ACE | CEF_ADDR)))
			sparse_error(
				e->pos,
				"non-constant initializer for constexpr object");
		return 1;
	}
	return 0;

String:
	p = alloc_expression(e->pos, EXPR_STRING);
	*p = *e;
	type = evaluate_expression(p);
	if (ctype->bit_size != -1) {
		struct symbol *char_type = e->wide ? wchar_ctype : &char_ctype;
		unsigned int size_with_null = ctype->bit_size + char_type->bit_size;
		if (size_with_null < type->bit_size)
			warning(e->pos,
				"too long initializer-string for array of char");
		else if (Winit_cstring && size_with_null == type->bit_size) {
			warning(e->pos,
				"too long initializer-string for array of char(no space for nul char)");
		}
	}
	*ep = p;
	return 1;
}

static void freeze_symbol_initializer(struct symbol *ctype)
{
	unsigned int tu_gen = input_stream_tu_gen;

	if (tu_gen && !ctype->inline_clone &&
	    (ctype->ctype.modifiers &
	     (MOD_STATIC | MOD_TOPLEVEL | MOD_EXTERN | MOD_TLS)) &&
	    ctype->pos.stream < first_file_stream)
		tu_gen = 0;
	freeze_aggregate_layout(ctype, tu_gen);
}

static void freeze_expr_layout(struct expression *expr, struct symbol *ctype)
{
	unsigned int tu_gen = input_stream_tu_gen;

	if (tu_gen && !current_fn && expr &&
	    expr->pos.stream < first_file_stream)
		tu_gen = 0;
	freeze_aggregate_layout(ctype, tu_gen);
}

static void freeze_or_capture_expr_layout(struct expression *expr,
					  struct symbol *ctype)
{
	if (!unevaluated_expr_depth && !parse_uneval_depth)
		freeze_expr_layout(expr, ctype);
	else if (vla_freeze_capture_list &&
		 unevaluated_expr_depth == vla_freeze_capture_depth)
		add_symbol(vla_freeze_capture_list, ctype);
}

static void freeze_or_capture_symbol(struct symbol *ctype)
{
	if (!unevaluated_expr_depth)
		freeze_symbol_initializer(ctype);
	else if (vla_freeze_capture_list &&
		 unevaluated_expr_depth == vla_freeze_capture_depth)
		add_symbol(vla_freeze_capture_list, ctype);
}

static enum ast_walk_action refreeze_uneval_expr_cb(struct ast_walker *w,
						    struct expression *expr,
						    int depth)
{
	if (unevaluated_expr_depth &&
	    (!vla_freeze_capture_list ||
	     unevaluated_expr_depth != vla_freeze_capture_depth))
		return AST_WALK_SKIP;

	switch (expr->type) {
	case EXPR_SYMBOL: {
		struct symbol *s = expr->symbol;

		if (s && s->uneval_decl && s->evaluated && !s->ident &&
		    s->initializer) {
			examine_symbol_type(s);
			if (s->initializer->type == EXPR_INITIALIZER)
				freeze_or_capture_symbol(s);
			ast_walk_expr(w, s->initializer, depth + 1);
		}
		return AST_WALK_SKIP;
	}
	case EXPR_PREOP:
		if (expr->op == '*' && expr->ctype && !is_void_type(expr->ctype))
			freeze_or_capture_expr_layout(expr, expr->ctype);
		return AST_WALK_CONTINUE;
	case EXPR_CALL: {
		struct expression *arg;

		if (expr->fn && expr->fn->ctype && expr->fn->ctype->ident) {
			const char *name = expr->fn->ctype->ident->name;

			if (is_uneval_builtin_name(name))
				return AST_WALK_SKIP;
			if (is_object_size_builtin_name(name)) {
				struct expression *args[2];
				int n = 0;

				FOR_EACH_PTR(expr->args, arg) {
					if (n < 2)
						args[n] = arg;
					n++;
				} END_FOR_EACH_PTR(arg);
				if (n == 2) {
					ast_walk_expr(w, args[1], depth + 1);
					if (bos_arg1_is_uneval(args[1]) &&
					    !expr_has_call_or_stmt(args[0], 0))
						return AST_WALK_SKIP;
					ast_walk_expr(w, args[0], depth + 1);
					return AST_WALK_SKIP;
				}
			}
		}
		return AST_WALK_CONTINUE;
	}
	case EXPR_SIZEOF:
	case EXPR_ALIGNOF:
	case EXPR_PTRSIZEOF:
	case EXPR_OFFSETOF:
	case EXPR_GENERIC:
	case EXPR_HAS_ATTRIBUTE:
		return AST_WALK_SKIP;
	default:
		return AST_WALK_CONTINUE;
	}
}

static enum ast_walk_action refreeze_uneval_sym_cb(struct ast_walker *w,
						   struct symbol *s, int depth)
{
	if (s->uneval_decl && s->initializer) {
		if (s->evaluated && s->initializer->type == EXPR_INITIALIZER)
			freeze_or_capture_symbol(s);
		return AST_WALK_CONTINUE;
	}
	return AST_WALK_SKIP;
}

static enum ast_walk_action refreeze_uneval_stmt_cb(struct ast_walker *w,
						    struct statement *stmt,
						    int depth)
{
	switch (stmt->type) {
	case STMT_CASE:
		ast_walk_stmt(w, stmt->case_statement, depth + 1);
		return AST_WALK_SKIP;
	case STMT_GOTO:
	case STMT_CONTEXT:
	case STMT_RANGE:
	case STMT_ASM:
		return AST_WALK_SKIP;
	default:
		return AST_WALK_CONTINUE;
	}
}

static void refreeze_uneval_expr(struct expression *expr, int depth)
{
	struct ast_walker w = {
		.expr = refreeze_uneval_expr_cb,
		.stmt = refreeze_uneval_stmt_cb,
		.sym = refreeze_uneval_sym_cb,
		.flags = AST_WALK_SKIP_CTYPE,
		.max_depth = 64,
	};

	ast_walk_expr(&w, expr, depth);
}

struct probe_sym_pair {
	struct symbol *orig;
	struct symbol *copy;
};

#define PROBE_CLONE_MAX_DEPTH 1024

static inline unsigned int probe_ptr_hash(const void *p)
{
	unsigned long x = (unsigned long)p >> 3;

	x ^= x >> 16;
	x *= 0x45d9f3bU;
	x ^= x >> 16;
	return (unsigned int)x;
}

struct probe_visit {
	struct symbol **items;
	unsigned int *ht;
	unsigned int ht_mask;
	unsigned int nr;
	unsigned int cap;
	struct symbol *inline_buf[64];
	unsigned int inline_ht[128];
};

static void probe_visit_init(struct probe_visit *v)
{
	v->items = v->inline_buf;
	v->ht = NULL;
	v->ht_mask = 0;
	v->nr = 0;
	v->cap = ARRAY_SIZE(v->inline_buf);
}

static void probe_visit_free(struct probe_visit *v)
{
	if (v->ht != v->inline_ht)
		free(v->ht);
	if (v->items != v->inline_buf)
		free(v->items);
}

static void probe_visit_rehash(struct probe_visit *v, unsigned int *ht,
			       unsigned int new_size)
{
	unsigned int mask = new_size - 1;
	unsigned int i;

	for (i = 0; i < v->nr; i++) {
		unsigned int slot = probe_ptr_hash(v->items[i]) & mask;

		while (ht[slot])
			slot = (slot + 1) & mask;
		ht[slot] = i + 1;
	}
	if (v->ht != v->inline_ht)
		free(v->ht);
	v->ht = ht;
	v->ht_mask = mask;
}

static bool probe_visit_contains(const struct probe_visit *v,
				 const struct symbol *sym)
{
	unsigned int i;

	if (v->ht) {
		unsigned int slot = probe_ptr_hash(sym) & v->ht_mask;

		while (v->ht[slot]) {
			if (v->items[v->ht[slot] - 1] == sym)
				return true;
			slot = (slot + 1) & v->ht_mask;
		}
		return false;
	}
	for (i = 0; i < v->nr; i++) {
		if (v->items[i] == sym)
			return true;
	}
	return false;
}

static bool probe_visit_add(struct probe_visit *v, struct symbol *sym)
{
	unsigned int slot = 0;

	if (v->ht) {
		unsigned int h = probe_ptr_hash(sym);

		slot = h & v->ht_mask;
		while (v->ht[slot]) {
			if (v->items[v->ht[slot] - 1] == sym)
				return false;
			slot = (slot + 1) & v->ht_mask;
		}
	} else {
		unsigned int i;

		for (i = 0; i < v->nr; i++) {
			if (v->items[i] == sym)
				return false;
		}
	}
	if (v->nr == v->cap) {
		unsigned int new_cap = v->cap * 2;
		struct symbol **buf;

		if (new_cap <= v->cap || new_cap > SIZE_MAX / sizeof(*buf))
			die("out of memory");
		buf = malloc(new_cap * sizeof(*buf));
		if (!buf)
			die("out of memory");
		memcpy(buf, v->items, v->nr * sizeof(*buf));
		if (v->items != v->inline_buf)
			free(v->items);
		v->items = buf;
		v->cap = new_cap;
	}
	v->items[v->nr] = sym;
	if (v->ht) {
		if (v->nr + 1 > (v->ht_mask + 1) / 2) {
			unsigned int new_size = (v->ht_mask + 1) * 2;
			unsigned int *ht;

			if (new_size <= v->ht_mask + 1 ||
			    new_size > SIZE_MAX / sizeof(*ht))
				die("out of memory");
			ht = xcalloc(new_size, sizeof(*ht));

			v->nr++;
			probe_visit_rehash(v, ht, new_size);
			return true;
		}
		v->ht[slot] = v->nr + 1;
	} else if (v->nr >= 8) {
		memset(v->inline_ht, 0, sizeof(v->inline_ht));
		v->nr++;
		probe_visit_rehash(v, v->inline_ht, ARRAY_SIZE(v->inline_ht));
		return true;
	}
	v->nr++;
	return true;
}

struct probe_sym_map {
	struct probe_sym_pair *items;
	unsigned int *orig_ht;
	unsigned int *copy_ht;
	unsigned int ht_mask;
	unsigned int nr;
	unsigned int cap;
	bool failed;
	bool clone_outer_locals;
	bool clone_named_restrict;
	bool replay_only;
	bool filter_members;
	struct ident *member_idents[64];
	unsigned int nr_member_idents;
	struct probe_sym_pair inline_buf[16];
	unsigned int label_gen;
	unsigned int unexam_clean_stamp;
	unsigned int unexam_dirty_stamp;
	struct probe_visit no_clone_top;
	struct probe_visit no_clone_rec;
};

static unsigned int probe_unexam_gen_next;

static void probe_sym_map_init(struct probe_sym_map *map,
			       bool clone_outer_locals,
			       bool clone_named_restrict,
			       bool replay_only)
{
	map->items = map->inline_buf;
	map->orig_ht = NULL;
	map->copy_ht = NULL;
	map->ht_mask = 0;
	map->nr = 0;
	map->cap = ARRAY_SIZE(map->inline_buf);
	map->failed = false;
	map->clone_outer_locals = clone_outer_locals;
	map->clone_named_restrict = clone_named_restrict;
	map->replay_only = replay_only;
	map->filter_members = clone_outer_locals && clone_named_restrict;
	map->nr_member_idents = 0;
	map->label_gen = sym_next_label_gen();
	if (!(++probe_unexam_gen_next & 0x7fffffffu))
		die("probe unexamined generation counter exhausted");
	map->unexam_clean_stamp = (probe_unexam_gen_next & 0x7fffffffu) << 1;
	map->unexam_dirty_stamp = map->unexam_clean_stamp | 1u;
	probe_visit_init(&map->no_clone_top);
	probe_visit_init(&map->no_clone_rec);
}

static void probe_sym_map_free(struct probe_sym_map *map)
{
	probe_visit_free(&map->no_clone_rec);
	probe_visit_free(&map->no_clone_top);
	free(map->orig_ht);
	free(map->copy_ht);
	if (map->items != map->inline_buf)
		free(map->items);
}

static void probe_sym_map_rehash(struct probe_sym_map *map,
				 unsigned int new_size)
{
	unsigned int *oht = xcalloc(new_size, sizeof(*oht));
	unsigned int *cht = xcalloc(new_size, sizeof(*cht));
	unsigned int mask = new_size - 1;
	unsigned int i;

	for (i = 0; i < map->nr; i++) {
		unsigned int s = probe_ptr_hash(map->items[i].orig) & mask;

		while (oht[s])
			s = (s + 1) & mask;
		oht[s] = i + 1;

		s = probe_ptr_hash(map->items[i].copy) & mask;
		while (cht[s])
			s = (s + 1) & mask;
		cht[s] = i + 1;
	}
	free(map->orig_ht);
	free(map->copy_ht);
	map->orig_ht = oht;
	map->copy_ht = cht;
	map->ht_mask = mask;
}

static struct symbol *probe_sym_map_find(const struct probe_sym_map *map,
					 const struct symbol *orig)
{
	unsigned int i;

	if (map->orig_ht) {
		unsigned int s = probe_ptr_hash(orig) & map->ht_mask;

		while (map->orig_ht[s]) {
			if (map->items[map->orig_ht[s] - 1].orig == orig)
				return map->items[map->orig_ht[s] - 1].copy;
			s = (s + 1) & map->ht_mask;
		}
		return NULL;
	}
	for (i = 0; i < map->nr; i++) {
		if (map->items[i].orig == orig)
			return map->items[i].copy;
	}
	return NULL;
}

static struct symbol *probe_sym_map_find_orig(const struct probe_sym_map *map,
					      const struct symbol *copy)
{
	unsigned int i;

	if (map->copy_ht) {
		unsigned int s = probe_ptr_hash(copy) & map->ht_mask;

		while (map->copy_ht[s]) {
			if (map->items[map->copy_ht[s] - 1].copy == copy)
				return map->items[map->copy_ht[s] - 1].orig;
			s = (s + 1) & map->ht_mask;
		}
		return NULL;
	}
	for (i = 0; i < map->nr; i++) {
		if (map->items[i].copy == copy)
			return map->items[i].orig;
	}
	return NULL;
}

static void probe_sym_map_add(struct probe_sym_map *map,
			      struct symbol *orig, struct symbol *copy)
{
	if (map->nr == map->cap) {
		unsigned int new_cap = map->cap * 2;
		struct probe_sym_pair *buf = xcalloc(new_cap, sizeof(*buf));

		memcpy(buf, map->items, map->nr * sizeof(*buf));
		if (map->items != map->inline_buf)
			free(map->items);
		map->items = buf;
		map->cap = new_cap;
	}
	map->items[map->nr].orig = orig;
	map->items[map->nr].copy = copy;
	if (map->orig_ht) {
		unsigned int s;

		if ((map->nr + 1) * 2 > map->ht_mask + 1) {
			map->nr++;
			probe_sym_map_rehash(map, (map->ht_mask + 1) * 2);
			return;
		}
		s = probe_ptr_hash(orig) & map->ht_mask;
		while (map->orig_ht[s])
			s = (s + 1) & map->ht_mask;
		map->orig_ht[s] = map->nr + 1;

		s = probe_ptr_hash(copy) & map->ht_mask;
		while (map->copy_ht[s])
			s = (s + 1) & map->ht_mask;
		map->copy_ht[s] = map->nr + 1;
	} else if (map->nr >= 32) {
		map->nr++;
		probe_sym_map_rehash(map, 128);
		return;
	}
	map->nr++;
}

static struct expression *clone_probe_expr_rec(struct probe_sym_map *map,
					       struct expression *expr,
					       int depth);
static struct statement *clone_probe_stmt_rec(struct probe_sym_map *map,
					      struct statement *stmt,
					      int depth);

static struct symbol *probe_clone_type_ctx(struct probe_sym_map *map,
					   struct symbol *orig, int depth,
					   bool in_record);
static struct symbol *probe_clone_sym_ctx(struct probe_sym_map *map,
					  struct symbol *orig, int depth,
					  bool in_record, bool allow_filter);

static struct symbol *probe_clone_type(struct probe_sym_map *map,
				       struct symbol *orig, int depth)
{
	return probe_clone_type_ctx(map, orig, depth, false);
}

static struct symbol *probe_clone_sym(struct probe_sym_map *map,
				      struct symbol *orig, int depth)
{
	return probe_clone_sym_ctx(map, orig, depth, false, false);
}

static bool can_cache_probe_clean(const struct symbol *sym)
{
	switch (sym->type) {
	case SYM_STRUCT:
	case SYM_UNION:
	case SYM_ENUM:
		return sym->defined;
	case SYM_NODE:
	case SYM_PTR:
	case SYM_ARRAY:
	case SYM_BITFIELD:
	case SYM_RESTRICT:
	case SYM_FOULED:
	case SYM_FN:
		return true;
	default:
		return false;
	}
}

static void probe_add_member_ident(struct probe_sym_map *map,
				   struct ident *ident)
{
	unsigned int i;

	if (!map || !map->filter_members || !ident)
		return;
	for (i = 0; i < map->nr_member_idents; i++) {
		if (map->member_idents[i] == ident)
			return;
	}
	if (map->nr_member_idents >= ARRAY_SIZE(map->member_idents)) {
		map->filter_members = false;
		return;
	}
	map->member_idents[map->nr_member_idents++] = ident;
}

static bool probe_has_member_ident(const struct probe_sym_map *map,
				   const struct ident *ident)
{
	unsigned int i;

	if (!map || !map->filter_members || !ident)
		return true;
	for (i = 0; i < map->nr_member_idents; i++) {
		if (map->member_idents[i] == ident)
			return true;
	}
	return false;
}

static bool sym_type_has_ptr(struct symbol *sym)
{
	bool saw_ptr = false;
	int depth = 0;

	while (sym && depth++ < 64) {
		if (sym->type == SYM_PTR) {
			if (has_deferred_typeof_restrict(sym->ctype.base_type, 0))
				return false;
			saw_ptr = true;
			sym = sym->ctype.base_type;
			continue;
		}
		if (sym->type == SYM_ARRAY) {
			if (!sym->examined || sym->needs_reexam ||
			    sym->array_size_vla || !sym->array_size ||
			    sym->array_size->type != EXPR_VALUE)
				return false;
			sym = sym->ctype.base_type;
			continue;
		}
		if (sym->type == SYM_NODE) {
			sym = sym->ctype.base_type;
			continue;
		}
		if (!saw_ptr)
			return false;
		return (sym->type == SYM_STRUCT || sym->type == SYM_UNION ||
			sym->type == SYM_FN || sym->type == SYM_ENUM) &&
		       (!sym->scope || toplevel(sym->scope));
	}
	return false;
}

struct ptr_unexam_ctx {
	struct probe_sym_map *map;
	struct probe_visit *vis;
};

static enum ast_walk_action ptr_unexam_type_cb(struct ast_walker *w,
					       struct symbol *tgt, int depth)
{
	struct ptr_unexam_ctx *ctx = w->data;
	struct symbol *m;

	if (tgt->probe_clean_tag_gen == tag_def_gen && !sym_will_reexamine(tgt))
		return AST_WALK_SKIP;
	if (tgt == &autotype_ctype)
		return AST_WALK_STOP;
	if (ctx->map && tgt->probe_unexam_gen == ctx->map->unexam_clean_stamp)
		return AST_WALK_SKIP;
	if (!probe_visit_add(ctx->vis, tgt))
		return AST_WALK_SKIP;
	switch (tgt->type) {
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		return AST_WALK_STOP;
	case SYM_ARRAY:
		if (tgt->array_size_vla ||
		    ((tgt->needs_reexam || tgt->array_size) &&
		     sym_will_reexamine(tgt)))
			return AST_WALK_STOP;
		/* fall through */
	case SYM_NODE:
	case SYM_PTR:
	case SYM_BITFIELD:
	case SYM_FN:
		return (tgt->needs_reexam && sym_will_reexamine(tgt)) ?
			AST_WALK_STOP : AST_WALK_CONTINUE;
	case SYM_RESTRICT:
	case SYM_FOULED:
	case SYM_ENUM:
		return sym_will_reexamine(tgt) ?
			AST_WALK_STOP : AST_WALK_CONTINUE;
	case SYM_STRUCT:
	case SYM_UNION:
		if (sym_will_reexamine(tgt))
			return AST_WALK_STOP;
		FOR_EACH_PTR(tgt->symbol_list, m) {
			if (!tgt->transparent_union && m->ident &&
			    !probe_has_member_ident(ctx->map, m->ident) &&
			    sym_type_has_ptr(m))
				continue;
			if (ast_walk_type(w, m, depth + 1) == AST_WALK_STOP)
				return AST_WALK_STOP;
		} END_FOR_EACH_PTR(m);
		return AST_WALK_SKIP;
	default:
		return AST_WALK_CONTINUE;
	}
}

static bool ptr_target_has_unexamined_rec(struct probe_sym_map *map,
					  struct symbol *tgt,
					  struct probe_visit *vis)
{
	struct ptr_unexam_ctx ctx = { .map = map, .vis = vis };
	struct ast_walker w = {
		.type = ptr_unexam_type_cb,
		.flags = AST_WALK_DECAYED_ARRAY,
		.data = &ctx,
	};

	return ast_walk_type(&w, tgt, 0) == AST_WALK_STOP;
}

/*
 * Classify @sym for unfiltered reachability:
 *  -1 = clean leaf (verified clean or has no outgoing type edges)
 *   1 = dirty (directly unexamined/reexam/typeof/autotype or cached dirty)
 *   0 = unclassified (needs DFS exploration)
 */
static int unexam_classify(struct probe_sym_map *map, struct symbol *sym)
{
	if (!sym)
		return -1;
	if (sym->probe_clean_tag_gen == tag_def_gen && !sym_will_reexamine(sym))
		return -1;
	if (sym == &autotype_ctype)
		return 1;
	if (map) {
		if (sym->probe_unexam_gen == map->unexam_clean_stamp)
			return -1;
		if (sym->probe_unexam_gen == map->unexam_dirty_stamp)
			return 1;
	}
	switch (sym->type) {
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		return 1;
	case SYM_ARRAY:
		return (sym->array_size_vla ||
			((sym->needs_reexam || sym->array_size) &&
			 sym_will_reexamine(sym))) ? 1 : 0;
	case SYM_NODE:
	case SYM_PTR:
	case SYM_BITFIELD:
	case SYM_FN:
		return (sym->needs_reexam && sym_will_reexamine(sym)) ? 1 : 0;
	case SYM_RESTRICT:
	case SYM_FOULED:
	case SYM_ENUM:
	case SYM_STRUCT:
	case SYM_UNION:
		return sym_will_reexamine(sym) ? 1 : 0;
	default:
		return -1;
	}
}

struct unexam_node {
	struct symbol *sym;
	unsigned int disc;
	unsigned int low;
	bool on_stack;
};

struct unexam_frame {
	unsigned int id;
	unsigned int stage;
	struct ptr_list *head;
	struct ptr_list *cur;
	int idx;
};

struct unexam_tarjan {
	struct unexam_node *nodes;
	unsigned int nodes_nr;
	unsigned int nodes_cap;
	unsigned int *ht;
	unsigned int ht_mask;
	unsigned int *stack;
	unsigned int stack_nr;
	unsigned int stack_cap;
	struct unexam_frame *frames;
	unsigned int frames_nr;
	unsigned int frames_cap;
	struct unexam_node inline_nodes[64];
	unsigned int inline_ht[128];
	unsigned int inline_stack[64];
	struct unexam_frame inline_frames[64];
};

static void unexam_tarjan_init(struct unexam_tarjan *t)
{
	t->nodes = t->inline_nodes;
	t->nodes_nr = 0;
	t->nodes_cap = ARRAY_SIZE(t->inline_nodes);
	t->ht = t->inline_ht;
	t->ht_mask = ARRAY_SIZE(t->inline_ht) - 1;
	memset(t->inline_ht, 0, sizeof(t->inline_ht));
	t->stack = t->inline_stack;
	t->stack_nr = 0;
	t->stack_cap = ARRAY_SIZE(t->inline_stack);
	t->frames = t->inline_frames;
	t->frames_nr = 0;
	t->frames_cap = ARRAY_SIZE(t->inline_frames);
}

static void unexam_tarjan_free(struct unexam_tarjan *t)
{
	if (t->nodes != t->inline_nodes)
		free(t->nodes);
	if (t->ht != t->inline_ht)
		free(t->ht);
	if (t->stack != t->inline_stack)
		free(t->stack);
	if (t->frames != t->inline_frames)
		free(t->frames);
}

static void unexam_tarjan_rehash(struct unexam_tarjan *t, unsigned int new_size)
{
	unsigned int *ht = xcalloc(new_size, sizeof(*ht));
	unsigned int mask = new_size - 1;
	unsigned int i;

	for (i = 0; i < t->nodes_nr; i++) {
		unsigned int slot = probe_ptr_hash(t->nodes[i].sym) & mask;

		while (ht[slot])
			slot = (slot + 1) & mask;
		ht[slot] = i + 1;
	}
	if (t->ht != t->inline_ht)
		free(t->ht);
	t->ht = ht;
	t->ht_mask = mask;
}

static unsigned int unexam_tarjan_push(struct unexam_tarjan *t,
				       struct symbol *sym, bool *is_new)
{
	unsigned int slot = probe_ptr_hash(sym) & t->ht_mask;
	unsigned int id;

	while (t->ht[slot]) {
		id = t->ht[slot] - 1;
		if (t->nodes[id].sym == sym) {
			*is_new = false;
			return id;
		}
		slot = (slot + 1) & t->ht_mask;
	}
	if (t->nodes_nr == t->nodes_cap) {
		unsigned int new_cap = t->nodes_cap * 2;
		struct unexam_node *buf;

		if (new_cap <= t->nodes_cap || new_cap > SIZE_MAX / sizeof(*buf))
			die("out of memory");
		buf = xcalloc(new_cap, sizeof(*buf));

		memcpy(buf, t->nodes, t->nodes_nr * sizeof(*buf));
		if (t->nodes != t->inline_nodes)
			free(t->nodes);
		t->nodes = buf;
		t->nodes_cap = new_cap;
	}
	id = t->nodes_nr++;
	t->nodes[id] = (struct unexam_node){
		.sym = sym,
		.disc = id + 1,
		.low = id + 1,
		.on_stack = true,
	};
	if (t->nodes_nr > (t->ht_mask + 1) / 2) {
		unsigned int new_size = (t->ht_mask + 1) * 2;

		if (new_size <= t->ht_mask + 1 ||
		    new_size > SIZE_MAX / sizeof(*t->ht))
			die("out of memory");
		unexam_tarjan_rehash(t, new_size);
	} else {
		t->ht[slot] = id + 1;
	}
	if (t->stack_nr == t->stack_cap) {
		unsigned int new_cap = t->stack_cap * 2;
		unsigned int *buf;

		if (new_cap <= t->stack_cap || new_cap > SIZE_MAX / sizeof(*buf))
			die("out of memory");
		buf = xcalloc(new_cap, sizeof(*buf));

		memcpy(buf, t->stack, t->stack_nr * sizeof(*buf));
		if (t->stack != t->inline_stack)
			free(t->stack);
		t->stack = buf;
		t->stack_cap = new_cap;
	}
	t->stack[t->stack_nr++] = id;
	if (t->frames_nr == t->frames_cap) {
		unsigned int new_cap = t->frames_cap * 2;
		struct unexam_frame *buf;

		if (new_cap <= t->frames_cap || new_cap > SIZE_MAX / sizeof(*buf))
			die("out of memory");
		buf = xcalloc(new_cap, sizeof(*buf));

		memcpy(buf, t->frames, t->frames_nr * sizeof(*buf));
		if (t->frames != t->inline_frames)
			free(t->frames);
		t->frames = buf;
		t->frames_cap = new_cap;
	}
	t->frames[t->frames_nr++] = (struct unexam_frame){
		.id = id,
		.stage = 0,
	};
	*is_new = true;
	return id;
}

static struct symbol *unexam_next_list_sym(struct unexam_frame *f)
{
	struct ptr_list *list = f->cur;

	while (list) {
		while (f->idx < list->nr) {
			struct symbol *m = list->list[f->idx++];

			if (m)
				return m;
		}
		list = list->next;
		if (list == f->head) {
			f->head = NULL;
			f->cur = NULL;
			return NULL;
		}
		f->cur = list;
		f->idx = 0;
	}
	return NULL;
}

/*
 * Iterative Tarjan SCC reachability over the unfiltered AST_WALK_DECAYED_ARRAY
 * type graph. Every closed SCC without a dirty edge is permanently clean for
 * the current tag_def_gen (or cached via @map->unexam_clean_stamp); on
 * hitting any dirty node, every node on the Tarjan stack can reach it and is
 * stamped with @map->unexam_dirty_stamp.
 */
static bool ptr_target_has_unexamined_unfiltered(struct probe_sym_map *map,
						 struct symbol *tgt)
{
	struct unexam_tarjan t;
	bool is_new, dirty = false;
	int cls;

	cls = unexam_classify(map, tgt);
	if (cls != 0)
		return cls > 0;

	unexam_tarjan_init(&t);
	unexam_tarjan_push(&t, tgt, &is_new);

	while (t.frames_nr) {
		struct unexam_frame *f = &t.frames[t.frames_nr - 1];
		unsigned int uid = f->id;
		struct symbol *sym = t.nodes[uid].sym;
		struct symbol *child = NULL;

		if (f->stage == 0) {
			f->stage = 1;
			switch (sym->type) {
			case SYM_NODE:
				child = sym->ctype.base_type;
				break;
			case SYM_PTR:
			case SYM_BITFIELD:
			case SYM_RESTRICT:
			case SYM_FOULED:
			case SYM_ENUM:
			case SYM_ARRAY:
				f->stage = 2;
				child = sym->ctype.base_type;
				break;
			case SYM_FN:
				f->head = f->cur = (struct ptr_list *)sym->arguments;
				f->idx = 0;
				child = sym->ctype.base_type;
				break;
			case SYM_STRUCT:
			case SYM_UNION:
				f->head = f->cur = (struct ptr_list *)sym->symbol_list;
				f->idx = 0;
				break;
			default:
				f->stage = 2;
				break;
			}
		} else if (f->stage == 1) {
			if (sym->type == SYM_NODE) {
				f->stage = 2;
				child = sym_extra_get(sym, decayed_array);
			} else {
				child = unexam_next_list_sym(f);
				if (!f->head)
					f->stage = 2;
			}
		} else {
			if (t.nodes[uid].low == t.nodes[uid].disc) {
				unsigned int wid;

				do {
					struct symbol *ws;

					wid = t.stack[--t.stack_nr];
					t.nodes[wid].on_stack = false;
					ws = t.nodes[wid].sym;
					if (can_cache_probe_clean(ws))
						ws->probe_clean_tag_gen = tag_def_gen;
					else if (map)
						ws->probe_unexam_gen = map->unexam_clean_stamp;
				} while (wid != uid);
			}
			t.frames_nr--;
			if (t.frames_nr) {
				unsigned int pid = t.frames[t.frames_nr - 1].id;

				if (t.nodes[uid].low < t.nodes[pid].low)
					t.nodes[pid].low = t.nodes[uid].low;
			}
			continue;
		}

		if (!child)
			continue;
		cls = unexam_classify(map, child);
		if (cls < 0)
			continue;
		if (cls > 0) {
			if (map) {
				unsigned int i;

				for (i = 0; i < t.stack_nr; i++)
					t.nodes[t.stack[i]].sym->probe_unexam_gen =
						map->unexam_dirty_stamp;
			}
			dirty = true;
			break;
		}
		{
			unsigned int cid = unexam_tarjan_push(&t, child, &is_new);

			if (!is_new && t.nodes[cid].on_stack &&
			    t.nodes[cid].disc < t.nodes[uid].low)
				t.nodes[uid].low = t.nodes[cid].disc;
		}
	}

	unexam_tarjan_free(&t);
	return dirty;
}

static bool ptr_target_has_unexamined(struct probe_sym_map *map,
				      struct symbol *tgt)
{
	struct probe_visit vis;
	bool res;

	if (!tgt)
		return false;
	if (!map || !map->filter_members)
		return ptr_target_has_unexamined_unfiltered(map, tgt);
	if (tgt->probe_clean_tag_gen == tag_def_gen && !sym_will_reexamine(tgt))
		return false;
	if (tgt->probe_unexam_gen == map->unexam_clean_stamp)
		return false;
	probe_visit_init(&vis);
	res = ptr_target_has_unexamined_rec(map, tgt, &vis);
	probe_visit_free(&vis);
	return res;
}

static bool ptr_target_is_toplevel_record(struct probe_sym_map *map,
					  struct symbol *sym)
{
	while (sym && sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	if (!sym)
		return true;
	if (sym->type == SYM_STRUCT || sym->type == SYM_UNION)
		return !ptr_target_has_unexamined(map, sym) &&
		       (!sym->scope || toplevel(sym->scope));
	return false;
}

static bool probe_stack_contains(struct symbol *const *stack,
				 unsigned int stack_nr,
				 const struct symbol *sym)
{
	unsigned int i;

	for (i = 0; i < stack_nr; i++) {
		if (stack[i] == sym)
			return true;
	}
	return false;
}

static bool type_needs_probe_clone_rec(struct probe_sym_map *map,
				       struct symbol *sym,
				       struct probe_visit *vis,
				       struct symbol **stack,
				       unsigned int stack_nr,
				       int depth, bool in_record,
				       bool clone_restrict,
				       bool clone_tags,
				       bool follow_ptr)
{
	struct symbol *m;

	if (!sym || depth > 64)
		return false;
	switch (sym->type) {
	case SYM_ARRAY:
		if (in_record)
			return sym_will_reexamine(sym) || !sym->array_size ||
			       sym->array_size->type != EXPR_VALUE ||
			       type_needs_probe_clone_rec(map,
							  sym->ctype.base_type,
							  vis, stack, stack_nr,
							  depth + 1, true,
							  clone_restrict,
							  clone_tags,
							  follow_ptr);
		return (sym->array_size != NULL &&
			(sym_will_reexamine(sym) || sym->bit_size < 0)) ||
		       type_needs_probe_clone_rec(map, sym->ctype.base_type,
						  vis, stack, stack_nr,
						  depth + 1, false,
						  clone_restrict, clone_tags,
						  follow_ptr);
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		return true;
	case SYM_RESTRICT:
	case SYM_FOULED:
		if (clone_restrict && sym_will_reexamine(sym))
			return true;
		if (sym->ident)
			return false;
		/* fall through */
	case SYM_NODE:
		return type_needs_probe_clone_rec(map, sym->ctype.base_type,
						  vis, stack, stack_nr,
						  depth + 1,
						  in_record, clone_restrict,
						  clone_tags, follow_ptr);
	case SYM_PTR: {
		if (clone_tags && clone_restrict &&
		    ptr_target_has_unexamined(map, sym->ctype.base_type))
			return true;
		if (!follow_ptr ||
		    (in_record &&
		     ptr_target_is_toplevel_record(map, sym->ctype.base_type)))
			return false;
		return type_needs_probe_clone_rec(map, sym->ctype.base_type,
						  vis, stack, stack_nr,
						  depth + 1, false,
						  clone_restrict, clone_tags,
						  true);
	}
	case SYM_BITFIELD:
		if (in_record)
			return true;
		return type_needs_probe_clone_rec(map, sym->ctype.base_type,
						  vis, stack, stack_nr,
						  depth + 1,
						  in_record, clone_restrict,
						  clone_tags, follow_ptr);
	case SYM_FN:
		if (in_record)
			return true;
		if (!follow_ptr)
			return false;
		if (probe_stack_contains(stack, stack_nr, sym))
			return false;
		if (!probe_visit_add(vis, sym))
			return false;
		stack[stack_nr++] = sym;
		if (type_needs_probe_clone_rec(map, sym->ctype.base_type,
					       vis, stack, stack_nr, depth + 1,
					       in_record, clone_restrict,
					       clone_tags, true))
			return true;
		FOR_EACH_PTR(sym->arguments, m) {
			if (type_needs_probe_clone_rec(map, m, vis, stack,
						       stack_nr, depth + 1,
						       in_record,
						       clone_restrict,
						       clone_tags, true))
				return true;
		} END_FOR_EACH_PTR(m);
		return false;
	case SYM_STRUCT:
	case SYM_UNION:
		if (!clone_tags)
			return false;
		if (probe_stack_contains(stack, stack_nr, sym))
			return in_record;
		if ((in_record || stack_nr > 0) && !sym->defined)
			return true;
		if (!probe_visit_add(vis, sym))
			return false;
		if (sym_will_reexamine(sym)) {
			if (clone_restrict)
				return true;
			stack[stack_nr++] = sym;
			FOR_EACH_PTR(sym->symbol_list, m) {
				if (!sym->transparent_union && m->ident &&
				    !probe_has_member_ident(map, m->ident) &&
				    sym_type_has_ptr(m))
					continue;
				if (type_needs_probe_clone_rec(map, m, vis,
							       stack, stack_nr,
							       depth + 1,
							       in_record,
							       clone_restrict,
							       clone_tags,
							       follow_ptr))
					return true;
			} END_FOR_EACH_PTR(m);
			return false;
		}
		if (!clone_restrict)
			return false;
		stack[stack_nr++] = sym;
		FOR_EACH_PTR(sym->symbol_list, m) {
			if (!sym->transparent_union && m->ident &&
			    !probe_has_member_ident(map, m->ident) &&
			    sym_type_has_ptr(m))
				continue;
			if (type_needs_probe_clone_rec(map, m, vis, stack,
						       stack_nr, depth + 1,
						       false, clone_restrict,
						       clone_tags, false))
				return true;
		} END_FOR_EACH_PTR(m);
		return false;
	case SYM_ENUM:
		return clone_tags && clone_restrict && sym_will_reexamine(sym);
	case SYM_BASETYPE:
		return (in_record || stack_nr > 0) && sym == &autotype_ctype;
	default:
		return false;
	}
}

static bool type_needs_probe_clone_ctx(struct probe_sym_map *map,
				       struct symbol *sym, int depth,
				       bool in_record, bool clone_restrict,
				       bool clone_tags)
{
	struct probe_visit vis;
	struct symbol *stack[65];
	bool res;

	probe_visit_init(&vis);
	res = type_needs_probe_clone_rec(map, sym, &vis, stack, 0, depth,
					 in_record, clone_restrict,
					 clone_tags, true);
	probe_visit_free(&vis);
	return res;
}

static bool type_needs_probe_clone(struct symbol *sym, int depth)
{
	return type_needs_probe_clone_ctx(NULL, sym, depth, false, false, true);
}

static bool map_type_needs_probe_clone(struct probe_sym_map *map,
				       struct symbol *sym, bool in_record)
{
	struct probe_visit *nc = in_record ? &map->no_clone_rec :
					     &map->no_clone_top;

	if (!sym)
		return false;
	if (probe_visit_contains(nc, sym))
		return false;
	if (!type_needs_probe_clone_ctx(map, sym, 0, in_record,
					map->clone_named_restrict,
					!map->replay_only)) {
		probe_visit_add(nc, sym);
		return false;
	}
	return true;
}

static struct symbol *probe_clone_type_ctx(struct probe_sym_map *map,
					   struct symbol *orig, int depth,
					   bool in_record)
{
	struct symbol *copy, *m;

	if (!orig || !map_type_needs_probe_clone(map, orig, in_record))
		return orig;
	if (in_record && orig->type == SYM_PTR &&
	    ptr_target_is_toplevel_record(map, orig->ctype.base_type))
		return orig;
	if (orig->type == SYM_ARRAY && !in_record && !map->clone_outer_locals &&
	    !suppress_warnings && !suppress_errors && !orig->array_size_vla)
		return orig;
	if (map->failed)
		return NULL;
	if (depth > PROBE_CLONE_MAX_DEPTH) {
		map->failed = true;
		return NULL;
	}
	copy = probe_sym_map_find(map, orig);
	if (copy)
		return copy;
	copy = alloc_symbol(orig->pos, orig->type);
	sym_copy(copy, orig);
	clear_suppressed_type_warnings(copy);
	copy->examined = 0;
	copy->evaluated = 0;
	copy->init_expanded = 0;
	copy->init_has_wide_cast = 0;
	sym_extra_set(copy, probe_initializer, NULL);
	sym_extra_set(copy, folded_initializer, NULL);
	copy->probe_label_gen = 0;
	copy->probe_unexam_gen = 0;
	copy->array_size_vla = 0;
	copy->array_size_probed = 0;
	copy->array_size_probed_error = 0;
	sym_extra_set(copy, vla_freezes, NULL);
	probe_sym_map_add(map, orig, copy);
	if (orig->type == SYM_ARRAY) {
		sym_extra_set(copy, orig_array, sym_extra_get(orig, orig_array) ? sym_extra_get(orig, orig_array) : orig);
		copy->array_size = clone_probe_expr_rec(map, orig->array_size,
							depth + 1);
	} else if (orig->type == SYM_TYPEOF || orig->type == SYM_TYPEOF_UNQUAL) {
		copy->initializer = clone_probe_expr_rec(map, orig->initializer,
							 depth + 1);
	} else if (orig->type == SYM_FN) {
		copy->arguments = NULL;
		FOR_EACH_PTR(orig->arguments, m) {
			struct symbol *pm;

			if (!m)
				continue;
			pm = probe_clone_sym_ctx(map, m, depth + 1, false, false);
			if (!pm || map->failed) {
				map->failed = true;
				return NULL;
			}
			add_symbol(&copy->arguments, pm);
		} END_FOR_EACH_PTR(m);
	} else if (orig->type == SYM_STRUCT || orig->type == SYM_UNION) {
		struct symbol *last = NULL;

		copy->symbol_list = NULL;
		FOR_EACH_PTR(orig->symbol_list, m) {
			struct symbol *cm;

			if (!m)
				continue;
			cm = probe_clone_sym_ctx(map, m, depth + 1, true,
						 !orig->transparent_union);
			if (!cm || map->failed) {
				map->failed = true;
				return NULL;
			}
			cm->next_subobject = NULL;
			if (orig->type == SYM_STRUCT &&
			    (cm->ident || !is_bitfield_type(cm))) {
				if (last)
					last->next_subobject = cm;
				last = cm;
			}
			add_symbol(&copy->symbol_list, cm);
		} END_FOR_EACH_PTR(m);
	}
	copy->ctype.base_type = probe_clone_type_ctx(map, orig->ctype.base_type,
						     depth + 1,
						     orig->type == SYM_PTR ?
						     false : in_record);
	if (map->failed)
		return NULL;
	return copy;
}

static struct symbol *probe_alloc_sym_copy(struct probe_sym_map *map,
					   struct symbol *orig, int depth,
					   bool clear_examined,
					   bool clear_vla_freezes)
{
	struct symbol *copy;

	if (!orig || map->failed)
		return NULL;
	if (depth > PROBE_CLONE_MAX_DEPTH) {
		map->failed = true;
		return NULL;
	}
	copy = alloc_symbol(orig->pos, orig->type);
	sym_copy(copy, orig);
	clear_suppressed_type_warnings(copy);
	if (clear_examined)
		copy->examined = 0;
	if (!orig->evaluated) {
		copy->evaluated = 0;
		copy->init_expanded = 0;
	}
	copy->init_has_wide_cast = 0;
	sym_extra_set(copy, probe_initializer, NULL);
	sym_extra_set(copy, folded_initializer, NULL);
	copy->probe_label_gen = 0;
	copy->probe_unexam_gen = 0;
	if (clear_vla_freezes)
		sym_extra_set(copy, vla_freezes, NULL);
	probe_sym_map_add(map, orig, copy);
	return copy;
}

static struct symbol *probe_clone_outer_sym(struct probe_sym_map *map,
					    struct symbol *orig, int depth)
{
	struct symbol *copy;

	if (!orig || map->failed)
		return NULL;
	copy = probe_sym_map_find(map, orig);
	if (copy)
		return copy;
	copy = probe_alloc_sym_copy(map, orig, depth, true, false);
	if (!copy)
		return NULL;
	copy->ctype.base_type = probe_clone_type(map, orig->ctype.base_type,
						 depth + 1);
	if (map->failed)
		return NULL;
	if (orig->ctype.base_type &&
	    orig->ctype.base_type->type == SYM_ARRAY &&
	    !orig->ctype.base_type->array_size &&
	    copy->ctype.base_type == orig->ctype.base_type) {
		struct symbol *arr = alloc_symbol(orig->ctype.base_type->pos,
						  SYM_ARRAY);

		sym_copy(arr, orig->ctype.base_type);
		sym_extra_set(arr, orig_array,
			      sym_extra_get(orig->ctype.base_type, orig_array) ?
			      sym_extra_get(orig->ctype.base_type, orig_array) :
			      orig->ctype.base_type);
		clear_suppressed_type_warnings(arr);
		arr->examined = 0;
		arr->evaluated = 0;
		copy->ctype.base_type = arr;
	}
	if ((orig->ctype.modifiers & MOD_CONSTEXPR) ||
	    orig->ctype.base_type == &autotype_ctype ||
	    (orig->ctype.base_type &&
	     orig->ctype.base_type->type == SYM_ARRAY &&
	     !orig->ctype.base_type->array_size) ||
	    (orig->initializer && orig->initializer->type == EXPR_VALUE &&
	     orig->initializer->ctype))
		copy->initializer = clone_probe_expr_rec(map, orig->initializer,
							 depth + 1);
	if (sym_extra_get(orig, visible_same) && in_preamble(orig))
		sym_extra_set(copy, visible_same,
			      probe_clone_outer_sym(map,
						    sym_extra_get(orig, visible_same),
						    depth + 1));
	if (map->failed)
		return NULL;
	return copy;
}

static struct symbol *probe_clone_sym_ctx(struct probe_sym_map *map,
					  struct symbol *orig, int depth,
					  bool in_record, bool allow_filter)
{
	struct symbol *copy;

	if (!orig || map->failed)
		return NULL;
	copy = probe_sym_map_find(map, orig);
	if (copy)
		return copy;
	copy = probe_alloc_sym_copy(map, orig, depth, false, true);
	if (!copy)
		return NULL;
	if (!(allow_filter && orig->ident &&
	      !probe_has_member_ident(map, orig->ident) &&
	      sym_type_has_ptr(orig)) &&
	    map_type_needs_probe_clone(map, orig->ctype.base_type, in_record)) {
		copy->examined = 0;
		copy->ctype.base_type =
			probe_clone_type_ctx(map, orig->ctype.base_type,
					     depth + 1, in_record);
		if (map->failed)
			return NULL;
	}
	copy->array_size = clone_probe_expr_rec(map, orig->array_size,
						depth + 1);
	copy->initializer = clone_probe_expr_rec(map, orig->initializer,
						 depth + 1);
	sym_extra_set(copy, cleanup, clone_probe_expr_rec(map, sym_extra_get(orig, cleanup), depth + 1));
	if (map->failed)
		return NULL;
	return copy;
}

static enum ast_walk_action probe_labels_expr_cb(struct ast_walker *w,
						 struct expression *expr,
						 int depth);
static enum ast_walk_action probe_labels_stmt_cb(struct ast_walker *w,
						 struct statement *stmt,
						 int depth);

static void probe_collect_local_labels_expr(struct probe_sym_map *map,
					    struct expression *expr, int depth);

static void probe_collect_local_labels_type(struct probe_sym_map *map,
					    struct symbol *type, int depth)
{
	struct symbol *m;

again:
	if (!type || map->failed)
		return;
	if (depth > PROBE_CLONE_MAX_DEPTH) {
		map->failed = true;
		return;
	}
	if (type->probe_label_gen == map->label_gen)
		return;
	type->probe_label_gen = map->label_gen;

	switch (type->type) {
	case SYM_NODE:
	case SYM_PTR:
	case SYM_BITFIELD:
	case SYM_RESTRICT:
	case SYM_FOULED:
		type = type->ctype.base_type;
		depth++;
		goto again;
	case SYM_ENUM:
		return;
	case SYM_ARRAY:
		if (!type->array_size) {
			type = type->ctype.base_type;
			depth++;
			goto again;
		}
		probe_collect_local_labels_type(map, type->ctype.base_type,
						depth + 1);
		probe_collect_local_labels_expr(map, type->array_size,
						depth + 1);
		return;
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		if (!type->initializer) {
			type = type->ctype.base_type;
			depth++;
			goto again;
		}
		probe_collect_local_labels_type(map, type->ctype.base_type,
						depth + 1);
		probe_collect_local_labels_expr(map, type->initializer,
						depth + 1);
		return;
	case SYM_FN:
		probe_collect_local_labels_type(map, type->ctype.base_type,
						depth + 1);
		FOR_EACH_PTR(type->arguments, m) {
			if (map->failed)
				return;
			probe_collect_local_labels_type(map, m, depth + 1);
		} END_FOR_EACH_PTR(m);
		return;
	case SYM_STRUCT:
	case SYM_UNION:
		if (type->examined && !type->needs_reexam) {
			if (!ptr_target_has_unexamined_unfiltered(map, type))
				return;
			FOR_EACH_PTR(type->symbol_list, m) {
				if (map->failed)
					return;
				if (ptr_target_has_unexamined_unfiltered(map, m))
					probe_collect_local_labels_type(map, m,
									depth + 1);
			} END_FOR_EACH_PTR(m);
			return;
		}
		FOR_EACH_PTR(type->symbol_list, m) {
			if (map->failed)
				return;
			probe_collect_local_labels_type(map, m, depth + 1);
		} END_FOR_EACH_PTR(m);
		return;
	default:
		return;
	}
}

static enum ast_walk_action probe_labels_type_cb(struct ast_walker *w,
						 struct symbol *type, int depth)
{
	struct probe_sym_map *map = w->data;

	probe_collect_local_labels_type(map, type, depth);
	return map->failed ? AST_WALK_STOP : AST_WALK_SKIP;
}

static enum ast_walk_action probe_labels_expr_cb(struct ast_walker *w,
						 struct expression *expr,
						 int depth)
{
	struct probe_sym_map *map = w->data;

	if (map->failed)
		return AST_WALK_STOP;
	switch (expr->type) {
	case EXPR_DEREF:
		probe_add_member_ident(map, expr->member);
		return AST_WALK_CONTINUE;
	case EXPR_CAST:
		if (map->filter_members && expr->cast_type &&
		    (expr->cast_type->ctype.modifiers & MOD_CONSTEXPR))
			map->filter_members = false;
		return AST_WALK_CONTINUE;
	case EXPR_INITIALIZER: {
		struct expression *e;

		FOR_EACH_PTR(expr->expr_list, e) {
			if (map->filter_members && e) {
				if (e->type == EXPR_IDENTIFIER) {
					if (!e->ident_expression ||
					    e->ident_expression->type !=
					    EXPR_INITIALIZER)
						map->filter_members = false;
				} else if (e->type == EXPR_INDEX) {
					if (!e->idx_expression ||
					    e->idx_expression->type !=
					    EXPR_INITIALIZER)
						map->filter_members = false;
				} else {
					map->filter_members = false;
				}
			}
			if (ast_walk_expr(w, e, depth + 1) == AST_WALK_STOP)
				return AST_WALK_STOP;
		} END_FOR_EACH_PTR(e);
		return AST_WALK_SKIP;
	}
	case EXPR_IDENTIFIER:
		probe_add_member_ident(map, expr->expr_ident);
		return AST_WALK_CONTINUE;
	case EXPR_OFFSETOF:
		if (expr->op == '.')
			probe_add_member_ident(map, expr->ident);
		return AST_WALK_CONTINUE;
	case EXPR_HAS_ATTRIBUTE:
		if (ast_walk_expr(w, expr->has_attr_expr, depth + 1) == AST_WALK_STOP)
			return AST_WALK_STOP;
		if (expr->has_attr_sym && !expr->has_attr_decl)
			probe_collect_local_labels_type(map, expr->has_attr_sym,
							depth + 1);
		return map->failed ? AST_WALK_STOP : AST_WALK_SKIP;
	case EXPR_SYMBOL:
		if (map->filter_members && expr->symbol &&
		    expr->symbol->ctype.base_type)
			probe_collect_local_labels_type(map,
				expr->symbol->ctype.base_type, depth + 1);
		if (expr->symbol && !expr->symbol->ident &&
		    expr->symbol->initializer &&
		    ast_walk_expr(w, expr->symbol->initializer, depth + 1) == AST_WALK_STOP)
			return AST_WALK_STOP;
		if (map->filter_members && expr->symbol &&
		    !expr->symbol->evaluated &&
		    ((expr->symbol->ctype.modifiers & MOD_CONSTEXPR) ||
		     (expr->symbol->initializer &&
		      (expr->symbol->ctype.base_type == &autotype_ctype ||
		       (expr->symbol->ctype.base_type &&
			expr->symbol->ctype.base_type->type == SYM_ARRAY &&
			!expr->symbol->ctype.base_type->array_size)))))
			map->filter_members = false;
		return map->failed ? AST_WALK_STOP : AST_WALK_SKIP;
	default:
		return AST_WALK_CONTINUE;
	}
}

static enum ast_walk_action probe_labels_sym_list(struct ast_walker *w,
						  struct symbol_list *list,
						  int depth, bool check_filter)
{
	struct probe_sym_map *map = w->data;
	struct symbol *s;

	FOR_EACH_PTR(list, s) {
		if (!s)
			continue;
		if (check_filter && map->filter_members && !s->evaluated &&
		    ((s->ctype.modifiers & MOD_CONSTEXPR) ||
		     (s->initializer &&
		      (s->ctype.base_type == &autotype_ctype ||
		       (s->ctype.base_type &&
			s->ctype.base_type->type == SYM_ARRAY &&
			!s->ctype.base_type->array_size)))))
			map->filter_members = false;
		probe_collect_local_labels_type(map, s->ctype.base_type,
						depth + 1);
		if (map->failed ||
		    ast_walk_expr(w, s->initializer, depth + 1) == AST_WALK_STOP ||
		    ast_walk_expr(w, sym_extra_get(s, cleanup), depth + 1) == AST_WALK_STOP)
			return AST_WALK_STOP;
	} END_FOR_EACH_PTR(s);
	return AST_WALK_CONTINUE;
}

static enum ast_walk_action probe_labels_stmt_cb(struct ast_walker *w,
						 struct statement *stmt,
						 int depth)
{
	struct probe_sym_map *map = w->data;
	struct symbol *s;

	if (map->failed)
		return AST_WALK_STOP;
	switch (stmt->type) {
	case STMT_COMPOUND:
		if (stmt->ret)
			probe_clone_sym(map, stmt->ret, depth + 1);
		return map->failed ? AST_WALK_STOP : AST_WALK_CONTINUE;
	case STMT_DECLARATION:
		return probe_labels_sym_list(w, stmt->declaration, depth, true) == AST_WALK_STOP ?
			AST_WALK_STOP : AST_WALK_SKIP;
	case STMT_ITERATOR:
		if (stmt->iterator_break)
			probe_clone_sym(map, stmt->iterator_break, depth + 1);
		if (stmt->iterator_continue)
			probe_clone_sym(map, stmt->iterator_continue, depth + 1);
		if (map->failed ||
		    probe_labels_sym_list(w, stmt->iterator_syms, depth, false) == AST_WALK_STOP ||
		    ast_walk_stmt(w, stmt->iterator_pre_statement, depth + 1) == AST_WALK_STOP ||
		    ast_walk_expr(w, stmt->iterator_pre_condition, depth + 1) == AST_WALK_STOP ||
		    ast_walk_stmt(w, stmt->iterator_statement, depth + 1) == AST_WALK_STOP ||
		    ast_walk_stmt(w, stmt->iterator_post_statement, depth + 1) == AST_WALK_STOP ||
		    ast_walk_expr(w, stmt->iterator_post_condition, depth + 1) == AST_WALK_STOP)
			return AST_WALK_STOP;
		return AST_WALK_SKIP;
	case STMT_SWITCH:
		if (stmt->switch_break)
			probe_clone_sym(map, stmt->switch_break, depth + 1);
		if (stmt->switch_case) {
			probe_clone_sym(map, stmt->switch_case, depth + 1);
			FOR_EACH_PTR(stmt->switch_case->symbol_list, s) {
				probe_clone_sym(map, s, depth + 1);
			} END_FOR_EACH_PTR(s);
		}
		return map->failed ? AST_WALK_STOP : AST_WALK_CONTINUE;
	case STMT_CASE:
		if (stmt->case_label)
			probe_clone_sym(map, stmt->case_label, depth + 1);
		return map->failed ? AST_WALK_STOP : AST_WALK_CONTINUE;
	case STMT_LABEL:
		if (stmt->label_identifier)
			probe_clone_sym(map, stmt->label_identifier, depth + 1);
		return map->failed ? AST_WALK_STOP : AST_WALK_CONTINUE;
	case STMT_ASM:
		FOR_EACH_PTR(stmt->asm_labels, s) {
			probe_clone_sym(map, s, depth + 1);
		} END_FOR_EACH_PTR(s);
		return map->failed ? AST_WALK_STOP : AST_WALK_CONTINUE;
	default:
		return AST_WALK_CONTINUE;
	}
}

static void probe_collect_local_labels_expr(struct probe_sym_map *map,
					    struct expression *expr, int depth)
{
	struct ast_walker w = {
		.expr = probe_labels_expr_cb,
		.stmt = probe_labels_stmt_cb,
		.type = probe_labels_type_cb,
		.flags = AST_WALK_RAW_ARGS | AST_WALK_SYM_CLEANUP |
			 AST_WALK_SKIP_CTYPE | AST_WALK_TYPE_EXPRS,
		.max_depth = PROBE_CLONE_MAX_DEPTH,
		.data = map,
	};

	if (map->failed)
		return;
	ast_walk_expr(&w, expr, depth);
	if (w.hit_max_depth)
		map->failed = true;
}

static struct expression *clone_probe_expr_rec(struct probe_sym_map *map,
					       struct expression *expr,
					       int depth)
{
	struct expression *dup;

	if (!expr || map->failed)
		return NULL;
	if (depth > PROBE_CLONE_MAX_DEPTH) {
		map->failed = true;
		return NULL;
	}

	dup = alloc_expression(expr->pos, expr->type);
	*dup = *expr;

	switch (expr->type) {
	case EXPR_VALUE:
		if (expr->ctype)
			dup->ctype = probe_clone_type(map, expr->ctype, depth + 1);
		break;
	case EXPR_SYMBOL:
		if (expr->symbol) {
			struct symbol *mapped = probe_sym_map_find(map, expr->symbol);
			if (mapped)
				dup->symbol = mapped;
			else if (!expr->symbol->ident && expr->symbol->initializer &&
				 (!map->replay_only ||
				  !(expr->symbol->ctype.modifiers &
				    (MOD_STATIC | MOD_TLS))))
				dup->symbol = probe_clone_sym(map, expr->symbol, depth + 1);
			else if (!map->replay_only &&
				 ((expr->symbol->ctype.modifiers &
				   (MOD_TOPLEVEL | MOD_EXTERN | MOD_STATIC)) ||
				  map->clone_outer_locals) &&
				 (map_type_needs_probe_clone(map,
						expr->symbol->ctype.base_type,
						false) ||
				  (in_preamble(expr->symbol) &&
				   sym_extra_get(expr->symbol, visible_same) &&
				   has_unprototyped_fn(
					expr->symbol->ctype.base_type, 0)) ||
				  (map->clone_outer_locals &&
				   !expr->symbol->evaluated &&
				   ((expr->symbol->ctype.modifiers &
				     MOD_CONSTEXPR) ||
				    expr->symbol->ctype.base_type == &autotype_ctype ||
				    (!(expr->symbol->ctype.modifiers &
				       (MOD_TOPLEVEL | MOD_EXTERN)) &&
				     expr->symbol->ctype.base_type &&
				     expr->symbol->ctype.base_type->type == SYM_ARRAY &&
				     !expr->symbol->ctype.base_type->array_size)))))
				dup->symbol = probe_clone_outer_sym(map, expr->symbol,
								    depth + 1);
		}
		break;
	case EXPR_TYPE:
		dup->symbol = probe_clone_type(map, expr->symbol, depth + 1);
		break;
	case EXPR_LABEL:
		if (expr->label_symbol) {
			struct symbol *mapped = probe_sym_map_find(map, expr->label_symbol);
			if (mapped)
				dup->label_symbol = mapped;
		}
		break;
	case EXPR_STATEMENT:
		dup->statement = clone_probe_stmt_rec(map, expr->statement, depth + 1);
		break;
	case EXPR_PREOP:
	case EXPR_POSTOP:
		dup->unop = clone_probe_expr_rec(map, expr->unop, depth + 1);
		if (expr->type == EXPR_PREOP && expr->op == '*' && dup->ctype) {
			struct symbol *mapped = probe_sym_map_find(map, dup->ctype);

			if (mapped)
				dup->ctype = mapped;
		}
		break;
	case EXPR_DEREF:
		dup->deref = clone_probe_expr_rec(map, expr->deref, depth + 1);
		break;
	case EXPR_SLICE:
		dup->base = clone_probe_expr_rec(map, expr->base, depth + 1);
		break;
	case EXPR_BINOP:
	case EXPR_COMMA:
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
		dup->left = clone_probe_expr_rec(map, expr->left, depth + 1);
		dup->right = clone_probe_expr_rec(map, expr->right, depth + 1);
		break;
	case EXPR_ASSIGNMENT:
		dup->left = clone_probe_expr_rec(map, expr->left, depth + 1);
		dup->right = clone_probe_expr_rec(map, expr->right, depth + 1);
		if (expr->op_ctype)
			dup->op_ctype = probe_clone_type(map, expr->op_ctype,
							 depth + 1);
		if (expr->shift_count_type)
			dup->shift_count_type = probe_clone_type(map,
						expr->shift_count_type,
						depth + 1);
		break;
	case EXPR_CAST:
		if (expr->cast_expression && expr->cast_type &&
		    ((expr->cast_expression->type == EXPR_INITIALIZER &&
		      (!map->replay_only ||
		       !(expr->cast_type->ctype.modifiers & (MOD_STATIC | MOD_TLS)))) ||
		     (expr->cast_expression->type != EXPR_INITIALIZER &&
		      cast_may_be_union(expr->cast_type))))
			dup->cast_type = probe_clone_sym(map, expr->cast_type, depth + 1);
		else if (expr->cast_type)
			dup->cast_type = probe_clone_type(map, expr->cast_type, depth + 1);
		/* fall through */
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
	case EXPR_SIZEOF:
	case EXPR_PTRSIZEOF:
	case EXPR_ALIGNOF:
		if (expr->type != EXPR_CAST && expr->cast_type)
			dup->cast_type = probe_clone_type(map, expr->cast_type, depth + 1);
		dup->cast_expression = clone_probe_expr_rec(map, expr->cast_expression,
							    depth + 1);
		break;
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		dup->conditional = clone_probe_expr_rec(map, expr->conditional, depth + 1);
		dup->cond_true = clone_probe_expr_rec(map, expr->cond_true, depth + 1);
		dup->cond_false = clone_probe_expr_rec(map, expr->cond_false, depth + 1);
		break;
	case EXPR_CALL: {
		struct expression *arg;
		dup->fn = clone_probe_expr_rec(map, expr->fn, depth + 1);
		dup->args = NULL;
		FOR_EACH_PTR(expr->args, arg) {
			add_expression(&dup->args,
				       clone_probe_expr_rec(map, arg, depth + 1));
		} END_FOR_EACH_PTR(arg);
		if (expr->raw_args) {
			dup->raw_args = NULL;
			FOR_EACH_PTR(expr->raw_args, arg) {
				add_expression(&dup->raw_args,
					       clone_probe_expr_rec(map, arg, depth + 1));
			} END_FOR_EACH_PTR(arg);
		}
		break;
	}
	case EXPR_INITIALIZER: {
		struct expression *e;
		dup->expr_list = NULL;
		FOR_EACH_PTR(expr->expr_list, e) {
			add_expression(&dup->expr_list,
				       clone_probe_expr_rec(map, e, depth + 1));
		} END_FOR_EACH_PTR(e);
		break;
	}
	case EXPR_IDENTIFIER:
		dup->ident_expression = clone_probe_expr_rec(map, expr->ident_expression,
							     depth + 1);
		break;
	case EXPR_INDEX:
		dup->idx_expression = clone_probe_expr_rec(map, expr->idx_expression,
							   depth + 1);
		break;
	case EXPR_POS:
		dup->init_expr = clone_probe_expr_rec(map, expr->init_expr, depth + 1);
		break;
	case EXPR_OFFSETOF:
		dup->in = probe_clone_type(map, expr->in, depth + 1);
		dup->down = clone_probe_expr_rec(map, expr->down, depth + 1);
		if (expr->op == '[')
			dup->index = clone_probe_expr_rec(map, expr->index, depth + 1);
		break;
	case EXPR_GENERIC: {
		struct type_expression *m, **tail = &dup->map;
		dup->control = clone_probe_expr_rec(map, expr->control, depth + 1);
		dup->def = clone_probe_expr_rec(map, expr->def, depth + 1);
		dup->map = NULL;
		for (m = expr->map; m; m = m->next) {
			struct type_expression *nm = __alloc_type_expression(0);
			nm->type = probe_clone_type(map, m->type, depth + 1);
			nm->expr = clone_probe_expr_rec(map, m->expr, depth + 1);
			nm->next = NULL;
			*tail = nm;
			tail = &nm->next;
		}
		break;
	}
	case EXPR_HAS_ATTRIBUTE:
		dup->has_attr_expr = clone_probe_expr_rec(map, expr->has_attr_expr,
							  depth + 1);
		if (expr->has_attr_sym && !expr->has_attr_decl)
			dup->has_attr_sym = probe_clone_type(map, expr->has_attr_sym,
							     depth + 1);
		break;
	default:
		break;
	}
	return dup;
}

static struct statement *clone_probe_stmt_rec(struct probe_sym_map *map,
					      struct statement *stmt,
					      int depth)
{
	struct statement *dup;

	if (!stmt || map->failed)
		return NULL;
	if (depth > PROBE_CLONE_MAX_DEPTH) {
		map->failed = true;
		return NULL;
	}

	dup = alloc_statement(stmt->pos, stmt->type);
	*dup = *stmt;

	switch (stmt->type) {
	case STMT_COMPOUND: {
		struct statement *s;
		dup->ret = probe_clone_sym(map, stmt->ret, depth + 1);
		dup->args = clone_probe_stmt_rec(map, stmt->args, depth + 1);
		dup->stmts = NULL;
		FOR_EACH_PTR(stmt->stmts, s) {
			add_statement(&dup->stmts,
				      clone_probe_stmt_rec(map, s, depth + 1));
		} END_FOR_EACH_PTR(s);
		break;
	}
	case STMT_DECLARATION: {
		struct symbol *s;
		dup->declaration = NULL;
		dup->deferred_checks = NULL;
		dup->deferred_member_checks = NULL;
		FOR_EACH_PTR(stmt->declaration, s) {
			add_symbol(&dup->declaration,
				   probe_clone_sym(map, s, depth + 1));
		} END_FOR_EACH_PTR(s);
		FOR_EACH_PTR(stmt->deferred_checks, s) {
			add_symbol(&dup->deferred_checks,
				   probe_clone_sym(map, s, depth + 1));
		} END_FOR_EACH_PTR(s);
		FOR_EACH_PTR(stmt->deferred_member_checks, s) {
			add_symbol(&dup->deferred_member_checks,
				   probe_clone_sym(map, s, depth + 1));
		} END_FOR_EACH_PTR(s);
		break;
	}
	case STMT_EXPRESSION:
		dup->expression = clone_probe_expr_rec(map, stmt->expression, depth + 1);
		break;
	case STMT_CONTEXT:
		dup->expression = clone_probe_expr_rec(map, stmt->expression, depth + 1);
		dup->context = clone_probe_expr_rec(map, stmt->context, depth + 1);
		break;
	case STMT_RANGE:
		dup->range_expression = clone_probe_expr_rec(map, stmt->range_expression,
							     depth + 1);
		dup->range_low = clone_probe_expr_rec(map, stmt->range_low, depth + 1);
		dup->range_high = clone_probe_expr_rec(map, stmt->range_high, depth + 1);
		break;
	case STMT_RETURN:
		dup->ret_value = clone_probe_expr_rec(map, stmt->ret_value, depth + 1);
		if (stmt->ret_target) {
			struct symbol *mapped = probe_sym_map_find(map, stmt->ret_target);
			if (mapped)
				dup->ret_target = mapped;
		}
		break;
	case STMT_IF:
		dup->if_conditional = clone_probe_expr_rec(map, stmt->if_conditional,
							   depth + 1);
		dup->if_true = clone_probe_stmt_rec(map, stmt->if_true, depth + 1);
		dup->if_false = clone_probe_stmt_rec(map, stmt->if_false, depth + 1);
		break;
	case STMT_ITERATOR: {
		struct symbol *s;
		dup->iterator_break = probe_clone_sym(map, stmt->iterator_break, depth + 1);
		dup->iterator_continue = probe_clone_sym(map, stmt->iterator_continue,
							 depth + 1);
		dup->iterator_syms = NULL;
		FOR_EACH_PTR(stmt->iterator_syms, s) {
			add_symbol(&dup->iterator_syms,
				   probe_clone_sym(map, s, depth + 1));
		} END_FOR_EACH_PTR(s);
		dup->iterator_pre_statement = clone_probe_stmt_rec(map,
						stmt->iterator_pre_statement, depth + 1);
		dup->iterator_pre_condition = clone_probe_expr_rec(map,
						stmt->iterator_pre_condition, depth + 1);
		dup->iterator_statement = clone_probe_stmt_rec(map,
						stmt->iterator_statement, depth + 1);
		dup->iterator_post_statement = clone_probe_stmt_rec(map,
						stmt->iterator_post_statement, depth + 1);
		dup->iterator_post_condition = clone_probe_expr_rec(map,
						stmt->iterator_post_condition, depth + 1);
		break;
	}
	case STMT_SWITCH: {
		struct symbol *s;
		dup->switch_expression = clone_probe_expr_rec(map, stmt->switch_expression,
							      depth + 1);
		dup->switch_statement = clone_probe_stmt_rec(map, stmt->switch_statement,
							     depth + 1);
		dup->switch_break = probe_clone_sym(map, stmt->switch_break, depth + 1);
		dup->switch_case = probe_clone_sym(map, stmt->switch_case, depth + 1);
		if (dup->switch_case && stmt->switch_case) {
			dup->switch_case->symbol_list = NULL;
			FOR_EACH_PTR(stmt->switch_case->symbol_list, s) {
				add_symbol(&dup->switch_case->symbol_list,
					   probe_clone_sym(map, s, depth + 1));
			} END_FOR_EACH_PTR(s);
		}
		break;
	}
	case STMT_CASE:
		dup->case_expression = clone_probe_expr_rec(map, stmt->case_expression,
							    depth + 1);
		dup->case_to = clone_probe_expr_rec(map, stmt->case_to, depth + 1);
		dup->case_statement = clone_probe_stmt_rec(map, stmt->case_statement,
							   depth + 1);
		dup->case_label = probe_clone_sym(map, stmt->case_label, depth + 1);
		if (dup->case_label)
			dup->case_label->stmt = dup;
		break;
	case STMT_LABEL:
		dup->label_identifier = probe_clone_sym(map, stmt->label_identifier,
							depth + 1);
		if (dup->label_identifier)
			dup->label_identifier->stmt = dup;
		dup->label_statement = clone_probe_stmt_rec(map, stmt->label_statement,
							    depth + 1);
		break;
	case STMT_GOTO:
		if (stmt->goto_label) {
			struct symbol *mapped = probe_sym_map_find(map, stmt->goto_label);
			if (mapped)
				dup->goto_label = mapped;
		}
		dup->goto_expression = clone_probe_expr_rec(map, stmt->goto_expression,
							    depth + 1);
		break;
	case STMT_ASM: {
		struct asm_operand *op;
		struct symbol *lbl;
		dup->asm_inputs = NULL;
		dup->asm_outputs = NULL;
		dup->asm_labels = NULL;
		FOR_EACH_PTR(stmt->asm_inputs, op) {
			struct asm_operand *nop = __alloc_asm_operand(0);
			*nop = *op;
			nop->expr = clone_probe_expr_rec(map, op->expr, depth + 1);
			add_ptr_list(&dup->asm_inputs, nop);
		} END_FOR_EACH_PTR(op);
		FOR_EACH_PTR(stmt->asm_outputs, op) {
			struct asm_operand *nop = __alloc_asm_operand(0);
			*nop = *op;
			nop->expr = clone_probe_expr_rec(map, op->expr, depth + 1);
			add_ptr_list(&dup->asm_outputs, nop);
		} END_FOR_EACH_PTR(op);
		FOR_EACH_PTR(stmt->asm_labels, lbl) {
			struct symbol *mapped = lbl ? probe_sym_map_find(map, lbl) : NULL;
			add_symbol(&dup->asm_labels, mapped ? mapped : lbl);
		} END_FOR_EACH_PTR(lbl);
		break;
	}
	default:
		break;
	}
	return dup;
}

static struct expression *__clone_probe_expr(struct expression *expr,
					       bool clone_outer_locals,
					       bool clone_named_restrict,
					       bool replay_only,
					       struct probe_sym_map *out_map)
{
	struct probe_sym_map local_map;
	struct probe_sym_map *map = out_map ? out_map : &local_map;
	struct expression *res;

	if (!expr)
		return NULL;
	probe_sym_map_init(map, clone_outer_locals, clone_named_restrict,
			   replay_only);
	probe_collect_local_labels_expr(map, expr, 0);
	res = clone_probe_expr_rec(map, expr, 0);
	if (map->failed)
		res = NULL;
	if (!out_map)
		probe_sym_map_free(map);
	return res;
}

struct expression *clone_probe_expr(struct expression *expr)
{
	return __clone_probe_expr(expr, false, false, false, NULL);
}

struct expression *clone_probe_expr_replay(struct expression *expr)
{
	return __clone_probe_expr(expr, false, false, true, NULL);
}

struct expression *clone_probe_expr_map(struct expression *expr,
					struct probe_sym_map **out_map)
{
	struct probe_sym_map *map;
	struct expression *res;

	*out_map = NULL;
	if (!expr)
		return NULL;
	map = xcalloc(1, sizeof(*map));
	res = __clone_probe_expr(expr, false, false, false, map);
	if (!res) {
		probe_sym_map_free(map);
		free(map);
		return NULL;
	}
	*out_map = map;
	return res;
}

static struct symbol *unprobe_type_rec(const struct probe_sym_map *map,
				       struct symbol *type,
				       struct probe_visit *vis, bool in_ptr,
				       int depth)
{
	struct symbol *orig, *m;

	if (!type || depth > 64)
		return type;
	orig = probe_sym_map_find_orig(map, type);
	if (orig) {
		if (!in_ptr) {
			if (orig->type == SYM_TYPEOF ||
			    orig->type == SYM_TYPEOF_UNQUAL)
				goto recurse;
			if (orig->type == SYM_NODE && orig->ctype.base_type &&
			    (orig->ctype.base_type->type == SYM_TYPEOF ||
			     orig->ctype.base_type->type == SYM_TYPEOF_UNQUAL))
				goto recurse;
		}
		return orig;
	}
recurse:
	if (!probe_visit_add(vis, type))
		return type;
	switch (type->type) {
	case SYM_NODE:
		if (!type->ident) {
			type->ctype.base_type =
				unprobe_type_rec(map, type->ctype.base_type,
						 vis, in_ptr, depth + 1);
			sym_extra_set(type, decayed_array,
				      unprobe_type_rec(map, sym_extra_get(type, decayed_array),
						       vis, in_ptr, depth + 1));
		}
		break;
	case SYM_PTR:
		if (!type->ident)
			type->ctype.base_type =
				unprobe_type_rec(map, type->ctype.base_type,
						 vis, true, depth + 1);
		break;
	case SYM_ARRAY:
	case SYM_RESTRICT:
		if (!type->ident)
			type->ctype.base_type =
				unprobe_type_rec(map, type->ctype.base_type,
						 vis, in_ptr, depth + 1);
		break;
	case SYM_FOULED: {
		struct symbol *ob = probe_sym_map_find_orig(map,
						type->ctype.base_type);

		if (ob) {
			struct symbol *rob, *of;

			if (!ob->examined)
				return get_lazy_fouled(ob) ?: type;
			rob = ob;
			while (rob && rob->type == SYM_NODE)
				rob = rob->ctype.base_type;
			if (rob && rob->type == SYM_ENUM &&
			    rob->ctype.base_type &&
			    rob->ctype.base_type->type == SYM_RESTRICT &&
			    rob->ctype.base_type->enum_tag_restrict)
				rob = rob->ctype.base_type;
			else
				rob = ob;
			of = befoul(rob);
			if (of)
				return of;
			if (!is_bitint_type(rob) && rob->bit_size < bits_in_int) {
				create_fouled(rob);
				of = befoul(rob);
				if (of)
					return of;
			}
			type->ctype.base_type = ob;
			return type;
		}
		if (!type->ident)
			type->ctype.base_type =
				unprobe_type_rec(map, type->ctype.base_type,
						 vis, in_ptr, depth + 1);
		break;
	}
	case SYM_FN:
		if (!type->ident) {
			type->ctype.base_type =
				unprobe_type_rec(map, type->ctype.base_type,
						 vis, in_ptr, depth + 1);
			FOR_EACH_PTR(type->arguments, m) {
				struct symbol *um =
					unprobe_type_rec(map, m, vis,
							 in_ptr, depth + 1);
				if (um != m)
					REPLACE_CURRENT_PTR(m, um);
			} END_FOR_EACH_PTR(m);
		}
		break;
	default:
		break;
	}
	return type;
}

struct symbol *unprobe_type(struct probe_sym_map *map, struct symbol *type)
{
	struct probe_visit vis;
	struct symbol *res;

	if (!map || !type || !map->nr)
		return type;
	probe_visit_init(&vis);
	res = unprobe_type_rec(map, type, &vis, false, 0);
	probe_visit_free(&vis);
	return res;
}

void free_probe_map(struct probe_sym_map *map)
{
	if (!map)
		return;
	probe_sym_map_free(map);
	free(map);
}

struct expression *clone_probe_expr_readonly(struct expression *expr)
{
	return __clone_probe_expr(expr, true, true, false, NULL);
}

struct expression *clone_probe_expr_readonly_map(struct expression *expr,
						 struct probe_sym_map **out_map)
{
	struct probe_sym_map *map;
	struct expression *res;

	*out_map = NULL;
	if (!expr)
		return NULL;
	map = xcalloc(1, sizeof(*map));
	res = __clone_probe_expr(expr, true, true, false, map);
	if (!res) {
		probe_sym_map_free(map);
		free(map);
		return NULL;
	}
	*out_map = map;
	return res;
}

void begin_readonly_probe(struct readonly_probe_state *state)
{
	state->saved_has_error = has_error;
	state->saved_show_info = show_info;
	state->saved_suppressed_errors = suppressed_errors;
	isolate_access_frames(&state->saved_access);
	clear_curr_phase_error();
	show_info = 0;
	unevaluated_expr_depth++;
	expand_uneval_depth++;
	suppress_errors++;
	suppress_warnings++;
}

bool end_readonly_probe(const struct readonly_probe_state *state)
{
	bool ok = !(has_error & ERROR_CURR_PHASE) &&
		  suppressed_errors == state->saved_suppressed_errors;

	suppress_warnings--;
	suppress_errors--;
	expand_uneval_depth--;
	unevaluated_expr_depth--;
	has_error = state->saved_has_error;
	show_info = state->saved_show_info;
	suppressed_errors = state->saved_suppressed_errors;
	restore_access_frames(&state->saved_access);
	return ok;
}

static struct expression *probe_expr_conservative(struct expression *expr,
						  bool need_eval)
{
	struct readonly_probe_state state;
	struct expression *probe;
	bool ok;

	if (!expr)
		return NULL;
	probe = clone_probe_expr_readonly(expr);
	if (!probe)
		return NULL;

	begin_readonly_probe(&state);
	if (!need_eval || evaluate_expression(probe))
		expand_expression_const_conservative(probe);
	ok = end_readonly_probe(&state);
	return ok ? probe : NULL;
}

static struct symbol *probe_clone_symbol_map(struct probe_sym_map *map,
					     struct symbol *sym)
{
	struct symbol *res;

	if (!sym)
		return NULL;
	probe_collect_local_labels_type(map, sym->ctype.base_type, 0);
	probe_collect_local_labels_expr(map, sym->initializer, 0);
	probe_collect_local_labels_expr(map, sym_extra_get(sym, cleanup), 0);
	res = probe_clone_sym(map, sym, 0);
	return map->failed ? NULL : res;
}

struct symbol *clone_probe_symbol(struct symbol *sym)
{
	struct probe_sym_map map;
	struct symbol *res;

	if (!sym)
		return NULL;
	probe_sym_map_init(&map, true, false, false);
	res = probe_clone_symbol_map(&map, sym);
	probe_sym_map_free(&map);
	return res;
}

struct symbol *clone_probe_symbol_readonly(struct symbol *sym)
{
	struct probe_sym_map map;
	struct symbol *res;

	if (!sym)
		return NULL;
	probe_sym_map_init(&map, true, true, false);
	map.filter_members = false;
	res = probe_clone_symbol_map(&map, sym);
	probe_sym_map_free(&map);
	return res;
}

void freeze_symbol_list_keep(struct symbol_list *list)
{
	struct symbol *s;

	FOR_EACH_PTR(list, s) {
		if (s->type == SYM_NODE)
			freeze_symbol_initializer(s);
		else
			freeze_aggregate_layout(s, input_stream_tu_gen);
	} END_FOR_EACH_PTR(s);
}

void freeze_symbol_list(struct symbol_list **list)
{
	freeze_symbol_list_keep(*list);
	free_ptr_list(list);
}

static bool sym_has_array_size(const struct symbol *sym)
{
	int depth = 0;

	while (sym && depth++ < 64) {
		if (sym->type == SYM_ARRAY && sym->array_size)
			return true;
		if ((sym->type == SYM_TYPEOF || sym->type == SYM_TYPEOF_UNQUAL) &&
		    !sym->initializer) {
			sym = sym->ctype.base_type;
			continue;
		}
		if (sym->type != SYM_NODE && sym->type != SYM_PTR &&
		    sym->type != SYM_ARRAY && sym->type != SYM_RESTRICT)
			break;
		sym = sym->ctype.base_type;
	}
	return false;
}

static void freeze_vm_type_vlas(struct symbol *type, int depth)
{
	if (!type || depth > 64)
		return;
	switch (type->type) {
	case SYM_NODE:
		if (type->suppressed_type_warn && type->typeof_resolved &&
		    !examining_fn_args && type->ctype.base_type &&
		    type->ctype.base_type->type == SYM_ARRAY &&
		    type->ctype.base_type->suppressed_type_warn)
			examine_symbol_type(type);
		if (sym_extra_get(type, decayed_array)) {
			examine_symbol_type(sym_extra_get(type, decayed_array));
			freeze_vm_type_vlas(sym_extra_get(type, decayed_array), depth + 1);
		}
		if (sym_extra_get(type, vla_freezes)) {
			if (in_preamble(type))
				freeze_symbol_list_keep(sym_extra_get(type, vla_freezes));
			else if (type->extra)
				freeze_symbol_list(&type->extra->vla_freezes);
		}
		/* fall through */
	case SYM_PTR:
		freeze_vm_type_vlas(type->ctype.base_type, depth + 1);
		break;
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		if (!type->initializer && !examining_fn_args &&
		    type->ctype.base_type &&
		    sym_has_array_size(type->ctype.base_type)) {
			examine_symbol_type(type);
			freeze_vm_type_vlas(type->ctype.base_type, depth + 1);
		}
		break;
	case SYM_ARRAY:
		/*
		 * The base type of a pointer to a VLA, e.g. an inline copy
		 * of such a type, may not have been examined yet. Examine it
		 * so that array_size_vla and vla_freezes are up to date.
		 * Leave the size expressions of parameter types alone.
		 */
		if ((!type->examined || type->suppressed_type_warn) &&
		    !examining_fn_args)
			examine_symbol_type(type);
		if (type->array_size_vla && type->array_size &&
		    !type->array_size->vla_evaluated) {
			struct symbol_list **saved_list = vla_freeze_capture_list;
			unsigned int saved_depth = vla_freeze_capture_depth;
			struct symbol_list *captured = NULL;
			bool capture = in_preamble(type);

			type->array_size->vla_evaluated = 1;
			if (type->array_size_probed)
				suppress_warnings++;
			if (type->array_size_probed_error)
				suppress_errors++;
			if (capture) {
				unevaluated_expr_depth++;
				vla_freeze_capture_list = &captured;
				vla_freeze_capture_depth = unevaluated_expr_depth;
				evaluate_expression(type->array_size);
				vla_freeze_capture_list = saved_list;
				vla_freeze_capture_depth = saved_depth;
				unevaluated_expr_depth--;
				if (captured) {
					concat_ptr_list((struct ptr_list *)captured,
							(struct ptr_list **)&sym_ensure_extra(type)->vla_freezes);
					free_ptr_list(&captured);
				}
			} else {
				evaluate_expression(type->array_size);
			}
			if (type->array_size_probed_error)
				suppress_errors--;
			if (type->array_size_probed)
				suppress_warnings--;
		}
		if (sym_extra_get(type, vla_freezes)) {
			if (in_preamble(type))
				freeze_symbol_list_keep(sym_extra_get(type, vla_freezes));
			else if (type->extra)
				freeze_symbol_list(&type->extra->vla_freezes);
		}
		freeze_vm_type_vlas(type->ctype.base_type, depth + 1);
		break;
	default:
		break;
	}
}

static void evaluate_initializer(struct symbol *ctype, struct expression **ep)
{
	struct symbol *type;
	int class = classify_type(ctype, &type);
	if ((type->type == SYM_STRUCT || type->type == SYM_UNION) &&
	    (type->bit_size < 0 || !type->endpos.line)) {
		expression_error(*ep, "initializer for incomplete type");
		return;
	}
	if (!handle_initializer(ep, 0, class, ctype, 0, 0))
		expression_error(*ep, "invalid initializer");
	else if ((class & TYPE_COMPOUND) && *ep &&
		 (*ep)->type == EXPR_INITIALIZER) {
		freeze_or_capture_symbol(ctype);
	}
}

static struct symbol *cast_to_bool(struct expression *expr)
{
	struct expression *old = expr->cast_expression;
	struct expression *zero;
	struct symbol *otype;
	int oclass = classify_type(degenerate(old), &otype);
	struct symbol *ctype;

	if (oclass & TYPE_COMPOUND)
		return NULL;

	zero = alloc_const_expression(expr->pos, 0);
	if (otype == &nullptr_ctype) {
		zero->ctype = otype;
		expr->op = SPECIAL_NOTEQUAL;
		expr->type = EXPR_COMPARE;
		expr->left = old;
		expr->right = zero;
		return expr->ctype;
	}
	if (oclass & TYPE_PTR)
		zero->ctype = otype;
	expr->op = SPECIAL_NOTEQUAL;
	if (expr->type == EXPR_FORCE_CAST) {
		while (oclass & TYPE_RESTRICT) {
			if (oclass & TYPE_FOULED)
				otype = &int_ctype;
			else
				otype = otype->ctype.base_type;
			oclass = classify_type(otype, &otype);
		}
		if (oclass & TYPE_PTR)
			ctype = otype;
		else
			ctype = is_int(oclass) ? integer_promotion(otype) : otype;
		expr->type = EXPR_COMPARE;
		expr->left = old->ctype == ctype ? old : force_cast_to(old, ctype);
		expr->right = zero->ctype == ctype ? zero : force_cast_to(zero, ctype);
		return expr->ctype;
	}
	if (oclass & TYPE_FOULED)
		ctype = &int_ctype;
	else
		ctype = usual_conversions(expr->op, old, zero,
				oclass, TYPE_NUM, otype, zero->ctype);
	expr->type = EXPR_COMPARE;
	if (is_bool_underlying_type(ctype)) {
		expr->left = cast_to_no_bool(old, ctype);
		expr->right = cast_to_no_bool(zero, ctype);
	} else {
		expr->left = cast_to(old, ctype);
		expr->right = cast_to(zero, ctype);
	}

	return expr->ctype;
}

static int cast_flags(struct expression *expr, struct expression *old)
{
	struct symbol *t;
	int class;
	int flags = CEF_NONE;

	class = classify_type(expr->ctype, &t);
	if (class & TYPE_NUM) {
		flags = old->flags & ~CEF_CONST_MASK;
		/*
		 * Casts to numeric types never result in address
		 * constants [6.6(9)].
		 */
		flags &= ~CEF_ADDR;

		/*
		 * As an extension, treat address constants cast to
		 * integer type as an arithmetic constant.
		 */
		if (old->flags & CEF_ADDR)
			flags = CEF_ACE;

		/*
		 * Cast to float type -> not an integer constant
		 * expression [6.6(6)].
		 */
		if (class & TYPE_FLOAT)
			flags &= ~CEF_CLR_ICE;
		/*
		 * Casts of float literals to integer type results in
		 * a constant integer expression [6.6(6)].
		 */
		else if (old->flags & CEF_FLOAT)
			flags = CEF_SET_ICE;
	} else if ((class & TYPE_PTR) || t == &nullptr_ctype) {
		/*
		 * Casts of integer literals to pointer type yield
		 * address constants [6.6(9)].
		 *
		 * As an extension, treat address constants cast to a
		 * different pointer type as address constants again.
		 *
		 * As another extension, treat integer constant
		 * expressions (in contrast to literals) cast to
		 * pointer type as address constants.
		 */
		if (old->flags & (CEF_ICE | CEF_ADDR))
			flags = CEF_ADDR;
	}

	return flags;
}

///
// check if a type matches one of the members of a union type
// @utype: the union type
// @type: to type to check
// @return: to identifier of the matching type in the union.
static struct symbol *find_member_type(struct symbol *utype, struct symbol *type)
{
	struct symbol *t, *member;

	if (utype->type != SYM_UNION)
		return NULL;

	FOR_EACH_PTR(utype->symbol_list, member) {
		classify_type(member, &t);
		if (type == t)
			return member;
	} END_FOR_EACH_PTR(member);
	return NULL;
}

static struct symbol *evaluate_compound_literal(struct expression *expr, struct expression *source)
{
	struct expression *addr = alloc_expression(expr->pos, EXPR_SYMBOL);
	struct symbol *sym = expr->cast_type;

	{
		bool was_uneval = sym->uneval_decl;
		bool is_static_cl =
			(sym->ctype.modifiers & (MOD_STATIC | MOD_TLS)) != 0;
		bool reeval_layout =
			was_uneval && sym->evaluated && is_static_cl &&
			sym->examined_gen != tag_def_gen;
		bool quiet_warn = false;
		bool quiet_err = false;
		bool had_type_warn = sym->suppressed_type_warn;

		if (reeval_layout) {
			quiet_warn = sym->cl_emitted_warn &&
				     !sym->suppressed_eval_warn;
			quiet_err = sym->cl_emitted_err &&
				    !sym->suppressed_eval_err;
			sym->evaluated = 0;
			sym->suppressed_eval_warn = 0;
			sym->suppressed_eval_err = 0;
			sym->examined = 0;
			sym->bit_size = 0;
			sym->ctype.alignment = node_init_alignment(sym);
			if (sym_extra_get(sym, raw_initializer))
				source = clone_probe_expr_replay(sym_extra_get(sym, raw_initializer));
		}
		if (unevaluated_expr_depth) {
			if (!sym->evaluated)
				sym->uneval_decl = 1;
		} else {
			sym->uneval_decl = 0;
		}
		if (!(is_static_cl && sym->evaluated)) {
			unsigned int saved_replay = suppress_replay_errors;
			unsigned int saved_emitted = emitted_errors;
			unsigned int saved_warn = emitted_warnings;
			int saved_err = has_error;
			int saved_show_info = show_info;

			if (!sym_extra_get(sym, raw_initializer) &&
			    (is_static_cl || inline_fn_body_depth) &&
			    source)
				sym_extra_set(sym, raw_initializer, clone_probe_expr_replay(source));
			sym->initializer = source;
			if (is_static_cl) {
				unsigned int saved_type_err = emitted_errors;
				bool type_quiet = reeval_layout &&
						  sym->cl_emitted_type_err;

				if (type_quiet) {
					suppress_replay_errors = saved_replay + 1;
					has_error &= ~ERROR_CURR_PHASE;
					show_info = 0;
				}
				examine_symbol_type(sym);
				if (type_quiet) {
					suppress_replay_errors = saved_replay;
					show_info = saved_show_info;
					if (emitted_errors == saved_type_err)
						has_error = (has_error & ~ERROR_CURR_PHASE) | saved_err;
					else
						has_error |= saved_err;
				}
				if (emitted_errors != saved_type_err)
					sym->cl_emitted_type_err = 1;
				saved_emitted = emitted_errors;
				saved_warn = emitted_warnings;
				saved_err = has_error;
				saved_show_info = show_info;
			}
			if (quiet_warn)
				suppress_warnings++;
			if (quiet_err) {
				suppress_replay_errors = saved_replay + 1;
				has_error &= ~ERROR_CURR_PHASE;
				show_info = 0;
			}
			evaluate_symbol(sym);
			if (quiet_err) {
				suppress_replay_errors = saved_replay;
				show_info = saved_show_info;
				if (emitted_errors == saved_emitted)
					has_error = (has_error & ~ERROR_CURR_PHASE) | saved_err;
				else
					has_error |= saved_err;
			}
			if (quiet_warn) {
				suppress_warnings--;
				sym->suppressed_eval_warn = 0;
				if (!had_type_warn)
					sym->suppressed_type_warn = 0;
			}
			if (is_static_cl) {
				if (emitted_warnings != saved_warn)
					sym->cl_emitted_warn = 1;
				if (emitted_errors != saved_emitted)
					sym->cl_emitted_err = 1;
			}
		} else {
			if (was_uneval && !unevaluated_expr_depth) {
				freeze_or_capture_symbol(sym);
				if (sym->initializer)
					refreeze_uneval_expr(sym->initializer, 0);
			}
			if ((sym->suppressed_eval_warn &&
			     !eval_warnings_suppressed() &&
			     !(has_error && !Wsparse_error)) ||
			    (sym->suppressed_eval_err && !suppress_errors))
				evaluate_symbol(sym);
		}
	}

	addr->ctype = &lazy_ptr_ctype;	/* Lazy eval */
	addr->symbol = sym;
	if (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC | MOD_TLS))
		addr->flags |= CEF_ADDR;

	expr->type = EXPR_PREOP;
	expr->op = '*';
	expr->deref = addr;
	expr->ctype = sym;
	if (sym->ctype.modifiers & MOD_CONSTEXPR)
		expr->flags = constexpr_value_flags(get_base_type(sym));
	return sym;
}

struct bw_pair_entry {
	struct symbol *a;
	struct symbol *b;
	int min_depth;
	bool cutoff;
};

struct bw_pair_set {
	struct bw_pair_entry *slots;
	struct bw_pair_entry inline_buf[64];
	unsigned int cap;
	unsigned int count;
};

static void bw_pair_init(struct bw_pair_set *set)
{
	set->slots = set->inline_buf;
	set->cap = ARRAY_SIZE(set->inline_buf);
	set->count = 0;
	memset(set->inline_buf, 0, sizeof(set->inline_buf));
}

static void bw_pair_free(struct bw_pair_set *set)
{
	if (set->slots != set->inline_buf)
		free(set->slots);
}

static unsigned int bw_pair_hash(const struct symbol *a, const struct symbol *b)
{
	unsigned long ha = (unsigned long)a;
	unsigned long hb = (unsigned long)b;

	ha = (ha >> 4) ^ (ha >> 16);
	hb = (hb >> 4) ^ (hb >> 16);
	return (unsigned int)(ha ^ (hb * 2654435761U));
}

static bool bw_pair_enter(struct bw_pair_set *set, struct symbol *a,
			  struct symbol *b, int depth, bool *hit_cutoff)
{
	unsigned int mask, idx;

	if ((set->count + 1) * 2 > set->cap) {
		unsigned int new_cap = set->cap * 2;
		struct bw_pair_entry *nslots =
			calloc(new_cap, sizeof(*nslots));
		unsigned int i;

		if (!nslots)
			return false;
		for (i = 0; i < set->cap; i++) {
			if (!set->slots[i].a)
				continue;
			idx = bw_pair_hash(set->slots[i].a, set->slots[i].b) &
			      (new_cap - 1);
			while (nslots[idx].a)
				idx = (idx + 1) & (new_cap - 1);
			nslots[idx] = set->slots[i];
		}
		if (set->slots != set->inline_buf)
			free(set->slots);
		set->slots = nslots;
		set->cap = new_cap;
	}
	mask = set->cap - 1;
	idx = bw_pair_hash(a, b) & mask;
	while (set->slots[idx].a) {
		if (set->slots[idx].a == a && set->slots[idx].b == b) {
			if (set->slots[idx].cutoff) {
				if (depth < set->slots[idx].min_depth) {
					set->slots[idx].min_depth = depth;
					set->slots[idx].cutoff = false;
					return true;
				}
				*hit_cutoff = true;
			}
			return false;
		}
		idx = (idx + 1) & mask;
	}
	set->slots[idx].a = a;
	set->slots[idx].b = b;
	set->slots[idx].min_depth = depth;
	set->slots[idx].cutoff = false;
	set->count++;
	return true;
}

static void bw_pair_mark_cutoff(struct bw_pair_set *set, struct symbol *a,
				struct symbol *b)
{
	unsigned int mask = set->cap - 1;
	unsigned int idx = bw_pair_hash(a, b) & mask;

	while (set->slots[idx].a) {
		if (set->slots[idx].a == a && set->slots[idx].b == b) {
			set->slots[idx].cutoff = true;
			return;
		}
		idx = (idx + 1) & mask;
	}
}

static bool ptr_or_array_has_restricted(struct symbol *sym, int depth,
					struct bw_pair_set *vis,
					bool *hit_cutoff)
{
	int class = classify_type(sym, &sym);

	while (sym) {
		struct symbol *arg;

		if (depth++ >= 64) {
			*hit_cutoff = true;
			return false;
		}
		if (class & TYPE_RESTRICT)
			return true;
		if (sym->type == SYM_FN) {
			bool sub_cutoff = false;

			if (sym->kr_args && sym_extra_get(sym, kr_proto))
				sym = sym_extra_get(sym, kr_proto);
			if (!bw_pair_enter(vis, sym, NULL, depth, hit_cutoff))
				return false;
			if (ptr_or_array_has_restricted(sym->ctype.base_type,
							depth, vis,
							&sub_cutoff))
				return true;
			FOR_EACH_PTR(sym->arguments, arg) {
				struct symbol parg;
				struct symbol *carg = arg;

				if (sym->kr_args && carg) {
					parg = *carg;
					promote_kr_arg(&parg.ctype);
					carg = &parg;
				}
				if (ptr_or_array_has_restricted(carg, depth,
								vis,
								&sub_cutoff))
					return true;
			} END_FOR_EACH_PTR(arg);
			if (sub_cutoff) {
				bw_pair_mark_cutoff(vis, sym, NULL);
				*hit_cutoff = true;
			}
			return false;
		}
		if (sym->type != SYM_PTR && sym->type != SYM_ARRAY)
			break;
		class = classify_type(sym->ctype.base_type, &sym);
	}
	return false;
}

static int bitwise_ptr_mismatch_rec(struct symbol *ttype, struct symbol *stype,
				    int ptr_depth, bool allow_scalar, int depth,
				    struct bw_pair_set *pairs,
				    struct bw_pair_set *vis,
				    bool *hit_cutoff)
{
	struct symbol *t, *s;
	int tclass, sclass;

	if (depth > 64) {
		*hit_cutoff = true;
		return 0;
	}

	tclass = classify_type(ttype, &t);
	sclass = classify_type(stype, &s);

	for (;;) {
		if (!t || !s || t == s || same_restrict_type(t, s))
			return 0;
		if (ptr_depth == 0) {
			if ((tclass & TYPE_PTR) && (sclass & TYPE_PTR) &&
			    (t->type == SYM_PTR || s->type == SYM_PTR ||
			     (allow_scalar &&
			      (t->type == SYM_ARRAY || s->type == SYM_ARRAY)))) {
				if (t->type == SYM_PTR || t->type == SYM_ARRAY)
					tclass = classify_type(t->ctype.base_type, &t);
				if (s->type == SYM_PTR || s->type == SYM_ARRAY)
					sclass = classify_type(s->ctype.base_type, &s);
				ptr_depth = 1;
				allow_scalar = true;
				continue;
			}
			if (!allow_scalar)
				return 0;
		}
		if (ptr_depth > 0) {
			while (t && t->type == SYM_ARRAY)
				tclass = classify_type(t->ctype.base_type, &t);
			while (s && s->type == SYM_ARRAY)
				sclass = classify_type(s->ctype.base_type, &s);
		}
		if (!t || !s || t == s || same_restrict_type(t, s))
			return 0;
		if (t->type == SYM_PTR && s->type == SYM_PTR) {
			ptr_depth++;
			tclass = classify_type(t->ctype.base_type, &t);
			sclass = classify_type(s->ctype.base_type, &s);
			continue;
		}
		if (t->type == SYM_FN && s->type == SYM_FN) {
			struct symbol *ta, *sa;
			bool sub_cutoff = false;
			int r;

			if (t->kr_args && sym_extra_get(t, kr_proto))
				t = sym_extra_get(t, kr_proto);
			if (s->kr_args && sym_extra_get(s, kr_proto))
				s = sym_extra_get(s, kr_proto);
			if (!bw_pair_enter(pairs, t, s, depth, hit_cutoff))
				return 0;
			r = bitwise_ptr_mismatch_rec(t->ctype.base_type,
						     s->ctype.base_type,
						     0, true, depth + 1,
						     pairs, vis, &sub_cutoff);
			if (r)
				return r;
			PREPARE_PTR_LIST(s->arguments, sa);
			FOR_EACH_PTR(t->arguments, ta) {
				struct symbol pta, psa;
				struct symbol *cta = ta, *csa;

				if (t->kr_args && cta) {
					pta = *cta;
					promote_kr_arg(&pta.ctype);
					cta = &pta;
				}
				if (!sa) {
					if ((!s->no_proto || s->kr_args) &&
					    ptr_or_array_has_restricted(cta,
							depth + 1, vis,
							&sub_cutoff)) {
						r = 1;
						break;
					}
					continue;
				}
				csa = sa;
				if (s->kr_args && csa) {
					psa = *csa;
					promote_kr_arg(&psa.ctype);
					csa = &psa;
				}
				r = bitwise_ptr_mismatch_rec(cta, csa,
							     0, true, depth + 1,
							     pairs, vis,
							     &sub_cutoff);
				if (r)
					break;
				NEXT_PTR_LIST(sa);
			} END_FOR_EACH_PTR(ta);
			if (!r && (!t->no_proto || t->kr_args)) {
				while (sa) {
					struct symbol psa;
					struct symbol *csa = sa;

					if (s->kr_args && csa) {
						psa = *csa;
						promote_kr_arg(&psa.ctype);
						csa = &psa;
					}
					if (ptr_or_array_has_restricted(csa,
							depth + 1, vis,
							&sub_cutoff)) {
						r = -1;
						break;
					}
					NEXT_PTR_LIST(sa);
				}
			}
			FINISH_PTR_LIST(sa);
			if (!r && sub_cutoff) {
				bw_pair_mark_cutoff(pairs, t, s);
				*hit_cutoff = true;
			}
			return r;
		}
		if (t == &void_ctype || s == &void_ctype) {
			if (ptr_depth == 1)
				return 0;
			if (t == &void_ctype &&
			    ptr_or_array_has_restricted(s, depth, vis,
							hit_cutoff))
				return -1;
			if (s == &void_ctype &&
			    ptr_or_array_has_restricted(t, depth, vis,
							hit_cutoff))
				return 1;
			return 0;
		}
		if ((tclass & TYPE_RESTRICT) ||
		    ((tclass & TYPE_PTR) &&
		     ptr_or_array_has_restricted(t, depth, vis, hit_cutoff)))
			return 1;
		if ((sclass & TYPE_RESTRICT) ||
		    ((sclass & TYPE_PTR) &&
		     ptr_or_array_has_restricted(s, depth, vis, hit_cutoff)))
			return -1;
		return 0;
	}
}

static int bitwise_ptr_mismatch(struct symbol *ttype, struct symbol *stype,
				int ptr_depth, bool allow_scalar, int depth)
{
	struct bw_pair_set pairs, vis;
	bool hit_cutoff = false;
	int r;

	bw_pair_init(&pairs);
	bw_pair_init(&vis);
	r = bitwise_ptr_mismatch_rec(ttype, stype, ptr_depth, allow_scalar,
				     depth, &pairs, &vis, &hit_cutoff);
	bw_pair_free(&vis);
	bw_pair_free(&pairs);
	return r;
}

static struct symbol *evaluate_cast_expr(struct expression *expr,
					 bool suppress_warn, bool suppress_err)
{
	struct expression *source = expr->cast_expression;
	struct symbol *ctype;
	struct symbol *ttype, *stype;
	struct symbol *member;
	int tclass, sclass;
	struct ident *tas = NULL, *sas = NULL;

	if (!source)
		return NULL;

	/*
	 * Special case: a cast can be followed by an
	 * initializer, in which case we need to pass
	 * the type value down to that initializer rather
	 * than trying to evaluate it as an expression
	 * (cfr. compound literals: C99 & C11 6.5.2.5).
	 *
	 * A more complex case is when the initializer is
	 * dereferenced as part of a post-fix expression.
	 * We need to produce an expression that can be dereferenced.
	 */
	if (source->type == EXPR_INITIALIZER)
		return evaluate_compound_literal(expr, source);

	expr->cast_type = maybe_clone_tu0_preamble_type(expr->cast_type);
	ctype = examine_symbol_type(expr->cast_type);
	if (!unevaluated_expr_depth)
		freeze_vm_type_vlas(ctype, 0);
	ctype = unqualify_type(ctype);
	expr->ctype = ctype;
	expr->cast_type = ctype;

	{
		int saved_err = has_error;
		int saved_show_info = show_info;
		unsigned int saved_emitted = emitted_errors;

		if (suppress_warn)
			suppress_warnings++;
		if (suppress_err)
			suppress_replay_errors++;
		evaluate_expression(source);
		if (suppress_err) {
			suppress_replay_errors--;
			show_info = saved_show_info;
			if (emitted_errors == saved_emitted)
				has_error = (has_error & ~ERROR_CURR_PHASE) | saved_err;
			else
				has_error |= saved_err;
		}
		if (suppress_warn)
			suppress_warnings--;
	}
	degenerate(source);

	tclass = classify_type(ctype, &ttype);

	expr->flags = cast_flags(expr, source);

	/*
	 * You can always throw a value away by casting to
	 * "void" - that's an implicit "force". Note that
	 * the same is _not_ true of "void *".
	 */
	if (ttype == &void_ctype)
		goto out;

	stype = source->ctype;
	if (!stype) {
		expression_error(expr, "cast from unknown type");
		goto out;
	}
	sclass = classify_type(stype, &stype);

	if (expr->type == EXPR_FORCE_CAST)
		goto out;

	if (ttype == &nullptr_ctype) {
		if (stype != &nullptr_ctype && !is_null_pointer_constant(source))
			expression_error(expr, "conversion from '%s' to 'nullptr_t'",
					 show_typename(source->ctype));
		goto out;
	}
	if (stype == &nullptr_ctype) {
		if (!is_bool_underlying_type(ttype) && tclass != TYPE_PTR)
			expression_error(expr, "conversion from 'nullptr_t' to '%s'",
					 show_typename(ctype));
		else if (tclass & TYPE_RESTRICT)
			warning(expr->pos, "cast to %s", show_typename(ttype));
		goto out;
	}

	if (tclass & (TYPE_COMPOUND | TYPE_FN)) {
		/*
		 * Special case: cast to union type (GCC extension)
		 * The effect is similar to a compound literal except
		 * that the result is a rvalue.
		 */
		if ((member = find_member_type(ttype, stype))) {
			struct expression *item, *init;

			if (Wunion_cast)
				warning(expr->pos, "cast to union type");

			item = alloc_expression(source->pos, EXPR_IDENTIFIER);
			item->expr_ident = member->ident;
			item->ident_expression = source;

			init = alloc_expression(source->pos, EXPR_INITIALIZER);
			add_expression(&init->expr_list, item);

			// FIXME: this should be a rvalue
			evaluate_compound_literal(expr, init);
			return ctype;
		}

		warning(expr->pos, "cast to non-scalar");
	}

	if (sclass & TYPE_COMPOUND)
		warning(expr->pos, "cast from non-scalar");

	/* allowed cast unfouls */
	if (sclass & TYPE_FOULED)
		stype = unfoul(stype);

	if (!same_restrict_type(ttype, stype)) {
		if ((tclass & TYPE_RESTRICT) && restricted_value(source, ttype))
			warning(expr->pos, "cast to %s",
				show_typename(ttype));
		if (sclass & TYPE_RESTRICT) {
			if (is_bool_type(ttype)) {
				if (sclass & TYPE_FOULED)
					warning(expr->pos, "%s degrades to integer",
						show_typename(stype));
			} else {
				warning(expr->pos, "cast from %s",
					show_typename(stype));
			}
		}
	} else if ((sclass & TYPE_FOULED) && is_bool_underlying_type(ttype)) {
		warning(expr->pos, "%s degrades to integer",
			show_typename(stype));
	}

	if ((ttype == &ulong_ctype || ttype == uintptr_ctype) && !Wcast_from_as)
		tas = &bad_address_space;
	else if (tclass == TYPE_PTR) {
		if (ttype->ctype.base_type &&
		    ttype->ctype.base_type->type == SYM_ARRAY)
			ttype->ptr_cl_pointee = 1;
		examine_pointer_target(ttype);
		tas = ttype->ctype.as;
	}

	if ((stype == &ulong_ctype || stype == uintptr_ctype))
		sas = &bad_address_space;
	else if (sclass == TYPE_PTR) {
		examine_pointer_target(stype);
		sas = stype->ctype.as;
	}

	if (!tas && valid_as(sas))
		warning(expr->pos, "cast removes address space '%s' of expression", show_as(sas));
	if (valid_as(tas) && valid_as(sas) && tas != sas)
		warning(expr->pos, "cast between address spaces (%s -> %s)", show_as(sas), show_as(tas));
	if (valid_as(tas) && !sas &&
	    !is_null_pointer_constant(source) && Wcast_to_as)
		warning(expr->pos,
			"cast adds address space '%s' to expression", show_as(tas));

	if (!(ttype->ctype.modifiers & MOD_PTRINHERIT) && tclass == TYPE_PTR &&
	    !tas && (source->flags & CEF_ICE)) {
		if (ttype->ctype.base_type == &void_ctype) {
			if (is_zero_constant(source)) {
				/* NULL */
				expr_set_value(expr, 0);
				expr->ctype = &null_ctype;
				return expr->ctype;
			}
		}
	}

	if (is_bool_underlying_type(ttype))
		cast_to_bool(expr);

	// checks pointers to restricted
	if (Wbitwise_pointer) {
		int mismatch = bitwise_ptr_mismatch(ttype, stype, 0, false, 0);

		if (mismatch > 0)
			warning(expr->pos, "cast to %s", show_typename(ctype));
		else if (mismatch < 0)
			warning(expr->pos, "cast from %s",
				show_typename(source->ctype));
	}
out:
	return ctype;
}

static struct symbol *evaluate_cast(struct expression *expr)
{
	return evaluate_cast_expr(expr, false, false);
}

/*
 * Evaluate a call expression with a symbol. This
 * should expand inline functions, and evaluate
 * builtins.
 */
static int evaluate_symbol_call(struct expression *expr)
{
	struct expression *fn = expr->fn;
	struct symbol *ctype = fn->ctype;

	if (fn->type != EXPR_PREOP)
		return 0;

	if (ctype->op && ctype->op->evaluate)
		return ctype->op->evaluate(expr);

	return 0;
}

static struct symbol *evaluate_call(struct expression *expr)
{
	int args, fnargs;
	struct symbol *ctype, *sym;
	struct expression *fn = expr->fn;
	struct expression_list *arglist = expr->args;

	if (!evaluate_expression(fn))
		return NULL;
	sym = ctype = fn->ctype;
	{
		int depth = 0;

		while (ctype && ctype->type == SYM_NODE && depth++ < 64)
			ctype = ctype->ctype.base_type;
		if (ctype && ctype->type == SYM_PTR) {
			ctype = get_base_type(ctype);
			depth = 0;
			while (ctype && (ctype->type == SYM_NODE ||
					 ctype->type == SYM_TYPEOF ||
					 ctype->type == SYM_TYPEOF_UNQUAL) &&
			       depth++ < 64) {
				if (!ctype->examined)
					examine_symbol_type(ctype);
				if (ctype->type == SYM_NODE)
					ctype = ctype->ctype.base_type;
				else
					break;
			}
		}
	}

	if (!ctype || ctype->type != SYM_FN) {
		struct expression *arg;

		if (fn->ctype == &bad_ctype)
			return NULL;

		expression_error(expr, "not a function %s",
			     show_ident(sym->ident));
		/* do typechecking in arguments */
		FOR_EACH_PTR (arglist, arg) {
			evaluate_expression(arg);
		} END_FOR_EACH_PTR(arg);
		return NULL;
	}

	examine_fn_arguments(ctype);
	if (sym->type == SYM_NODE && fn->type == EXPR_PREOP &&
	    (sym->ctype.modifiers & MOD_INLINE) &&
	    !unevaluated_expr_depth)
		record_call_frames(sym);
        if (sym->type == SYM_NODE && fn->type == EXPR_PREOP &&
	    sym->op && sym->op->args) {
		if (!sym->op->args(expr))
			return NULL;
	} else {
		struct symbol *call_ctype =
			(ctype->kr_args && sym_extra_get(ctype, kr_proto)) ? sym_extra_get(ctype, kr_proto) :
							      ctype;

		if (call_ctype != ctype)
			examine_fn_arguments(call_ctype);
		if (!evaluate_fn_arguments(call_ctype->arguments, arglist,
					   call_ctype->kr_args))
			return NULL;
		args = expression_list_size(expr->args);
		fnargs = symbol_list_size(call_ctype->arguments);
		if (args < fnargs) {
			expression_error(expr,
				     "not enough arguments for function %s",
				     show_ident(sym->ident));
			return NULL;
		}
		if (args > fnargs && !call_ctype->variadic)
			expression_error(expr,
				     "too many arguments for function %s",
				     show_ident(sym->ident));
	}
	expr->ctype = ctype->ctype.base_type;
	if (ctype->typedef_alignment && expr->ctype &&
	    expr->ctype->type != SYM_ARRAY && expr->ctype->type != SYM_FN) {
		struct symbol *ret = examine_symbol_type(expr->ctype);

		while (ret && ret->type == SYM_NODE)
			ret = ret->ctype.base_type;
		if (ret) {
			struct symbol *node = alloc_symbol(expr->pos, SYM_NODE);

			node->ctype.base_type = ret;
			set_node_typedef_alignment(node,
						   ctype->typedef_alignment);
			node->ctype.modifiers |=
				(ret->ctype.modifiers & MOD_SIGNEDNESS);
			node->bit_size = ret->bit_size;
			node->bitint_width = ret->bitint_width;
			node->rank = ret->rank;
			node->examined = 1;
			expr->ctype = node;
		}
	}
	if (sym->type == SYM_NODE) {
		if (evaluate_symbol_call(expr))
			return expr->ctype;
	}
	return expr->ctype;
}

static struct symbol *evaluate_offsetof(struct expression *expr)
{
	struct expression *e = expr->down;
	struct symbol *ctype = expr->in;
	int class;

	if (expr->op == '.') {
		struct symbol *field;
		int offset = 0;
		if (!ctype) {
			expression_error(expr, "expected structure or union");
			return NULL;
		}
		ctype = maybe_clone_tu0_preamble_type(ctype);
		expr->in = ctype;
		unevaluated_expr_depth++;
		examine_symbol_type(ctype);
		unevaluated_expr_depth--;
		class = classify_type(ctype, &ctype);
		if (class != TYPE_COMPOUND) {
			expression_error(expr, "expected structure or union");
			return NULL;
		}
		if (!ctype->defined) {
			expression_error(expr, "offsetof of incomplete type '%s'",
					 show_typename(ctype));
			return NULL;
		}

		field = find_identifier(expr->ident, ctype->symbol_list, &offset);
		if (!field) {
			expression_error(expr, "unknown member");
			return NULL;
		}
		ctype = field;
		expr_set_value(expr, offset);
		expr->flags = CEF_SET_ICE;
		expr->ctype = size_t_ctype;
	} else {
		if (!ctype) {
			expression_error(expr, "expected structure or union");
			return NULL;
		}
		ctype = maybe_clone_tu0_preamble_type(ctype);
		expr->in = ctype;
		unevaluated_expr_depth++;
		examine_symbol_type(ctype);
		unevaluated_expr_depth--;
		class = classify_type(ctype, &ctype);
		if (class != (TYPE_COMPOUND | TYPE_PTR)) {
			expression_error(expr, "expected array");
			return NULL;
		}
		ctype = ctype->ctype.base_type;
		if (!expr->index) {
			expr_set_value(expr, 0);
			expr->flags = CEF_SET_ICE;
			expr->ctype = size_t_ctype;
		} else {
			struct expression *idx = expr->index, *m;
			struct symbol *i_type = evaluate_expression(idx);
			unsigned old_idx_flags;
			int i_class;

			if (!i_type)
				return NULL;
			if (ctype->bit_size < 0) {
				expression_error(expr, "offsetof of incomplete type '%s'",
						 show_typename(ctype));
				return NULL;
			}
			i_class = classify_type(i_type, &i_type);

			if (!is_int(i_class)) {
				expression_error(expr, "non-integer index");
				return NULL;
			}
			unrestrict(idx, i_class, &i_type);
			old_idx_flags = idx->flags;
			idx = cast_to(idx, size_t_ctype);
			idx->flags = old_idx_flags;
			m = alloc_const_expression(expr->pos,
						   bits_to_bytes(ctype->bit_size));
			m->ctype = size_t_ctype;
			m->flags = CEF_SET_INT;
			expr->type = EXPR_BINOP;
			expr->left = idx;
			expr->right = m;
			expr->op = '*';
			expr->ctype = size_t_ctype;
			expr->flags = m->flags & idx->flags & ~CEF_CONST_MASK;
		}
	}
	if (e) {
		struct expression *copy = __alloc_expression(0);
		*copy = *expr;
		if (e->type == EXPR_OFFSETOF)
			e->in = ctype;
		if (!evaluate_expression(e))
			return NULL;
		expr->type = EXPR_BINOP;
		expr->flags = e->flags & copy->flags & ~CEF_CONST_MASK;
		expr->op = '+';
		expr->ctype = size_t_ctype;
		expr->left = copy;
		expr->right = e;
	}
	return size_t_ctype;
}

static void check_label_declaration(struct position pos, struct symbol *label)
{
	switch (label->namespace) {
	case NS_LABEL:
		if (label->stmt)
			break;
		sparse_error(pos, "label '%s' was not declared", show_ident(label->ident));
		/* fallthrough */
	case NS_NONE:
		if (current_fn)
			current_fn->bogus_linear = 1;
	default:
		break;
	}
}

static int type_selection(struct symbol *ctrl, struct symbol *type)
{
	struct ctype c = { .base_type = ctrl };
	struct ctype t = { .base_type = type };

	return !type_difference(&c, &t, 0, 0);
}

static bool array_has_vla_size(const struct symbol *arr)
{
	struct readonly_probe_state state;
	struct expression *probe;

	if (arr->array_size_vla)
		return true;
	if (!arr->array_size)
		return false;
	if (arr->array_size->type == EXPR_VALUE)
		return !!(arr->array_size->taint & Taint_comma);

	probe = clone_probe_expr_readonly(arr->array_size);
	if (!probe)
		return true;

	begin_readonly_probe(&state);
	if (probe->ctype || evaluate_expression(probe))
		expand_expression_const_vla_probe(probe);
	end_readonly_probe(&state);
	return probe->type != EXPR_VALUE || !!(probe->taint & Taint_comma);
}

static struct symbol *evaluate_generic_selection(struct expression *expr)
{
	struct type_expression *map;
	struct expression *res;
	struct symbol source;
	struct symbol *ctrl;

	unevaluated_expr_depth++;
	ctrl = evaluate_expression(expr->control);
	unevaluated_expr_depth--;
	if (!ctrl) {
		expr->ctype = &bad_ctype;
		return NULL;
	}
	if (!(ctrl = degenerate(expr->control))) {
		expr->ctype = &bad_ctype;
		return NULL;
	}

	struct symbol *sel_ctrl = ctrl;

	if (ctrl->ctype.modifiers & (MOD_QUALIFIER|MOD_ATOMIC)) {
		source = *ctrl;
		source.ctype.modifiers &= ~(MOD_QUALIFIER|MOD_ATOMIC);
		sel_ctrl = &source;
	}
	for (map = expr->map; map; map = map->next) {
		struct symbol *stype = map->type;
		struct symbol *base;
		struct symbol *eval;

		unevaluated_expr_depth++;
		eval = evaluate_symbol(stype);
		unevaluated_expr_depth--;
		if (!eval)
			continue;

		base = stype->ctype.base_type;
		if (base && base->type == SYM_ARRAY) {
			bool is_vla = false;
			struct symbol *arr = base;
			while (arr && arr->type == SYM_ARRAY) {
				if (array_has_vla_size(arr)) {
					is_vla = true;
					break;
				}
				arr = arr->ctype.base_type;
				while (arr && arr->type == SYM_NODE)
					arr = arr->ctype.base_type;
			}
			if (is_vla) {
				sparse_error(stype->pos, "variable length array type in generic selection");
				continue;
			}
		}
		if (is_func_type(stype)) {
			sparse_error(stype->pos, "function type in generic selection");
			continue;
		}
		if (stype->bit_size < 0 || is_void_type(stype)) {
			sparse_error(stype->pos, "incomplete type in generic selection");
			continue;
		}
		if (!type_selection(sel_ctrl, stype))
			continue;

		res = map->expr;
		goto found;
	}
	res = expr->def;
	if (!res) {
		sparse_error(expr->pos, "no generic selection for '%s'", show_typename(ctrl));
		expr->ctype = &bad_ctype;
		return NULL;
	}

found:
	*expr = *res;
	expr->evaluating = 0;
	return evaluate_expression(expr);
}

static struct symbol *__evaluate_expression(struct expression *expr)
{

	switch (expr->type) {
	case EXPR_VALUE:
	case EXPR_FVALUE:
		expression_error(expr, "value expression without a type");
		return NULL;
	case EXPR_STRING:
		return evaluate_string(expr);
	case EXPR_SYMBOL:
		return evaluate_symbol_expression(expr);
	case EXPR_BINOP:
		evaluate_expression(expr->left);
		evaluate_expression(expr->right);
		if (!valid_subexpr_type(expr))
			return NULL;
		return evaluate_binop(expr);
	case EXPR_LOGICAL:
		return evaluate_logical(expr);
	case EXPR_COMMA:
		evaluate_expression(expr->left);
		if (!evaluate_expression(expr->right))
			return NULL;
		return evaluate_comma(expr);
	case EXPR_COMPARE:
		evaluate_expression(expr->left);
		evaluate_expression(expr->right);
		if (!valid_subexpr_type(expr))
			return NULL;
		return evaluate_compare(expr);
	case EXPR_ASSIGNMENT:
		evaluate_expression(expr->left);
		evaluate_expression(expr->right);
		if (!valid_subexpr_type(expr))
			return NULL;
		return evaluate_assignment(expr);
	case EXPR_PREOP:
		if (!evaluate_expression(expr->unop))
			return NULL;
		return evaluate_preop(expr);
	case EXPR_POSTOP:
		if (!evaluate_expression(expr->unop))
			return NULL;
		return evaluate_postop(expr);
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		return evaluate_cast(expr);
	case EXPR_SIZEOF:
		return evaluate_sizeof(expr);
	case EXPR_PTRSIZEOF:
		return evaluate_ptrsizeof(expr);
	case EXPR_ALIGNOF:
		return evaluate_alignof(expr);
	case EXPR_DEREF:
		return evaluate_member_dereference(expr);
	case EXPR_CALL:
		return evaluate_call(expr);
	case EXPR_SELECT:
	case EXPR_CONDITIONAL:
		return evaluate_conditional_expression(expr);
	case EXPR_STATEMENT:
		expr->ctype = evaluate_statement(expr->statement);
		return expr->ctype;

	case EXPR_LABEL:
		expr->ctype = &ptr_ctype;
		check_label_declaration(expr->pos, expr->label_symbol);
		return &ptr_ctype;

	case EXPR_TYPE:
		/* Evaluate the type of the symbol .. */
		unevaluated_expr_depth++;
		evaluate_symbol(expr->symbol);
		unevaluated_expr_depth--;
		/* .. but the type of the _expression_ is a "type" */
		expr->ctype = &type_ctype;
		return &type_ctype;

	case EXPR_OFFSETOF:
		return evaluate_offsetof(expr);

	case EXPR_GENERIC:
		return evaluate_generic_selection(expr);

	case EXPR_HAS_ATTRIBUTE:
		unevaluated_expr_depth++;
		if (expr->has_attr_expr) {
			struct expression *sub = expr->has_attr_expr;
			while (sub && sub->type == EXPR_PREOP && sub->op == '(')
				sub = sub->unop;
			if (sub && sub->type == EXPR_SYMBOL) {
				expr->has_attr_decl = true;
				evaluate_expression(expr->has_attr_expr);
			} else if (sub && sub->type == EXPR_DEREF) {
				struct symbol *dctype = evaluate_expression(sub->deref);
				if (dctype && sub->member) {
					int offset = 0;
					examine_symbol_type(dctype);
					if (dctype->type == SYM_NODE)
						dctype = dctype->ctype.base_type;
					if (dctype && (dctype->type == SYM_STRUCT ||
						       dctype->type == SYM_UNION)) {
						expr->has_attr_sym = find_identifier(
							sub->member, dctype->symbol_list, &offset);
						expr->has_attr_decl = true;
					}
				}
				evaluate_expression(expr->has_attr_expr);
			} else {
				evaluate_expression(expr->has_attr_expr);
			}
		}
		if (expr->has_attr_sym) {
			if (!expr->has_attr_decl)
				expr->has_attr_sym =
					maybe_clone_tu0_preamble_type(expr->has_attr_sym);
			else if (!expr->has_attr_sym->examined)
				clone_tu0_preamble_symbol_type(expr->has_attr_sym);
			examine_symbol_type(expr->has_attr_sym);
		}
		unevaluated_expr_depth--;
		expr->ctype = &int_ctype;
		expr->flags = CEF_SET_ICE;
		return &int_ctype;

	/* These can not exist as stand-alone expressions */
	case EXPR_INITIALIZER:
	case EXPR_IDENTIFIER:
	case EXPR_INDEX:
	case EXPR_POS:
		expression_error(expr, "internal front-end error: initializer in expression");
		return NULL;
	case EXPR_SLICE:
		expression_error(expr, "internal front-end error: SLICE re-evaluated");
		return NULL;
	}
	return NULL;
}

static enum ast_walk_action reeval_pending_expr_cb(struct ast_walker *w,
						   struct expression *expr,
						   int depth)
{
	if (depth > 0) {
		if (!expr->ctype && expr->type != EXPR_INITIALIZER &&
		    expr->type != EXPR_POS && expr->type != EXPR_IDENTIFIER &&
		    expr->type != EXPR_INDEX) {
			evaluate_expression(expr);
			return AST_WALK_SKIP;
		}
		if (!expr->needs_reeval)
			return AST_WALK_SKIP;
	}
	expr->needs_reeval = 0;

	switch (expr->type) {
	case EXPR_SYMBOL:
		if (expr->symbol && !expr->symbol->ident &&
		    expr->symbol->initializer) {
			if (!expr->symbol->evaluated)
				evaluate_symbol(expr->symbol);
			else
				reevaluate_child(expr->symbol->initializer);
		}
		return AST_WALK_SKIP;
	case EXPR_SIZEOF:
	case EXPR_PTRSIZEOF:
	case EXPR_ALIGNOF:
		unevaluated_expr_depth++;
		ast_walk_expr(w, expr->cast_expression, depth + 1);
		unevaluated_expr_depth--;
		return AST_WALK_SKIP;
	case EXPR_STATEMENT:
		evaluate_statement(expr->statement);
		return AST_WALK_SKIP;
	case EXPR_CALL: {
		bool uneval = is_uneval_builtin_call(expr);
		struct expression *arg;

		ast_walk_expr(w, expr->fn, depth + 1);
		if (uneval)
			unevaluated_expr_depth++;
		FOR_EACH_PTR(expr->args, arg) {
			ast_walk_expr(w, arg, depth + 1);
		} END_FOR_EACH_PTR(arg);
		if (uneval)
			unevaluated_expr_depth--;
		return AST_WALK_SKIP;
	}
	case EXPR_OFFSETOF:
		unevaluated_expr_depth++;
		ast_walk_expr(w, expr->down, depth + 1);
		if (expr->op != '.')
			ast_walk_expr(w, expr->index, depth + 1);
		unevaluated_expr_depth--;
		return AST_WALK_SKIP;
	case EXPR_HAS_ATTRIBUTE:
		unevaluated_expr_depth++;
		ast_walk_expr(w, expr->has_attr_expr, depth + 1);
		unevaluated_expr_depth--;
		return AST_WALK_SKIP;
	default:
		return AST_WALK_CONTINUE;
	}
}

static void reevaluate_pending_calls(struct expression *expr)
{
	struct ast_walker w = {
		.expr = reeval_pending_expr_cb,
	};

	ast_walk_expr(&w, expr, 0);
}

static void reevaluate_child(struct expression *e)
{
	if (!e)
		return;
	if (!e->ctype && e->type != EXPR_INITIALIZER &&
	    e->type != EXPR_POS && e->type != EXPR_IDENTIFIER &&
	    e->type != EXPR_INDEX)
		evaluate_expression(e);
	else if (e->needs_reeval)
		reevaluate_pending_calls(e);
}

struct symbol *evaluate_expression(struct expression *expr)
{
	struct symbol *ctype;

	if (!expr)
		return NULL;
	if (expr->ctype) {
		if (expr->type == EXPR_VALUE && expr->enum_sym &&
		    expr->enum_sym->initializer &&
		    expr->enum_sym->initializer->ctype &&
		    is_restricted_type(expr->enum_sym->initializer->ctype) &&
		    !is_restricted_type(expr->ctype) &&
		    !is_fouled_type(expr->ctype))
			expr->ctype = expr->enum_sym->initializer->ctype;
		if (expr->type == EXPR_VALUE &&
		    (expr->ctype->type == SYM_RESTRICT ||
		     expr->ctype->type == SYM_FOULED ||
		     expr->ctype->type == SYM_ENUM)) {
			if ((input_stream_tu_gen > 0 ||
			     first_file_stream != INT_MAX) &&
			    in_preamble(expr->ctype) &&
			    preamble_type_has_typeof(expr->ctype, 0))
				expr->ctype =
					clone_preamble_typeof_type(expr->ctype);
			if (sym_will_reexamine(expr->ctype))
				examine_symbol_type(expr->ctype);
			if (expr->ctype->type == SYM_NODE &&
			    !expr->ctype->ident &&
			    expr->ctype->ctype.base_type)
				expr->ctype = expr->ctype->ctype.base_type;
		}
		if (expr->needs_reeval)
			reevaluate_pending_calls(expr);
		return expr->ctype;
	}
	if (expr->evaluating)
		return NULL;
	expr->needs_reeval = 0;
	expr->evaluating = 1;
	ctype = __evaluate_expression(expr);
	expr->evaluating = 0;
	return ctype;
}

static void propagate_typedef_users(struct symbol *sym);

static bool check_duplicate_pair(struct symbol *sym, struct symbol *next,
				 int *initialized)
{
	unsigned long ignore = 0;
	const char *typediff;

	if (initialized && *initialized && next->initializer) {
		sparse_error(sym->pos,
			     "symbol '%s' has multiple initializers (originally initialized at %s:%d)",
			     show_ident(sym->ident),
			     stream_name(next->pos.stream), next->pos.line);
		/* Only warn once */
		*initialized = 0;
	}
	/*
	 * Function attributes like pure, const and noreturn may be added by
	 * any declaration of a function. Since a declaration inherits these
	 * attributes from earlier declarations, only a later declaration can
	 * have more of them. Do not report that, while keeping checks strict
	 * for typedefs and non-functions.
	 */
	if (sym->namespace != NS_TYPEDEF &&
	    sym->ctype.base_type && sym->ctype.base_type->type == SYM_FN)
		ignore = MOD_FUN_ATTR;
	typediff = type_difference(&sym->ctype, &next->ctype, ignore, ignore);
	if (typediff) {
		sparse_error(sym->pos,
			     "symbol '%s' redeclared with different type (%s):",
			     show_ident(sym->ident), typediff);
		info(sym->pos, "   %s", show_typename(sym));
		info(next->pos, "note: previously declared as:");
		info(next->pos, "   %s", show_typename(next));
		return false;
	}
	return true;
}

/*
 * Check @sym against earlier declarations of the same symbol. Skip the
 * declarations from earlier translation units if @same_tu_only is set.
 */
static void __check_duplicates(struct symbol *sym, bool same_tu_only)
{
	int declared = 0;
	struct symbol *next = sym;
	int initialized = sym->initializer != NULL;

	while ((next = next->same_symbol) != NULL) {
		if (same_tu_only && in_earlier_translation_unit(next))
			continue;
		if (!next->evaluated && type_is_context_dependent(next) &&
		    sym->namespace != NS_TYPEDEF &&
		    (same_tu_only ||
		     (next->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN)) == MOD_EXTERN))
			continue;
		if (next->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN)) {
			evaluate_symbol(next);
		} else {
			if (next->namespace == NS_TYPEDEF)
				refresh_preamble_fn_sig(next);
			examine_symbol_type(next);
		}
		/* A declaration at block scope is not a prior declaration. */
		if (next->ctype.modifiers & MOD_TOPLEVEL)
			declared++;
		if (!check_duplicate_pair(sym, next, &initialized))
			return;
	}
	if (sym->namespace == NS_TYPEDEF &&
	    sym->ctype.base_type) {
		examine_symbol_type(sym);
		inherit_composite_prototype(sym, sym->ctype.base_type);
		propagate_typedef_users(sym);
	}
	/* Only definitions must have been declared before. */
	if (!declared && !same_tu_only) {
		unsigned long mod = sym->ctype.modifiers;
		if (mod & (MOD_STATIC | MOD_REGISTER | MOD_EXT_VISIBLE))
			return;
		if (sym->ctype.base_type && sym->ctype.base_type->type == SYM_FN &&
		    !sym->ctype.base_type->stmt && !sym->ctype.base_type->inline_stmt)
			return;
		if (sym->explicit_extern && !is_current_tu_promoted_extern_def(sym) &&
		    sym->ctype.base_type && sym->ctype.base_type->type == SYM_FN &&
		    (mod & (MOD_GNU_INLINE | MOD_INLINE)) == (MOD_GNU_INLINE | MOD_INLINE))
			return;
		if (!(mod & MOD_TOPLEVEL))
			return;
		if (!Wdecl)
			return;
		if (sym->ident == &main_ident)
			return;
		warning(sym->pos, "symbol '%s' was not declared. Should it be static?", show_ident(sym->ident));
	}
}

void check_duplicates(struct symbol *sym)
{
	__check_duplicates(sym, false);
}

static void evaluate_cleanup(struct symbol *sym)
{
	struct expression *var_expr, *addr_expr, *fn_expr, *call;

	if (!sym_extra_get(sym, cleanup) || sym_extra_get(sym, cleanup)->type != EXPR_SYMBOL)
		return;

	if (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC | MOD_EXTERN)) {
		sparse_error(sym->pos, "cleanup attribute may only be applied to local variables");
		sym_extra_set(sym, cleanup, NULL);
		return;
	}

	var_expr = alloc_expression(sym->pos, EXPR_SYMBOL);
	var_expr->symbol = sym;
	var_expr->symbol_name = sym->ident;
	evaluate_expression(var_expr);

	addr_expr = alloc_expression(sym->pos, EXPR_PREOP);
	addr_expr->op = '&';
	addr_expr->unop = var_expr;
	evaluate_expression(addr_expr);

	fn_expr = alloc_expression(sym_extra_get(sym, cleanup)->pos, EXPR_SYMBOL);
	fn_expr->symbol = sym_extra_get(sym, cleanup)->symbol;
	fn_expr->symbol_name = sym_extra_get(sym, cleanup)->symbol_name;

	call = alloc_expression(sym->pos, EXPR_CALL);
	call->fn = fn_expr;
	add_expression(&call->args, addr_expr);
	evaluate_call(call);

	sym_extra_set(sym, cleanup, call);
}

static bool check_constexpr_vm_type(struct symbol *type,
				    const struct sym_visit_frame *active)
{
	while (type) {
		type = examine_symbol_type(type);
		if (!type)
			return false;
		switch (type->type) {
		case SYM_NODE:
		case SYM_PTR:
			type = type->ctype.base_type;
			continue;
		case SYM_ARRAY:
			if (array_has_vla_size(type))
				return true;
			type = type->ctype.base_type;
			continue;
		case SYM_STRUCT:
		case SYM_UNION: {
			struct sym_visit_frame frame;
			struct symbol *m;

			if (sym_visit_active(active, type))
				return false;
			frame.sym = type;
			frame.prev = active;
			FOR_EACH_PTR(type->symbol_list, m) {
				if (check_constexpr_vm_type(m, &frame))
					return true;
			} END_FOR_EACH_PTR(m);
			return false;
		}
		default:
			return false;
		}
	}
	return false;
}

static bool has_invalid_constexpr_qualifiers(struct symbol *type,
					const struct sym_visit_frame *active)
{
	while (type) {
		switch (type->type) {
		case SYM_PTR:
		case SYM_FN:
			/*
			 * On SYM_PTR, ctype.modifiers holds the pointee's
			 * qualifiers, not the pointer object's qualifiers.
			 */
			return false;
		case SYM_NODE:
		case SYM_ARRAY:
			if (type->ctype.modifiers &
			    (MOD_VOLATILE | MOD_ATOMIC | MOD_RESTRICT))
				return true;
			type = type->ctype.base_type;
			continue;
		case SYM_STRUCT:
		case SYM_UNION: {
			struct sym_visit_frame frame;
			struct symbol *m;

			if (type->ctype.modifiers &
			    (MOD_VOLATILE | MOD_ATOMIC | MOD_RESTRICT))
				return true;
			/* Do not recurse forever into cyclic types. */
			if (sym_visit_active(active, type))
				return false;
			frame.sym = type;
			frame.prev = active;
			FOR_EACH_PTR(type->symbol_list, m) {
				if (has_invalid_constexpr_qualifiers(m, &frame))
					return true;
			} END_FOR_EACH_PTR(m);
			return false;
		}
		default:
			return (type->ctype.modifiers &
				(MOD_VOLATILE | MOD_ATOMIC | MOD_RESTRICT)) != 0;
		}
	}
	return false;
}

bool deferring_duplicate_checks;
unsigned int unevaluated_expr_depth;
unsigned int expand_uneval_depth;
bool late_replay_active;
unsigned int vla_freeze_capture_depth;
struct symbol_list **vla_freeze_capture_list;


/*
 * State saved by begin_eval_pass() and restored by end_eval_pass() around an
 * evaluation pass that runs after evaluate_symbol_list() has finished.
 */
struct eval_pass_state {
	struct symbol_list *saved_used;
	int saved_has_error;
	int saved_show_info;
};

/*
 * Save translation_unit_used_list, has_error, and show_info. A pass that
 * evaluates symbols that must be expanded and linearized adds these to
 * state->saved_used.
 */
static void begin_eval_pass(struct eval_pass_state *state)
{
	state->saved_used = translation_unit_used_list;
	state->saved_has_error = has_error;
	state->saved_show_info = show_info;
}

static void end_eval_pass(struct eval_pass_state *state)
{
	translation_unit_used_list = state->saved_used;
	/*
	 * Whether or not warnings are reported while expanding and
	 * linearizing must not depend on errors reported by this pass.
	 */
	has_error = state->saved_has_error;
	show_info = state->saved_show_info;
}

static struct symbol *evaluate_symbol_isolated(struct symbol *def)
{
	struct access_frame_state saved;
	int saved_has_error = has_error;
	int saved_show_info = show_info;
	struct symbol *ret;

	isolate_access_frames(&saved);
	clear_curr_phase_error();
	ret = evaluate_symbol(def);
	has_error = saved_has_error;
	show_info = saved_show_info;
	restore_access_frames(&saved);
	return ret;
}

static bool sym_in_list(struct symbol_list *list, struct symbol *sym)
{
	struct symbol *s;

	FOR_EACH_PTR(list, s) {
		if (s == sym)
			return true;
	} END_FOR_EACH_PTR(s);
	return false;
}

static bool has_non_preamble_callee(struct symbol *sym,
				    struct symbol_list **visited, int depth,
				    unsigned int eval_tag_gen)
{
	struct symbol *s;
	unsigned int cur_tag_gen;

	if (!sym || depth > 64)
		return false;
	cur_tag_gen = sym->evaluated ? sym->evaluated_tag_gen : eval_tag_gen;
	if ((sym->ctype.modifiers & MOD_INLINE) &&
	    cur_tag_gen != tag_def_gen &&
	    fn_inline_uses_tu_types(sym, cur_tag_gen))
		return true;
	FOR_EACH_PTR(sym_extra_get(sym, called_syms), s) {
		struct symbol *def;

		def = s ? current_tu_definition(s) : NULL;
		if (!s || !((s->ctype.modifiers |
			     (def ? def->ctype.modifiers : 0)) & MOD_INLINE))
			continue;
		if (!def || !in_preamble(def))
			return true;
		if (sym_in_list(*visited, def))
			continue;
		add_symbol(visited, def);
		if (has_non_preamble_callee(s, visited, depth + 1,
					    cur_tag_gen) ||
		    (def != s &&
		     has_non_preamble_callee(def, visited, depth + 1,
					     cur_tag_gen)))
			return true;
	} END_FOR_EACH_PTR(s);
	FOR_EACH_PTR(sym_extra_get(sym, accessed_syms), s) {
		struct symbol *def;

		if (!s)
			continue;
		def = current_tu_definition(s);
		if (s->ctype.modifiers & MOD_STATIC) {
			if (def && !in_preamble(def))
				return true;
			if (in_preamble(s) && s->ident) {
				struct symbol *p;

				for (p = s->ident->symbols; p; p = p->next_id) {
					struct symbol *q;

					if (p->namespace != NS_SYMBOL ||
					    in_preamble(p) ||
					    in_earlier_translation_unit(p))
						continue;
					for (q = p->same_symbol; q; q = q->same_symbol) {
						if (q == s)
							return true;
					}
				}
			}
		}
		if (!((s->ctype.modifiers |
		       (def ? def->ctype.modifiers : 0)) & MOD_INLINE))
			continue;
		if (!def || !in_preamble(def))
			continue;
		if (sym_in_list(*visited, def))
			continue;
		add_symbol(visited, def);
		if (has_non_preamble_callee(s, visited, depth + 1,
					    cur_tag_gen) ||
		    (def != s &&
		     has_non_preamble_callee(def, visited, depth + 1,
					     cur_tag_gen)))
			return true;
	} END_FOR_EACH_PTR(s);
	return false;
}

/*
 * Whether @sym is a non-static external definition from the -include preamble
 * that has already been evaluated and emitted for an earlier translation unit.
 * Since all translation units of a single invocation share the preamble, such
 * a definition must be emitted only once per invocation.
 */
static bool is_emitted_preamble_extern_def(const struct symbol *sym)
{
	const struct symbol *s;

	if (!input_stream_tu_gen || !in_preamble(sym) ||
	    (sym->ctype.modifiers & MOD_STATIC) || !sym->evaluated)
		return false;
	if (!sym->preamble_extern_emitted &&
	    !(sym->definition && sym->definition->preamble_extern_emitted))
		return false;
	if (sym->extern_def)
		return true;
	if (!sym->ident)
		return false;
	for (s = sym->ident->symbols; s; s = s->next_id) {
		if (s->namespace == NS_SYMBOL &&
		    in_earlier_translation_unit(s) && s->extern_def &&
		    in_decl_chain(s, sym))
			return true;
	}
	return false;
}

static struct symbol *preamble_inline_reuninline_target(struct symbol *sym)
{
	struct symbol *def, *target, *base_type;
	struct symbol_list *visited = NULL;
	bool needs;

	if (!sym || !in_preamble(sym) || !sym->evaluated)
		return NULL;
	def = current_tu_definition(sym);
	target = (def && in_preamble(def)) ? def : sym;
	base_type = target->ctype.base_type;
	if (!base_type || base_type->type != SYM_FN || !base_type->inline_stmt)
		return NULL;
	if (is_emitted_preamble_extern_def(target))
		return NULL;
	if (!target->extern_def && is_current_tu_promoted_extern_def(target))
		return target;
	if (!base_type->stmt && (target->ctype.modifiers & MOD_STATIC))
		return target;
	add_symbol(&visited, target);
	needs = has_non_preamble_callee(sym, &visited, 0,
					target->evaluated_tag_gen) ||
		(target != sym &&
		 has_non_preamble_callee(target, &visited, 0,
					 target->evaluated_tag_gen));
	free_ptr_list(&visited);
	return needs ? target : NULL;
}

/*
 * Instantiate the body of the inline function @sym again from its inline
 * statement, e.g. to emit a separate copy of a preamble static inline
 * function for each translation unit.
 */
void reuninline_preamble_symbol(struct symbol *sym)
{
	struct access_frame_state saved;
	struct symbol *base_type, *curr;
	unsigned int saved_expanding;
	bool tag_changed = sym->evaluated && sym->evaluated_tag_gen != tag_def_gen;

	refresh_preamble_fn_sig(sym);
	examine_symbol_type(sym);
	base_type = get_base_type(sym);
	if (!base_type || base_type->type != SYM_FN || !base_type->inline_stmt)
		return;
	base_type = inherit_composite_prototype(sym, base_type);

	isolate_access_frames(&saved);

	curr = current_fn;
	saved_expanding = base_type->expanding;
	current_fn = sym;
	base_type->expanding = 1;
	base_type->stmt = NULL;
	sym_extra_set(sym, ep, NULL);
	sym->reuninline_tag_changed = tag_changed;
	sym->bogus_linear = 0;
	examine_fn_arguments(base_type);
	uninline(sym);
	if (base_type->stmt)
		evaluate_statement(base_type->stmt);
	sym->evaluated_tag_gen = tag_def_gen;
	base_type->expanding = saved_expanding;
	current_fn = curr;

	restore_access_frames(&saved);
}

static bool is_preamble_inline_def(const struct symbol *sym)
{
	const struct symbol *base = sym ? sym->ctype.base_type : NULL;

	return sym && in_preamble(sym) && base && base->type == SYM_FN &&
	       base->inline_stmt && !base->stmt;
}

static void evaluate_symbol_decl_checks(struct symbol *sym,
					struct symbol *base_type)
{
	bool warn_sup = eval_warnings_suppressed() ||
			(has_error && !Wsparse_error);
	bool err_sup = suppress_errors != 0;
	int err_before = has_error & ERROR_CURR_PHASE;
	bool check_constexpr = (sym->ctype.modifiers & MOD_CONSTEXPR) &&
			       base_type->type != SYM_FN &&
			       sym->namespace != NS_TYPEDEF;

	if ((warn_sup || err_sup ||
	     (in_preamble(sym) && (sym->ctype.modifiers & (MOD_STATIC | MOD_TLS)) &&
	      !sym->inline_clone)) &&
	    sym->initializer && !sym_extra_get(sym, raw_initializer))
		sym_extra_set(sym, raw_initializer, clone_probe_expr_replay(sym->initializer));

	if (check_constexpr) {
		if (check_constexpr_vm_type(sym, NULL))
			sparse_error(
				sym->pos,
				"constexpr variable '%s' cannot have variably modified type",
				show_ident(sym->ident));
		if (has_invalid_constexpr_qualifiers(sym, NULL))
			sparse_error(
				sym->pos,
				"constexpr variable '%s' cannot have volatile, atomic, or restrict type",
				show_ident(sym->ident));
	}

	/* Evaluate the initializers */
	if (sym->initializer) {
		bool mark_underspec = sym->c23_auto ||
				      (sym->ctype.modifiers & MOD_CONSTEXPR);
		unsigned int saved_expanding = sym->expanding;
		if (mark_underspec)
			sym->underspecified = 1;
		sym->expanding = 1;
		evaluate_initializer(sym, &sym->initializer);
		if (sym->uneval_decl)
			refreeze_uneval_expr(sym->initializer, 0);
		sym->expanding = saved_expanding;
		sym->init_expanded = 0;
		sym->init_has_wide_cast = 0;
		sym_extra_set(sym, probe_initializer, NULL);
		sym_extra_set(sym, folded_initializer, NULL);
		if (mark_underspec)
			sym->underspecified = 0;
	}

	if (sym->initializer || check_constexpr) {
		if (err_sup)
			sym->suppressed_eval_err = 1;
		if (warn_sup)
			sym->suppressed_eval_warn = 1;
	}
	(void)err_before;
}

struct symbol *evaluate_symbol(struct symbol *sym)
{
	struct access_frame frame, call_frame;
	struct symbol *base_type;

	if (!sym)
		return sym;
	if (sym->evaluated) {
		refresh_preamble_fn_sig(sym);
		examine_symbol_type(sym);
		base_type = get_base_type(sym);
		if (base_type)
			base_type = inherit_composite_prototype(sym, base_type);
		if (base_type &&
		    ((sym->suppressed_eval_warn && !eval_warnings_suppressed() &&
		      !(has_error && !Wsparse_error)) ||
		     (sym->suppressed_eval_err && !suppress_errors))) {
			bool err_ready = sym->suppressed_eval_err &&
					 !suppress_errors;
			bool warn_ready = sym->suppressed_eval_warn &&
					  !eval_warnings_suppressed() &&
					  !(has_error && !Wsparse_error);
			bool err_was_sup = sym->suppressed_eval_err;
			unsigned int saved_replay = suppress_replay_errors;
			unsigned int saved_emitted = emitted_errors;
			int saved_err = has_error;
			int saved_show_info = show_info;

			if (err_ready)
				sym->suppressed_eval_err = 0;
			if (warn_ready)
				sym->suppressed_eval_warn = 0;
			if (!sym->initializer || sym_extra_get(sym, raw_initializer) ||
			    sym->initializer->type != EXPR_INITIALIZER) {
				if (sym_extra_get(sym, raw_initializer)) {
					struct expression *cloned =
						clone_probe_expr_replay(sym_extra_get(sym, raw_initializer));

					if (cloned)
						sym->initializer = cloned;
				}
				suppress_replay_errors = err_was_sup ? 0 :
							 saved_replay + 1;
				if (!err_was_sup) {
					has_error &= ~ERROR_CURR_PHASE;
					show_info = 0;
				}
				evaluate_symbol_decl_checks(sym, base_type);
				suppress_replay_errors = saved_replay;
				if (!err_was_sup) {
					show_info = saved_show_info;
					if (emitted_errors == saved_emitted)
						has_error = (has_error & ~ERROR_CURR_PHASE) | saved_err;
					else
						has_error |= saved_err;
				}
			}
		}
		if (sym->initializer && sym->initializer->needs_reeval)
			reevaluate_child(sym->initializer);
		if (sym->uneval_decl && sym->initializer) {
			if (sym->initializer->type == EXPR_INITIALIZER)
				freeze_or_capture_symbol(sym);
			refreeze_uneval_expr(sym->initializer, 0);
		}
		if (base_type && base_type->type == SYM_FN) {
			struct symbol *arg;

			FOR_EACH_PTR(base_type->arguments, arg) {
				examine_symbol_type(arg);
				if (sym_extra_get(arg, decayed_array)) {
					examine_symbol_type(sym_extra_get(arg, decayed_array));
					if (!unevaluated_expr_depth)
						freeze_vm_type_vlas(sym_extra_get(arg, decayed_array), 0);
				}
			} END_FOR_EACH_PTR(arg);
		}
		if (!unevaluated_expr_depth && sym_extra_get(sym, decayed_array)) {
			examine_symbol_type(sym_extra_get(sym, decayed_array));
			freeze_vm_type_vlas(sym_extra_get(sym, decayed_array), 0);
		}
		if (!deferring_duplicate_checks) {
			struct symbol *s;

			FOR_EACH_PTR(sym_extra_get(sym, accessed_syms), s) {
				access_symbol(s);
			} END_FOR_EACH_PTR(s);
			if (in_preamble(sym)) {
				FOR_EACH_PTR(sym_extra_get(sym, called_syms), s) {
					replay_called_symbol(s);
				} END_FOR_EACH_PTR(s);
			}
			struct symbol *def = current_tu_definition(sym);

			if (def && def != sym &&
			    !in_earlier_translation_unit(def)) {
				bool did_expand = false;

				if (!def->evaluated) {
					base_type = get_base_type(sym);
					if (base_type &&
					    base_type->type == SYM_FN) {
						evaluate_symbol_isolated(def);
						/*
						 * A definition queued by access_symbol() is
						 * expanded by the caller of sparse().
						 */
						if (!in_preamble(def) && !def->accessed) {
							struct access_frame_state saved;

							isolate_access_frames(&saved);
							expand_symbol(def);
							restore_access_frames(&saved);
							did_expand = true;
						}
					}
				}
				if (!in_preamble(def)) {
					struct access_frame_state saved;

					isolate_access_frames(&saved);
					FOR_EACH_PTR(sym_extra_get(def, accessed_syms), s) {
						access_symbol(s);
					} END_FOR_EACH_PTR(s);
					if (!did_expand) {
						FOR_EACH_PTR(sym_extra_get(def, called_syms), s) {
							replay_called_symbol(s);
						} END_FOR_EACH_PTR(s);
					}
					restore_access_frames(&saved);
				} else {
					FOR_EACH_PTR(sym_extra_get(def, accessed_syms), s) {
						access_symbol(s);
					} END_FOR_EACH_PTR(s);
					FOR_EACH_PTR(sym_extra_get(def, called_syms), s) {
						replay_called_symbol(s);
					} END_FOR_EACH_PTR(s);
				}
			}
		} else {
			struct symbol *s;

			FOR_EACH_PTR(sym_extra_get(sym, accessed_syms), s) {
				record_access_frames(s);
			} END_FOR_EACH_PTR(s);
			FOR_EACH_PTR(sym_extra_get(sym, called_syms), s) {
				record_call_frames(s);
			} END_FOR_EACH_PTR(s);
		}
		return sym;
	}
	if (deferring_duplicate_checks && is_preamble_inline_def(sym)) {
		refresh_preamble_fn_sig(sym);
		sym = examine_symbol_type(sym);
		base_type = get_base_type(sym);
		if (base_type && base_type->type == SYM_FN)
			examine_fn_arguments(base_type);
		return base_type;
	}
	sym->evaluated = 1;
	sym->evaluated_tag_gen = tag_def_gen;

	push_eval_access_frame(&frame, sym);
	push_eval_call_frame(&call_frame, sym);

	refresh_preamble_fn_sig(sym);
	clone_tu0_preamble_symbol_type(sym);
	sym = examine_symbol_type(sym);
	base_type = get_base_type(sym);
	if (!base_type) {
		pop_eval_call_frame(&call_frame, sym);
		pop_eval_access_frame(&frame, sym);
		return NULL;
	}
	base_type = inherit_composite_prototype(sym, base_type);

	if (!unevaluated_expr_depth) {
		if (sym_extra_get(sym, decayed_array)) {
			examine_symbol_type(sym_extra_get(sym, decayed_array));
			freeze_vm_type_vlas(sym_extra_get(sym, decayed_array), 0);
		}
		freeze_vm_type_vlas(base_type, 0);
	}

	evaluate_symbol_decl_checks(sym, base_type);

	if (sym_extra_get(sym, cleanup))
		evaluate_cleanup(sym);

	/* And finally, evaluate the body of the symbol too */
	if (base_type->type == SYM_FN) {
		struct symbol *curr = current_fn;
		struct symbol *def = current_tu_definition(sym);

		if (def && def != sym) {
			examine_fn_arguments(base_type);
			if (!input_stream_tu_gen && first_file_stream != INT_MAX)
				save_preamble_tu0_sig(sym);
			pop_eval_call_frame(&call_frame, sym);
			pop_eval_access_frame(&frame, sym);
			if (in_earlier_translation_unit(def) ||
			    (deferring_duplicate_checks &&
			     is_preamble_inline_def(def)))
				return base_type;
			return evaluate_symbol_isolated(def);
		}

		unsigned int saved_expanding = base_type->expanding;

		current_fn = sym;

		base_type->expanding = 1;
		examine_fn_arguments(base_type);
		if (!base_type->stmt && base_type->inline_stmt && sym->definition)
			uninline(sym);
		if (base_type->stmt)
			evaluate_statement(base_type->stmt);
		sym->evaluated_tag_gen = tag_def_gen;
		base_type->expanding = saved_expanding;

		current_fn = curr;
	}

	if (!input_stream_tu_gen && first_file_stream != INT_MAX)
		save_preamble_tu0_sig(sym);

	pop_eval_call_frame(&call_frame, sym);
	pop_eval_access_frame(&frame, sym);
	return base_type;
}

static struct symbol_list *deferred_duplicate_checks;
static bool deferred_duplicate_checks_done;
static struct symbol *resolving_pending_for;
static struct symbol_list *promoted_inline_defs;

void queue_promoted_inline_def(struct symbol *sym)
{
	if (!sym || sym_in_list(promoted_inline_defs, sym))
		return;
	add_symbol(&promoted_inline_defs, sym);
}

/*
 * Called before parsing a translation unit. Keep the inline definitions
 * promoted while parsing the -include preamble such that these are evaluated
 * and emitted once, together with the first translation unit.
 */
void clear_promoted_inline_defs(void)
{
	if (input_stream_tu_gen)
		free_ptr_list(&promoted_inline_defs);
}

static bool has_same_tu_prev(const struct symbol *sym);
static void check_one_deferred_duplicate(struct symbol *sym);

/*
 * Check @sym against earlier declarations of the same symbol once parsing
 * has finished. Used for declarations that are not added to the symbol
 * list of the translation unit, e.g. 'extern int x;'.
 */
void defer_check_duplicates(struct symbol *sym)
{
	struct symbol *s;

	if (sym == resolving_pending_for)
		return;
	if (deferred_duplicate_checks_done && !deferring_duplicate_checks) {
		struct eval_pass_state state;

		begin_eval_pass(&state);
		deferring_duplicate_checks = true;
		check_one_deferred_duplicate(sym);
		deferring_duplicate_checks = false;
		end_eval_pass(&state);
		return;
	}
	FOR_EACH_PTR(deferred_duplicate_checks, s) {
		if (s == sym)
			return;
	} END_FOR_EACH_PTR(s);
	add_symbol(&deferred_duplicate_checks, sym);
}

void clear_deferred_duplicate_checks(void)
{
	free_ptr_list(&deferred_duplicate_checks);
	deferred_duplicate_checks_done = false;
}

static bool has_same_tu_prev(const struct symbol *sym)
{
	const struct symbol *next;

	for (next = sym->same_symbol; next; next = next->same_symbol) {
		if (!in_earlier_translation_unit(next))
			return true;
	}
	return false;
}

static void clear_translation_unit_used_list(void)
{
	struct symbol *s;

	if (!translation_unit_used_list)
		return;
	FOR_EACH_PTR(translation_unit_used_list, s) {
		s->accessed = 0;
	} END_FOR_EACH_PTR(s);
	free_ptr_list(&translation_unit_used_list);
}

static void resolve_pending_block_externs(struct symbol *sym,
					  struct symbol_list **resolved)
{
	struct symbol *ext;

	if (!sym || !sym->ident || sym->namespace != NS_SYMBOL ||
	    (sym->ctype.modifiers & MOD_STATIC) ||
	    type_is_context_dependent(sym))
		return;

	for (ext = sym->ident->symbols; ext; ext = ext->next_id) {
		struct eval_pass_state state;
		struct symbol *cand;

		if (ext->namespace != NS_BLOCK_EXTERN)
			continue;
		cand = ext->block_extern;
		if (!cand || cand == sym || in_earlier_translation_unit(cand))
			continue;
		if (cand->ctype.modifiers & MOD_EXTERN)
			continue;
		if (cand->examined || cand->deferred_dup_done ||
		    type_is_context_dependent(cand))
			continue;

		begin_eval_pass(&state);
		translation_unit_used_list = NULL;
		clear_curr_phase_error();
		{
			struct symbol *saved_resolving = resolving_pending_for;
			resolving_pending_for = sym;
			examine_symbol_type(cand);
			resolving_pending_for = saved_resolving;
		}
		clear_translation_unit_used_list();
		end_eval_pass(&state);

		if (!(cand->ctype.modifiers & MOD_EXTERN) ||
		    (cand->ctype.modifiers & MOD_STATIC))
			continue;
		if (in_decl_chain(sym, cand))
			continue;
		if (in_decl_chain(cand, sym)) {
			if (!sym->examined)
				examine_symbol_type(sym);
			__check_duplicates(cand, true);
			if (resolved)
				add_symbol(resolved, cand);
			if (!in_preamble(cand))
				cand->deferred_dup_done = 1;
		} else {
			struct symbol *last;

			for (last = sym;
			     last->same_symbol && !in_preamble(last->same_symbol) &&
			     !in_decl_chain(cand, last->same_symbol);
			     last = last->same_symbol)
				;
			if (!last->same_symbol ||
			    in_decl_chain(cand, last->same_symbol))
				last->same_symbol = cand;
		}
	}
}

static struct symbol *scope_enclosing_fn(struct scope *s)
{
	while (s) {
		if (s->is_func_scope)
			return s->fn;
		if (s == s->next)
			break;
		s = s->next;
	}
	return NULL;
}

struct prop_td_attrs {
	struct symbol *ubase;
	struct position pos;
	unsigned long mods;
	struct ident *as;
	unsigned int align;
	unsigned int td_align;
	unsigned int exp_align;
	bool has_aligned;
	bool has_alignas;
	bool packed;
	bool td_locked;
};

static void collect_propagated_typedef_attrs(struct symbol *sym,
					     struct prop_td_attrs *out)
{
	struct symbol *ubase = sym->ctype.base_type;
	unsigned long mask = ~(MOD_STORAGE | MOD_ACCESS | MOD_USERTYPE |
			       MOD_SIGNEDNESS);
	int udepth = 0;

	*out = (struct prop_td_attrs){
		.pos = sym->pos,
		.mods = sym->ctype.modifiers & mask,
		.as = sym->ctype.as,
		.align = sym->ctype.alignment,
		.td_align = node_allows_reduced_align(sym) ?
			    sym->explicit_alignment : sym->typedef_alignment,
		.exp_align = sym->explicit_alignment,
		.has_aligned = sym->has_aligned,
		.has_alignas = sym->has_alignas,
		.packed = sym->packed,
		.td_locked = sym->typedef_align_locked ||
			     node_allows_reduced_align(sym),
	};
	while (ubase && ubase->type == SYM_NODE && ubase->typeof_resolved &&
	       ubase->ctype.base_type && udepth++ < 64) {
		out->mods |= ubase->ctype.modifiers & mask;
		if (!out->as && ubase->ctype.as)
			out->as = ubase->ctype.as;
		if (!out->td_locked) {
			if (ubase->ctype.alignment > out->align)
				out->align = ubase->ctype.alignment;
			if (ubase->typedef_alignment > out->td_align)
				out->td_align = ubase->typedef_alignment;
			if (ubase->explicit_alignment > out->exp_align)
				out->exp_align = ubase->explicit_alignment;
		}
		if (ubase->has_aligned)
			out->has_aligned = true;
		if (ubase->has_alignas)
			out->has_alignas = true;
		if (ubase->packed)
			out->packed = true;
		if (ubase->typedef_align_locked)
			out->td_locked = true;
		ubase = ubase->ctype.base_type;
	}
	if (!out->td_align && out->has_aligned && !out->has_alignas &&
	    out->exp_align)
		out->td_align = out->exp_align;
	out->ubase = ubase;
}

static struct symbol *wrap_propagated_typedef_base(const struct prop_td_attrs *a,
						   bool force_wrap)
{
	struct symbol *wrap;

	if (!a->ubase || is_deferred_typeof(a->ubase))
		return a->ubase;
	if (!force_wrap && !a->mods && !a->as && !a->td_align && !a->exp_align &&
	    !a->has_aligned && !a->has_alignas && !a->packed && !a->td_locked)
		return a->ubase;
	wrap = alloc_symbol(a->pos, SYM_NODE);
	wrap->ctype.base_type = a->ubase;
	wrap->ctype.modifiers = a->mods;
	wrap->ctype.as = a->as;
	wrap->ctype.alignment = a->align;
	wrap->typedef_alignment = a->td_align;
	wrap->explicit_alignment = a->exp_align;
	wrap->has_aligned = a->has_aligned;
	wrap->has_alignas = a->has_alignas;
	wrap->packed = a->packed;
	wrap->typedef_align_locked = a->td_locked;
	wrap->typeof_resolved = 1;
	return wrap;
}

static void apply_propagated_typedef_base(struct symbol *dst,
					  const struct prop_td_attrs *a)
{
	bool preserve_typeof = (dst->type == SYM_NODE ||
				dst->type == SYM_BITFIELD) &&
			       is_deferred_typeof(dst->ctype.base_type);

	if (dst->type == SYM_PTR && a->ubase && !is_deferred_typeof(a->ubase)) {
		dst->ctype.base_type = a->ubase;
		dst->ctype.modifiers |= a->mods & (MOD_PTRINHERIT | MOD_SAFE);
		if (a->as)
			combine_address_space(dst->pos, &dst->ctype.as, a->as);
		if (!dst->typedef_align_locked &&
		    a->td_align > dst->typedef_alignment)
			dst->typedef_alignment = a->td_align;
		if (a->td_locked)
			dst->typedef_align_locked = 1;
	} else {
		dst->ctype.base_type =
			wrap_propagated_typedef_base(a, preserve_typeof);
	}
	dst->examined = 0;
	dst->examined_once = 0;
}

static void propagate_typedef_users_list(struct symbol_list **users,
					 const struct prop_td_attrs *attrs,
					 int depth, bool root_in_preamble,
					 struct sym_visit_set *visited,
					 bool *changed);

static void propagate_typedef_users_rec(struct symbol *sym, int depth,
					bool is_root, bool root_in_preamble,
					struct sym_visit_set *visited,
					bool *changed)
{
	struct prop_td_attrs attrs;
	struct symbol *p;

	if (!sym || depth > 64 || sym->namespace != NS_TYPEDEF ||
	    sym->type != SYM_NODE)
		return;
	if (!sym_visit_insert(visited, sym))
		return;
	collect_propagated_typedef_attrs(sym, &attrs);
	if (sym->extra)
		propagate_typedef_users_list(&sym->extra->typedef_users, &attrs, depth,
					     root_in_preamble, visited, changed);
	if (!is_root)
		return;
	for (p = sym->same_symbol; p; p = p->same_symbol) {
		if (p->namespace != NS_TYPEDEF || in_earlier_translation_unit(p))
			continue;
		if (p->type == SYM_NODE) {
			if (!in_preamble(p) || root_in_preamble) {
				apply_propagated_typedef_base(p, &attrs);
				if (attrs.ubase &&
				    !is_deferred_typeof(attrs.ubase))
					examine_symbol_type(p);
			}
			if (sym_visit_insert(visited, p) && p->extra)
				propagate_typedef_users_list(&p->extra->typedef_users,
							     &attrs, depth,
							     root_in_preamble,
							     visited, changed);
			if (deferring_duplicate_checks &&
			    (!in_preamble(p) || root_in_preamble))
				p->deferred_dup_done = 1;
		}
	}
}

static void propagate_typedef_users_list(struct symbol_list **listp,
					 const struct prop_td_attrs *attrs,
					 int depth, bool root_in_preamble,
					 struct sym_visit_set *visited,
					 bool *changed)
{
	struct symbol_list *users = *listp;
	struct symbol *ubase = attrs->ubase;
	bool base_is_deferred, base_has_unproto;
	struct symbol *u;

	if (!users)
		return;
	base_is_deferred = ubase && is_deferred_typeof(ubase);
	base_has_unproto = ubase && has_unprototyped_fn(ubase, 0);
	FOR_EACH_PTR(users, u) {
		struct symbol *old_u_base = u->ctype.base_type;
		struct prop_td_attrs u_attrs = *attrs;
		bool updated_u = false;

		if (in_earlier_translation_unit(u) ||
		    (in_preamble(u) && !root_in_preamble))
			continue;
		if (u->type == SYM_TYPEOF_UNQUAL || u->typeof_unqual_resolved) {
			u_attrs.mods &= ~MOD_QUALIFIER;
			if (!u_attrs.ubase || u_attrs.ubase->type != SYM_ARRAY)
				u_attrs.mods &= ~MOD_ATOMIC;
			u_attrs.as = NULL;
			if (u_attrs.ubase)
				u_attrs.ubase = strip_array_qualifiers(u_attrs.ubase);
		}
		if (ubase && (!base_is_deferred ||
			      is_deferred_typeof(u->ctype.base_type)) &&
		    (is_deferred_typeof(u->ctype.base_type) ||
		     !base_has_unproto ||
		     has_unprototyped_fn(u->ctype.base_type, 0) ||
		     (ubase->type == SYM_FN && !ubase->no_proto &&
		      u->ctype.base_type && u->ctype.base_type->type == SYM_FN &&
		      u->ctype.base_type->no_proto))) {
			apply_propagated_typedef_base(u, &u_attrs);
			updated_u = true;
			*changed = true;
		}
		if (u->namespace == NS_TYPEDEF && u->type == SYM_NODE) {
			propagate_typedef_users_rec(u, depth + 1, false,
						    root_in_preamble,
						    visited, changed);
		} else if (sym_extra_get(u, typedef_users) && depth < 64 &&
			   sym_visit_insert(visited, u)) {
			struct symbol *w;

			FOR_EACH_PTR(sym_extra_get(u, typedef_users), w) {
				if (in_earlier_translation_unit(w) ||
				    (in_preamble(w) && !root_in_preamble))
					continue;
				if (updated_u && old_u_base) {
					struct symbol *cur = w;
					struct symbol *old_orig =
						old_u_base->type == SYM_ARRAY &&
						sym_extra_get(old_u_base, orig_array) ?
						sym_extra_get(old_u_base, orig_array) : old_u_base;
					int wdepth = 0;

					while (cur && wdepth++ < 64) {
						struct symbol *cb = cur->ctype.base_type;
						struct symbol *cb_orig =
							cb && cb->type == SYM_ARRAY &&
							sym_extra_get(cb, orig_array) ?
							sym_extra_get(cb, orig_array) : cb;

						if (cb == old_u_base ||
						    (cb && cb->type == SYM_ARRAY &&
						     old_u_base->type == SYM_ARRAY &&
						     cb_orig == old_orig)) {
							apply_propagated_typedef_base(cur, &u_attrs);
							break;
						}
						if (cur->type != SYM_NODE &&
						    cur->type != SYM_PTR &&
						    cur->type != SYM_ARRAY &&
						    cur->type != SYM_FN &&
						    cur->type != SYM_RESTRICT &&
						    cur->type != SYM_BITFIELD)
							break;
						cur = cb;
					}
				}
				w->examined = 0;
				w->examined_once = 0;
				*changed = true;
				if (w->namespace == NS_TYPEDEF &&
				    w->type == SYM_NODE)
					propagate_typedef_users_rec(w, depth + 1,
								    false,
								    root_in_preamble,
								    visited,
								    changed);
			} END_FOR_EACH_PTR(w);
		}
	} END_FOR_EACH_PTR(u);
}

static void propagate_typedef_users(struct symbol *sym)
{
	struct sym_visit_set visited;
	bool changed = false;

	sym_visit_init(&visited);
	propagate_typedef_users_rec(sym, 0, true, in_preamble(sym),
				    &visited, &changed);
	sym_visit_free(&visited);
	if (changed)
		bump_tag_def_gen();
}

static bool typedef_has_pending_redecl(const struct symbol *td,
				       const struct symbol *for_sym)
{
	const struct symbol *s;

	if (!td || !td->ident)
		return false;
	for (s = td->ident->symbols; s; s = s->next_id) {
		if (s->namespace != NS_TYPEDEF ||
		    in_earlier_translation_unit(s) || in_preamble(s) ||
		    s->deferred_dup_done || !has_same_tu_prev(s))
			continue;
		if (!s->deferred_typeof_check && !s->typedef_user_chain)
			continue;
		if (for_sym && (s == for_sym || in_decl_chain(s, for_sym) ||
				in_decl_chain(for_sym, s)))
			continue;
		if (in_decl_chain(s, td) || in_decl_chain(td, s))
			return true;
	}
	return false;
}

struct pending_typedef_redecl_ctx {
	const struct symbol *for_sym;
	struct probe_visit vis;
};

static enum ast_walk_action pending_typedef_redecl_cb(struct ast_walker *w,
						      struct symbol *sym,
						      int depth)
{
	struct pending_typedef_redecl_ctx *ctx = w->data;
	struct symbol *td;
	int td_depth = 0;

	if (depth > 64 || !probe_visit_add(&ctx->vis, sym))
		return AST_WALK_SKIP;
	td = sym_extra_get(sym, typedef_source);
	while (td && td_depth++ < 64) {
		if (td->namespace == NS_TYPEDEF &&
		    !in_earlier_translation_unit(td) &&
		    typedef_has_pending_redecl(td, ctx->for_sym))
			return AST_WALK_STOP;
		td = sym_extra_get(td, typedef_source);
	}
	switch (sym->type) {
	case SYM_ENUM:
	case SYM_STRUCT:
	case SYM_UNION:
		return AST_WALK_SKIP;
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		return sym->initializer ? AST_WALK_SKIP : AST_WALK_CONTINUE;
	default:
		return AST_WALK_CONTINUE;
	}
}

static bool type_has_pending_typedef_redecl(struct symbol *sym,
					    const struct symbol *for_sym)
{
	struct pending_typedef_redecl_ctx ctx = { .for_sym = for_sym };
	struct ast_walker w = {
		.type = pending_typedef_redecl_cb,
		.data = &ctx,
	};
	bool pending;

	probe_visit_init(&ctx.vis);
	pending = ast_walk_type(&w, sym, 0) == AST_WALK_STOP;
	probe_visit_free(&ctx.vis);
	return pending;
}

static bool deferred_typedef_is_compatible(struct symbol *sym)
{
	struct probe_sym_map map;
	struct symbol *next, *probe_sym;
	struct readonly_probe_state state;
	unsigned int saved_supp_err;
	bool ok = true;

	if (!sym || sym->namespace != NS_TYPEDEF || sym->type != SYM_NODE ||
	    in_preamble(sym) || sym->deferred_dup_done ||
	    !has_same_tu_prev(sym) || type_is_context_dependent(sym))
		return false;
	for (next = sym->same_symbol; next; next = next->same_symbol) {
		if (in_earlier_translation_unit(next))
			continue;
		if (type_is_context_dependent(next))
			return false;
	}
	for (next = sym; next; next = next->same_symbol) {
		if (in_earlier_translation_unit(next))
			continue;
		if (type_has_pending_typedef_redecl(next, sym))
			return false;
	}
	probe_sym_map_init(&map, true, true, false);
	map.filter_members = false;
	probe_sym = probe_clone_symbol_map(&map, sym);
	if (!probe_sym) {
		probe_sym_map_free(&map);
		return false;
	}

	for (next = sym->same_symbol; next; next = next->same_symbol) {
		if (!in_earlier_translation_unit(next) &&
		    next->namespace == NS_TYPEDEF)
			refresh_preamble_fn_sig(next);
	}

	begin_readonly_probe(&state);
	saved_supp_err = suppressed_errors;
	examine_symbol_type(probe_sym);
	if (suppressed_errors != saved_supp_err) {
		ok = false;
	} else {
		for (next = sym->same_symbol; next; next = next->same_symbol) {
			struct symbol *pnext;

			if (in_earlier_translation_unit(next))
				continue;
			pnext = probe_clone_symbol_map(&map, next);
			if (!pnext) {
				ok = false;
				break;
			}
			examine_symbol_type(pnext);
			if (suppressed_errors != saved_supp_err ||
			    type_difference(&probe_sym->ctype, &pnext->ctype, 0, 0)) {
				ok = false;
				break;
			}
		}
	}
	if (!end_readonly_probe(&state))
		ok = false;
	probe_sym_map_free(&map);
	return ok;
}

static void check_one_deferred_duplicate(struct symbol *sym)
{
	struct symbol *saved_fn = current_fn;

	if (sym->deferred_dup_done)
		return;
	if (type_is_context_dependent(sym) &&
	    !(sym->namespace == NS_TYPEDEF && !in_preamble(sym)))
		return;
	if (sym->deferred_typeof_check) {
		if (in_preamble(sym)) {
			current_fn = saved_fn;
			return;
		}
		if ((sym->type == SYM_FN || sym->type == SYM_RESTRICT) &&
		    sym->suppressed_type_warn && !sym->live_file_decl) {
			current_fn = saved_fn;
			return;
		}
		if (!current_fn && sym->scope)
			current_fn = scope_enclosing_fn(sym->scope);
		translation_unit_used_list = NULL;
		clear_curr_phase_error();
		if (!sym->examined ||
		    (sym->live_file_decl && sym->suppressed_type_warn))
			examine_symbol_type(sym);
		if (sym->type == SYM_NODE) {
			if (!sym->is_param && sym->namespace == NS_SYMBOL &&
			    is_fn_sym(sym))
				check_inline_extern_def_promotion(sym);
			resolve_pending_block_externs(sym, NULL);
			if (has_same_tu_prev(sym))
				__check_duplicates(sym, true);
			else
				propagate_typedef_users(sym);
			if (sym->namespace == NS_TYPEDEF) {
				struct symbol *p;
				bool sym_in_preamble = in_preamble(sym);

				sym->deferred_dup_done = 1;
				for (p = sym->same_symbol; p; p = p->same_symbol) {
					if (p->namespace == NS_TYPEDEF &&
					    !in_earlier_translation_unit(p) &&
					    (!in_preamble(p) || sym_in_preamble))
						p->deferred_dup_done = 1;
				}
			}
		}
		clear_translation_unit_used_list();
		current_fn = saved_fn;
		return;
	}
	translation_unit_used_list = NULL;
	clear_curr_phase_error();
	resolve_pending_block_externs(sym, NULL);
	if (!has_same_tu_prev(sym)) {
		clear_translation_unit_used_list();
		current_fn = saved_fn;
		return;
	}
	if (sym->namespace == NS_TYPEDEF && in_preamble(sym) &&
	    !input_stream_tu_gen && first_file_stream != INT_MAX &&
	    !sym->examined) {
		struct symbol *cur, *head = NULL, *tail = NULL;
		bool chain_uses_tu = false;

		for (cur = sym; cur; cur = cur->same_symbol) {
			if (cur->ctype.base_type &&
			    (preamble_type_has_typeof(cur->ctype.base_type, 0) ||
			     type_uses_tu_undef_enum(cur->ctype.base_type, 0))) {
				chain_uses_tu = true;
				break;
			}
		}
		if (chain_uses_tu) {
			struct symbol_list *origs = NULL, *clones = NULL;

			for (cur = sym; cur; cur = cur->same_symbol) {
				struct symbol *cp =
					alloc_symbol(cur->pos, cur->type);

				sym_copy(cp, cur);
				cp->same_symbol = NULL;
				sym_extra_set(cp, visible_same, NULL);
				if (!cp->examined && cp->ctype.base_type)
					cp->ctype.base_type =
						clone_preamble_typeof_type(
							cp->ctype.base_type);
				add_symbol(&origs, cur);
				add_symbol(&clones, cp);
				if (!head)
					head = cp;
				else
					tail->same_symbol = cp;
				tail = cp;
			}
			for (cur = sym, tail = head; cur && tail;
			     cur = cur->same_symbol, tail = tail->same_symbol) {
				if (sym_extra_get(cur, visible_same)) {
					struct symbol *o, *c;

					PREPARE_PTR_LIST(clones, c);
					FOR_EACH_PTR(origs, o) {
						if (o == sym_extra_get(cur, visible_same)) {
							sym_extra_set(tail, visible_same, c);
							break;
						}
						NEXT_PTR_LIST(c);
					} END_FOR_EACH_PTR(o);
					FINISH_PTR_LIST(c);
				}
			}
			free_ptr_list(&origs);
			free_ptr_list(&clones);
			if (head) {
				evaluate_symbol(head);
				__check_duplicates(head, true);
			}
			clear_translation_unit_used_list();
			current_fn = saved_fn;
			return;
		}
	}
	evaluate_symbol(sym);
	/*
	 * Symbols with external linkage are shared between the
	 * translation units that are processed by a single sparse
	 * invocation while types like bitwise types are not. Hence,
	 * only compare with the declarations from the current
	 * translation unit and from the preamble.
	 */
	__check_duplicates(sym, true);
	if (sym->type == SYM_NODE && !sym->is_param &&
	    sym->namespace == NS_SYMBOL && is_fn_sym(sym)) {
		struct symbol *p;

		check_inline_extern_def_promotion(sym);
		for (p = sym->same_symbol; p && !in_earlier_translation_unit(p);
		     p = p->same_symbol) {
			if (p->definition == sym &&
			    p->namespace == NS_SYMBOL && is_fn_sym(p))
				check_inline_extern_def_promotion(p);
		}
	}
	/*
	 * Inline functions whose address is taken while evaluating or
	 * examining a deferred declaration were not evaluated in
	 * evaluate_symbol_list(). Reset their accessed flag here; each
	 * accessed helper has already been recorded on the evaluating
	 * symbol's accessed_syms or examined type's type_accessed_syms
	 * so a later translation unit (or the main translation unit
	 * after -include) still evaluates and linearizes it when used.
	 */
	clear_translation_unit_used_list();
	current_fn = saved_fn;
}

/*
 * Called after the symbol list of a translation unit has been evaluated
 * such that the evaluation order of definitions does not change.
 */
void run_deferred_typedef_checks(void)
{
	struct eval_pass_state state;
	bool progressed;

	if (!deferred_duplicate_checks)
		return;
	begin_eval_pass(&state);
	deferring_duplicate_checks = true;
	do {
		struct symbol_list *list = deferred_duplicate_checks;
		struct symbol_list *rest = NULL;
		struct symbol *sym;

		progressed = false;
		deferred_duplicate_checks = NULL;
		FOR_EACH_PTR(list, sym) {
			if (deferred_typedef_is_compatible(sym)) {
				check_one_deferred_duplicate(sym);
				progressed = true;
			} else {
				add_symbol(&rest, sym);
			}
		} END_FOR_EACH_PTR(sym);
		free_ptr_list(&list);
		concat_symbol_list(deferred_duplicate_checks, &rest);
		free_ptr_list(&deferred_duplicate_checks);
		deferred_duplicate_checks = rest;
	} while (progressed && deferred_duplicate_checks);
	deferring_duplicate_checks = false;
	end_eval_pass(&state);
}

void run_deferred_duplicate_checks(void)
{
	struct symbol_list *list;
	struct eval_pass_state state;
	struct symbol *sym;

	begin_eval_pass(&state);
	deferred_duplicate_checks_done = false;
	deferring_duplicate_checks = true;
	while ((list = deferred_duplicate_checks) != NULL) {
		deferred_duplicate_checks = NULL;
		FOR_EACH_PTR(list, sym) {
			check_one_deferred_duplicate(sym);
		} END_FOR_EACH_PTR(sym);
		free_ptr_list(&list);
	}
	deferring_duplicate_checks = false;
	deferred_duplicate_checks_done = true;
	end_eval_pass(&state);
}

void evaluate_symbol_list(struct symbol_list *list)
{
	struct symbol *sym;

	FOR_EACH_PTR(list, sym) {
		clear_curr_phase_error();
		evaluate_symbol(sym);
		if (has_pending_block_extern(sym))
			resolve_pending_block_externs(sym, NULL);
		check_duplicates(sym);
		sym->eval_dup_checked = 1;
		sym->deferred_dup_done = 1;
	} END_FOR_EACH_PTR(sym);
}

/*
 * Evaluate the out-of-line copy of the inline function @sym if it only
 * became needed during the expansion phase, e.g. because it is called
 * recursively or because its address is taken in the body of an inline
 * function that has been inlined.
 */
void evaluate_late_inline_symbol(struct symbol *sym)
{
	struct symbol *base_type = sym->ctype.base_type;

	if (!base_type || base_type->type != SYM_FN || base_type->stmt ||
	    !base_type->inline_stmt || is_inline_only_in_current_tu(sym))
		return;
	if (!sym->evaluated)
		evaluate_symbol_isolated(sym);
	else if (in_preamble(sym))
		reuninline_preamble_symbol(sym);
}

/*
 * Handle preamble inline functions that were already accessed in an earlier
 * translation unit and became needed again during the expansion phase of the
 * current translation unit (e.g. via a recursive call or an address taken in
 * an inlined body). Re-uninline and evaluate them in the current translation
 * unit and append them to translation_unit_used_list so the caller expands
 * and linearizes them for this translation unit.
 */
void evaluate_late_replayed_symbols(void)
{
	bool saved_active = late_replay_active;
	int saved_has_error = has_error;
	int saved_show_info = show_info;

	late_replay_active = false;
	while (translation_unit_replayed_list) {
		struct symbol_list *replayed = translation_unit_replayed_list;
		struct symbol *sym;

		translation_unit_replayed_list = NULL;
		FOR_EACH_PTR(replayed, sym) {
			struct symbol *def = current_tu_definition(sym);
			struct symbol *target = (def && in_preamble(def)) ? def : sym;
			struct symbol *base_type = target->ctype.base_type;

			if (!base_type || base_type->type != SYM_FN ||
			    !base_type->inline_stmt)
				continue;
			if (is_inline_only_in_current_tu(target))
				continue;
			if (sym_in_list(translation_unit_used_list, target))
				continue;
			if (is_emitted_preamble_extern_def(target))
				continue;
			if (input_stream_tu_gen == 1 && target->evaluated &&
			    base_type->stmt &&
			    !preamble_inline_reuninline_target(target))
				continue;
			clear_curr_phase_error();
			if (!target->evaluated)
				evaluate_symbol_isolated(target);
			else
				reuninline_preamble_symbol(target);
			if (!sym_in_list(translation_unit_used_list, target))
				add_symbol(&translation_unit_used_list, target);
		} END_FOR_EACH_PTR(sym);
		free_ptr_list(&replayed);
	}
	has_error = saved_has_error;
	show_info = saved_show_info;
	late_replay_active = saved_active;
}

void evaluate_replayed_symbols(void)
{
	struct eval_pass_state state;
	struct symbol_list *pending = NULL;
	struct symbol_list *reuninlined = NULL;

	if (!translation_unit_replayed_list)
		return;

	begin_eval_pass(&state);
	while (translation_unit_replayed_list || pending) {
		struct symbol_list *replayed = translation_unit_replayed_list;
		struct symbol_list *cur = pending;
		struct symbol_list *added;
		struct symbol *sym;

		translation_unit_replayed_list = NULL;
		pending = NULL;
		translation_unit_used_list = NULL;

		FOR_EACH_PTR(replayed, sym) {
			struct symbol *reuninline;

			clear_curr_phase_error();
			reuninline = preamble_inline_reuninline_target(sym);
			if (reuninline) {
				if (!sym_in_list(reuninlined, reuninline)) {
					add_symbol(&reuninlined, reuninline);
					reuninline_preamble_symbol(reuninline);
					if (!sym_in_list(state.saved_used, reuninline))
						add_symbol(&state.saved_used, reuninline);
				}
			} else {
				bool was_evaluated = sym->evaluated;

				evaluate_symbol(sym);
				if (!was_evaluated && !sym->extern_def &&
				    is_current_tu_promoted_extern_def(sym) &&
				    !sym_in_list(state.saved_used, sym))
					add_symbol(&state.saved_used, sym);
			}
			if (in_preamble(sym) && sym->explicit_extern &&
			    !sym->extern_def &&
			    sym->ctype.base_type &&
			    sym->ctype.base_type->type == SYM_FN &&
			    (sym->ctype.modifiers & (MOD_GNU_INLINE | MOD_INLINE)) ==
			    (MOD_GNU_INLINE | MOD_INLINE) &&
			    is_current_tu_promoted_extern_def(sym))
				check_duplicates(sym);
		} END_FOR_EACH_PTR(sym);
		free_ptr_list(&replayed);

		FOR_EACH_PTR(cur, sym) {
			clear_curr_phase_error();
			evaluate_symbol(sym);
			check_duplicates(sym);
		} END_FOR_EACH_PTR(sym);
		free_ptr_list(&cur);

		added = translation_unit_used_list;
		FOR_EACH_PTR(added, sym) {
			if (!sym_in_list(state.saved_used, sym))
				add_symbol(&state.saved_used, sym);
			add_symbol(&pending, sym);
		} END_FOR_EACH_PTR(sym);
		free_ptr_list(&added);
	}
	free_ptr_list(&reuninlined);
	end_eval_pass(&state);
}

/*
 * Ensure every inline function definition promoted to an external definition
 * in the current translation unit (C99/C11 6.7.4p7 or GNU gnu_inline) is
 * evaluated and emitted even if its address was not taken and no caller in
 * this translation unit needed an out-of-line copy.
 */
void evaluate_promoted_inline_defs(void)
{
	struct symbol_list *list = promoted_inline_defs;
	struct eval_pass_state state;
	struct symbol *sym;

	promoted_inline_defs = NULL;
	if (!list)
		return;

	begin_eval_pass(&state);
	translation_unit_used_list = NULL;
	FOR_EACH_PTR(list, sym) {
		if (sym_in_list(state.saved_used, sym))
			continue;
		access_symbol(sym);
	} END_FOR_EACH_PTR(sym);
	free_ptr_list(&list);

	if (translation_unit_used_list) {
		struct symbol_list *pending = translation_unit_used_list;

		evaluate_symbol_list(pending);
		pending = translation_unit_used_list;
		FOR_EACH_PTR(pending, sym) {
			if (!sym_in_list(state.saved_used, sym))
				add_symbol(&state.saved_used, sym);
		} END_FOR_EACH_PTR(sym);
		free_ptr_list(&pending);
	}
	end_eval_pass(&state);
	evaluate_replayed_symbols();
}

static struct symbol *evaluate_return_expression(struct statement *stmt)
{
	struct expression *expr = stmt->expression;
	struct symbol *fntype, *rettype;

	evaluate_expression(expr);
	if (current_fn) {
		fntype = current_fn->ctype.base_type;
		if (fntype && !fntype->examined)
			examine_symbol_type(current_fn);
		fntype = current_fn->ctype.base_type;
		rettype = fntype ? fntype->ctype.base_type : NULL;
		if (rettype &&
		    (rettype->type == SYM_TYPEOF ||
		     rettype->type == SYM_TYPEOF_UNQUAL) &&
		    !rettype->typeof_resolving)
			rettype = examine_symbol_type(rettype);
		if (rettype && rettype->type == SYM_NODE)
			rettype = rettype->ctype.base_type;
	} else if (stmt->ret_target) {
		examine_symbol_type(stmt->ret_target);
		rettype = stmt->ret_target->ctype.base_type;
	} else {
		rettype = NULL;
	}
	if (!rettype || rettype == &void_ctype) {
		if (expr && expr->ctype && !is_void_type(expr->ctype))
			expression_error(expr, "return expression in %s function", rettype?"void":"typeless");
		if (expr && Wreturn_void)
			warning(stmt->pos, "returning void-valued expression");
		return NULL;
	}

	if (!expr) {
		sparse_error(stmt->pos, "return with no return value");
		return NULL;
	}
	if (!expr->ctype)
		return NULL;
	compatible_assignment_types(expr, rettype, &stmt->expression, "return expression");
	return NULL;
}

static bool stmt_contains(struct statement *stmt, enum statement_type target,
			  int depth);

struct stmt_contains_ctx {
	enum statement_type target;
	bool found;
};

static enum ast_walk_action contains_expr_cb(struct ast_walker *w,
					     struct expression *expr, int depth)
{
	return expr->type == EXPR_HAS_ATTRIBUTE ?
		AST_WALK_SKIP : AST_WALK_CONTINUE;
}

static enum ast_walk_action contains_stmt_cb(struct ast_walker *w,
					     struct statement *stmt, int depth)
{
	struct stmt_contains_ctx *ctx = w->data;

	if (stmt->type == ctx->target) {
		ctx->found = true;
		return AST_WALK_STOP;
	}
	switch (stmt->type) {
	case STMT_SWITCH:
		if (ctx->target == STMT_CASE)
			return ast_walk_expr(w, stmt->switch_expression,
					     depth + 1) == AST_WALK_STOP ?
				AST_WALK_STOP : AST_WALK_SKIP;
		return AST_WALK_CONTINUE;
	case STMT_CASE:
		return ast_walk_stmt(w, stmt->case_statement,
				     depth + 1) == AST_WALK_STOP ?
			AST_WALK_STOP : AST_WALK_SKIP;
	case STMT_GOTO:
	case STMT_CONTEXT:
	case STMT_RANGE:
	case STMT_ASM:
		return AST_WALK_SKIP;
	default:
		return AST_WALK_CONTINUE;
	}
}

/*
 * Recursively check whether @stmt contains @target (STMT_LABEL or STMT_CASE).
 * When looking for STMT_CASE, nested STMT_SWITCH statements own their cases.
 */
static bool stmt_contains(struct statement *stmt, enum statement_type target,
			  int depth)
{
	struct stmt_contains_ctx ctx = { .target = target };
	struct ast_walker w = {
		.expr = contains_expr_cb,
		.stmt = contains_stmt_cb,
		.max_depth = 256,
		.data = &ctx,
	};

	ast_walk_stmt(&w, stmt, depth);
	return ctx.found || w.hit_max_depth;
}

static bool expr_may_fold_const(const struct expression *expr, int depth);

static bool ptr_base_may_fold_const(const struct expression *p, int depth)
{
	int steps = 0;

	if (!p || depth > 64)
		return false;
	while (p && steps++ < 64) {
		if (p->type == EXPR_BINOP && p->op == '+') {
			bool left_sym = p->left &&
					p->left->type == EXPR_SYMBOL;
			bool right_sym = p->right &&
					 p->right->type == EXPR_SYMBOL;
			bool right_checked = false;
			bool left_checked = false;

			if (left_sym) {
				right_checked = true;
				if (expr_may_fold_const(p->right, depth + 1)) {
					p = p->left;
					continue;
				}
			}
			if (right_sym) {
				left_checked = true;
				if (expr_may_fold_const(p->left, depth + 1)) {
					p = p->right;
					continue;
				}
			}
			if (p->left && p->left->type == EXPR_VALUE) {
				p = p->right;
				continue;
			}
			if (p->right && p->right->type == EXPR_VALUE) {
				p = p->left;
				continue;
			}
			if (!right_sym && !right_checked && p->right &&
			    expr_may_fold_const(p->right, depth + 1)) {
				p = p->left;
				continue;
			}
			if (!left_sym && !left_checked && p->left &&
			    expr_may_fold_const(p->left, depth + 1)) {
				p = p->right;
				continue;
			}
			return false;
		}
		if (p->type == EXPR_BINOP && p->op == '-') {
			if (p->right &&
			    (p->right->type == EXPR_VALUE ||
			     expr_may_fold_const(p->right, depth + 1))) {
				p = p->left;
				continue;
			}
			return false;
		}
		if (p->type == EXPR_PREOP && p->op == '(') {
			p = p->unop;
			continue;
		}
		if (p->type == EXPR_CAST || p->type == EXPR_IMPLIED_CAST ||
		    p->type == EXPR_FORCE_CAST) {
			p = p->cast_expression;
			continue;
		}
		if (p->type == EXPR_COMMA) {
			p = p->right;
			continue;
		}
		if (p->type == EXPR_CONDITIONAL || p->type == EXPR_SELECT) {
			if (!expr_may_fold_const(p->conditional, depth + 1))
				return false;
			if (p->cond_true ?
			    ptr_base_may_fold_const(p->cond_true, depth + 1) :
			    ptr_base_may_fold_const(p->conditional, depth + 1))
				return true;
			return ptr_base_may_fold_const(p->cond_false,
						       depth + 1);
		}
		if (p->type == EXPR_PREOP && p->op == '&')
			return expr_may_fold_const(p->unop, depth + 1);
		return p->type == EXPR_SYMBOL &&
		       expr_may_fold_const(p, depth + 1);
	}
	return false;
}

static bool expr_may_fold_const(const struct expression *expr, int depth)
{
	if (!expr || depth > 64)
		return true;
	switch (expr->type) {
	case EXPR_VALUE:
	case EXPR_FVALUE:
	case EXPR_STRING:
	case EXPR_SIZEOF:
	case EXPR_PTRSIZEOF:
	case EXPR_ALIGNOF:
	case EXPR_OFFSETOF:
	case EXPR_LABEL:
	case EXPR_STATEMENT:
	case EXPR_GENERIC:
	case EXPR_HAS_ATTRIBUTE:
		return true;
	case EXPR_TYPE:
		return expr->symbol != NULL;
	case EXPR_SYMBOL: {
		struct symbol *sym = expr->symbol;

		if (!sym)
			return false;
		if (sym->type == SYM_ENUM ||
		    (sym->ctype.modifiers & (MOD_CONST | MOD_CONSTEXPR)) ||
		    (!sym->ident && sym->initializer) ||
		    is_array_type(sym) || is_function(sym))
			return true;
		return false;
	}
	case EXPR_PREOP:
		if (expr->op == '&')
			return true;
		if (expr->op == '*')
			return ptr_base_may_fold_const(expr->unop, depth + 1);
		if (expr->op == '+' || expr->op == '-' ||
		    expr->op == '~' || expr->op == '!')
			return expr_may_fold_const(expr->unop, depth + 1);
		return false;
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		if (expr->ctype && expr->ctype == &nullptr_ctype)
			return true;
		return expr_may_fold_const(expr->cast_expression, depth + 1);
	case EXPR_COMMA:
		return expr_may_fold_const(expr->right, depth + 1);
	case EXPR_LOGICAL:
		return expr_may_fold_const(expr->left, depth + 1) ||
		       expr_may_fold_const(expr->right, depth + 1);
	case EXPR_BINOP:
		if (expr->op == '*' || expr->op == '&' || expr->op == '|')
			return expr_may_fold_const(expr->left, depth + 1) ||
			       expr_may_fold_const(expr->right, depth + 1);
		return expr_may_fold_const(expr->left, depth + 1) &&
		       expr_may_fold_const(expr->right, depth + 1);
	case EXPR_COMPARE:
		return expr_may_fold_const(expr->left, depth + 1) &&
		       expr_may_fold_const(expr->right, depth + 1);
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		return expr_may_fold_const(expr->conditional, depth + 1) ||
		       (expr->cond_true && expr->cond_false &&
			expr_may_fold_const(expr->cond_true, depth + 1) &&
			expr_may_fold_const(expr->cond_false, depth + 1));
	case EXPR_CALL:
		return expr->fn && expr->fn->ctype && expr->fn->ctype->op != NULL;
	default:
		return false;
	}
}

/*
 * Probe an already-evaluated conditional expression read-only to determine
 * whether it has a constant truth value (0 or 1), or -1 if unknown.
 */
int probe_const_truth(struct expression *expr)
{
	struct expression *probe;
	struct symbol *base;

	if (!expr)
		return -1;
	if (expr->type == EXPR_VALUE || expr->type == EXPR_FVALUE)
		probe = expr;
	else if (!expr_may_fold_const(expr, 0))
		return -1;
	else
		probe = probe_expr_conservative(expr, false);

	if (!probe)
		return -1;
	if (probe->type == EXPR_FVALUE)
		return !fvalue_is_zero(probe);
	if (probe->type != EXPR_VALUE || !valid_type(probe->ctype))
		return -1;

	base = probe->ctype;
	while (base && base->type == SYM_NODE)
		base = base->ctype.base_type;
	if (base == &nullptr_ctype)
		return 0;

	if (is_int_or_restricted_type(probe->ctype)) {
		long long lo = 0;
		unsigned long long hi = 0;
		int ew = effective_int_width(probe->ctype);

		if (ew <= 0 && probe->ctype->bit_size > 0)
			ew = probe->ctype->bit_size;
		if (ew <= 0 || ew > 128)
			return -1;
		case_expr_to_128(probe, probe->ctype, &lo, &hi);
		return lo != 0 || hi != 0;
	}
	if (is_ptr_type(probe->ctype))
		return probe->value != 0 || probe->value_hi != 0;
	return -1;
}

bool is_unreachable_branch_arm(struct statement *arm)
{
	return arm && arm->type != STMT_DECLARATION &&
	       !stmt_contains(arm, STMT_LABEL, 0) &&
	       !stmt_contains(arm, STMT_CASE, 0);
}

static void evaluate_if_arm(struct statement *arm, bool dead)
{
	bool suppress = dead && is_unreachable_branch_arm(arm);

	if (suppress)
		suppress_warnings++;
	evaluate_statement(arm);
	if (suppress)
		suppress_warnings--;
}

static void evaluate_if_statement(struct statement *stmt)
{
	int truth;

	if (!stmt->if_conditional)
		return;

	evaluate_conditional(stmt->if_conditional, 0);
	truth = probe_const_truth(stmt->if_conditional);
	evaluate_if_arm(stmt->if_true, truth == 0);
	evaluate_if_arm(stmt->if_false, truth == 1);
}

static void evaluate_iterator(struct statement *stmt)
{
	struct symbol *s;

	if (unevaluated_expr_depth) {
		FOR_EACH_PTR(stmt->iterator_syms, s) {
			s->uneval_decl = 1;
		} END_FOR_EACH_PTR(s);
	}
	evaluate_symbol_list(stmt->iterator_syms);
	FOR_EACH_PTR(stmt->iterator_syms, s) {
		if (s->for_loop_decl &&
		    ((s->ctype.modifiers & MOD_STORAGE &
		      ~(MOD_AUTO | MOD_REGISTER)) || is_fn_sym(s))) {
			sparse_error(s->pos,
				     "non-local var '%s' in for-loop initializer",
				     show_ident(s->ident));
			s->ctype.modifiers &= ~MOD_STORAGE;
		}
	} END_FOR_EACH_PTR(s);
	evaluate_conditional(stmt->iterator_pre_condition, 1);
	evaluate_conditional(stmt->iterator_post_condition,1);
	evaluate_statement(stmt->iterator_pre_statement);
	evaluate_statement(stmt->iterator_statement);
	evaluate_statement(stmt->iterator_post_statement);
}


static void parse_asm_constraint(struct asm_operand *op)
{
	struct expression *constraint = op->constraint;
	const char *str = constraint->string->data;
	int c;

	switch (str[0]) {
	case '\0':
		sparse_error(constraint->pos, "invalid ASM constraint (\"\")");
		break;
	case '+':
		op->is_modify = true;
		/* fall-through */
	case '=':
		op->is_assign = true;
		str++;
		break;
	}

	while ((c = *str++)) {
		switch (c) {
		case '=':
		case '+':
			sparse_error(constraint->pos, "invalid ASM constraint '%c'", c);
			break;

		case '&':
			op->is_earlyclobber = true;
			break;
		case '%':
			op->is_commutative = true;
			break;
		case 'r':
			op->is_register = true;
			break;

		case 'm':
		case 'o':
		case 'V':
		case 'Q':
			op->is_memory = true;
			break;

		case '<':
		case '>':
			// FIXME: ignored for now
			break;

		case ',':
			// FIXME: multiple alternative constraints
			break;

		case '0' ... '9':
			// FIXME: numeric  matching constraint?
			break;
		case '[':
			// FIXME: symbolic matching constraint
			while (*str && *str != ']')
				str++;
			if (*str == ']')
				str++;
			break;

		default:
			if (arch_target->asm_constraint)
				str = arch_target->asm_constraint(op, c, str);

			// FIXME: multi-letter constraints
			break;
		}
	}

	// FIXME: how to deal with multi-constraint?
	if (op->is_register)
		op->is_memory = 0;
}

static void verify_output_constraint(struct asm_operand *op)
{
	struct expression *expr = op->constraint;
	const char *constraint = expr->string->data;

	if (!op->is_assign)
		expression_error(expr, "output constraint is not an assignment constraint (\"%s\")", constraint);
}

static void verify_input_constraint(struct asm_operand *op)
{
	struct expression *expr = op->constraint;
	const char *constraint = expr->string->data;

	if (op->is_assign)
		expression_error(expr, "input constraint with assignment (\"%s\")", constraint);
}

static void evaluate_asm_memop(struct asm_operand *op)
{
	if (op->is_memory) {
		struct expression *expr = op->expr;
		struct expression *addr;

		// implicit addressof
		addr = alloc_expression(expr->pos, EXPR_PREOP);
		addr->op = '&';
		addr->unop = expr;

		evaluate_addressof(addr);
		op->expr = addr;
	} else {
		evaluate_expression(op->expr);
		degenerate(op->expr);
	}
}

static void evaluate_asm_statement(struct statement *stmt)
{
	struct expression *expr;
	struct asm_operand *op;
	struct symbol *sym;

	if (!stmt->asm_string)
		return;

	FOR_EACH_PTR(stmt->asm_outputs, op) {
		/* Identifier */

		/* Constraint */
		if (op->constraint) {
			parse_asm_constraint(op);
			verify_output_constraint(op);
		}

		/* Expression */
		expr = op->expr;
		if (!evaluate_expression(expr))
			return;
		if (!lvalue_expression(expr))
			warning(expr->pos, "asm output is not an lvalue");
		evaluate_assign_to(expr, expr->ctype);
		evaluate_asm_memop(op);
	} END_FOR_EACH_PTR(op);

	FOR_EACH_PTR(stmt->asm_inputs, op) {
		/* Identifier */

		/* Constraint */
		if (op->constraint) {
			parse_asm_constraint(op);
			verify_input_constraint(op);
		}

		/* Expression */
		if (!evaluate_expression(op->expr))
			return;
		evaluate_asm_memop(op);
	} END_FOR_EACH_PTR(op);

	FOR_EACH_PTR(stmt->asm_clobbers, expr) {
		if (!expr) {
			sparse_error(stmt->pos, "bad asm clobbers");
			return;
		}
		if (expr->type == EXPR_STRING)
			continue;
		expression_error(expr, "asm clobber is not a string");
	} END_FOR_EACH_PTR(expr);

	FOR_EACH_PTR(stmt->asm_labels, sym) {
		if (!sym || sym->type != SYM_LABEL) {
			sparse_error(stmt->pos, "bad asm label");
			return;
		}
	} END_FOR_EACH_PTR(sym);
}

static void evaluate_case_statement(struct statement *stmt)
{
	evaluate_expression(stmt->case_expression);
	evaluate_expression(stmt->case_to);
	evaluate_statement(stmt->case_statement);
}

static void check_case_type(struct expression *switch_expr,
			    struct expression *case_expr,
			    struct expression **enumcase, int op)
{
	struct symbol *switch_type, *case_type;
	int sclass, cclass;

	if (!case_expr)
		return;

	switch_type = switch_expr->ctype;
	case_type = evaluate_expression(case_expr);

	if (!switch_type || !case_type)
		goto Bad;
	if (enumcase) {
		if (*enumcase)
			warn_for_different_enum_types(case_expr->pos, case_type, (*enumcase)->ctype);
		else if (is_enum_type(case_type))
			*enumcase = case_expr;
	}

	sclass = classify_type(switch_type, &switch_type);
	cclass = classify_type(case_type, &case_type);

	/* both should be arithmetic */
	if (!(sclass & cclass & TYPE_NUM))
		goto Bad;

	/* neither should be floating */
	if ((sclass | cclass) & TYPE_FLOAT)
		goto Bad;

	/* if neither is restricted, we are OK */
	if (!((sclass | cclass) & TYPE_RESTRICT))
		return;

	if (!restricted_binop_type(op, case_expr, switch_expr,
				   cclass, sclass, case_type, switch_type)) {
		unrestrict(case_expr, cclass, &case_type);
		unrestrict(switch_expr, sclass, &switch_type);
	}
	return;

Bad:
	expression_error(case_expr, "incompatible types for 'case' statement");
}

/*
 * Probe a switch selector or case expression without mutating the AST or
 * emitting diagnostics, converting a constant integer result to 128 bits.
 */
static bool probe_switch_expr(struct expression *expr, bool need_eval,
			      struct symbol *target_ctype,
			      long long *lo, unsigned long long *hi)
{
	struct expression *probe;
	int ew;

	if (!expr)
		return false;
	if (!need_eval && expr->type == EXPR_VALUE)
		probe = expr;
	else
		probe = probe_expr_conservative(expr, need_eval);

	if (!probe || probe->type != EXPR_VALUE ||
	    !valid_type(probe->ctype) || !is_int_or_restricted_type(probe->ctype))
		return false;
	ew = effective_int_width(probe->ctype);
	if (ew <= 0 || ew > 128)
		return false;
	case_expr_to_128(probe, target_ctype, lo, hi);
	return true;
}

static bool stmt_always_exits(struct statement *stmt, int depth);

static bool expr_call_noreturn(const struct expression *expr)
{
	struct symbol *t;
	int depth = 0;

	if (!expr || expr->type != EXPR_CALL || !expr->fn)
		return false;
	t = expr->fn->ctype;
	while (t && depth++ < 64) {
		if (t->ctype.modifiers & MOD_NORETURN)
			return true;
		if (t->type == SYM_FN)
			break;
		t = t->ctype.base_type;
	}
	return false;
}

static bool expr_always_exits(struct expression *expr, int depth)
{
	if (!expr || depth > 64)
		return false;

	switch (expr->type) {
	case EXPR_CALL:
		return expr_call_noreturn(expr);
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		return expr_always_exits(expr->cast_expression, depth + 1);
	case EXPR_COMMA:
		return expr_always_exits(expr->left, depth + 1) ||
		       expr_always_exits(expr->right, depth + 1);
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		return expr_always_exits(expr->conditional, depth + 1) ||
		       (expr_always_exits(expr->cond_true, depth + 1) &&
			expr_always_exits(expr->cond_false, depth + 1));
	case EXPR_STATEMENT:
		return stmt_always_exits(expr->statement, depth + 1);
	default:
		return false;
	}
}

/*
 * Only safe when the enclosing switch contains no STMT_LABEL targets;
 * inner loops/switches return false so their break/continue do not confuse us.
 */
static bool stmt_always_exits(struct statement *stmt, int depth)
{
	struct statement *s;

	if (!stmt || depth > 64)
		return false;

	switch (stmt->type) {
	case STMT_RETURN:
	case STMT_GOTO:
		return true;
	case STMT_EXPRESSION:
		return expr_always_exits(stmt->expression, depth + 1);
	case STMT_IF:
		return stmt->if_true && stmt->if_false &&
		       stmt_always_exits(stmt->if_true, depth + 1) &&
		       stmt_always_exits(stmt->if_false, depth + 1);
	case STMT_COMPOUND:
		FOR_EACH_PTR(stmt->stmts, s) {
			if (stmt_always_exits(s, depth + 1))
				return true;
		} END_FOR_EACH_PTR(s);
		return false;
	default:
		return false;
	}
}

static bool const_case_matches(struct statement *cs, struct symbol *ctype,
			       long long slo, unsigned long long shi,
			       int is_signed, bool *matched)
{
	long long clo = 0, hi_lo = 0;
	unsigned long long chi = 0, hi_hi = 0;

	if (!probe_switch_expr(cs->case_expression, true, ctype, &clo, &chi))
		return false;
	if (!cs->case_to) {
		*matched = cmp_int_128(shi, slo, chi, clo, is_signed) == 0;
		return true;
	}
	if (!probe_switch_expr(cs->case_to, true, ctype, &hi_lo, &hi_hi))
		return false;
	*matched = cmp_int_128(shi, slo, chi, clo, is_signed) >= 0 &&
		   cmp_int_128(shi, slo, hi_hi, hi_lo, is_signed) <= 0;
	return true;
}

static struct symbol_list **current_eval_member_checks;

static void eval_const_switch_item(struct statement *s, bool any_case_matched,
				   bool *reachable, bool *seen_case, int depth)
{
	bool suppress;

	if (!s)
		return;
	if (s->type == STMT_CASE) {
		*seen_case = true;
		evaluate_expression(s->case_expression);
		evaluate_expression(s->case_to);
		if (s->case_expression ? s->case_matched : !any_case_matched)
			*reachable = true;
		eval_const_switch_item(s->case_statement, any_case_matched,
				       reachable, seen_case, depth);
		return;
	}
	if (s->type == STMT_COMPOUND) {
		bool inner_reach = *reachable;
		struct statement *sub;
		struct symbol_list **saved_mc = current_eval_member_checks;
		struct symbol_list *mc = NULL;
		struct symbol *ms;

		s->dead_const_switch = 0;
		evaluate_symbol(s->ret);
		current_eval_member_checks = &mc;
		if (s->args)
			eval_const_switch_item(s->args, any_case_matched,
					       &inner_reach, seen_case,
					       depth + 1);
		FOR_EACH_PTR(s->stmts, sub) {
			eval_const_switch_item(sub, any_case_matched,
					       &inner_reach, seen_case,
					       depth + 1);
		} END_FOR_EACH_PTR(sub);
		current_eval_member_checks = saved_mc;
		FOR_EACH_PTR(mc, ms) {
			examine_symbol_type(ms);
		} END_FOR_EACH_PTR(ms);
		free_ptr_list(&mc);
		*reachable = inner_reach;
		return;
	}
	suppress = !*reachable &&
		   (s->type != STMT_DECLARATION || depth > 0 || *seen_case);
	s->dead_const_switch = suppress;
	if (suppress)
		suppress_warnings++;
	evaluate_statement(s);
	if (suppress)
		suppress_warnings--;
	if (stmt_always_exits(s, 0))
		*reachable = false;
}

static bool count_flat_switch_cases(struct statement *s, int *nr_cases)
{
	while (s && s->type == STMT_CASE) {
		(*nr_cases)++;
		s = s->case_statement;
	}
	return !stmt_contains(s, STMT_CASE, 0);
}

/*
 * When a flat switch selector folds to a constant integer and all case labels
 * are valid constant expressions with no gotos/nested cases into the body,
 * still evaluate every statement for errors/types but suppress warnings in
 * unreachable arms.
 */
static bool evaluate_const_switch(struct statement *stmt)
{
	struct expression *sel = stmt->switch_expression;
	struct statement *body = stmt->switch_statement;
	struct symbol *ctype, *sym;
	struct statement *s;
	long long slo = 0;
	unsigned long long shi = 0;
	bool any_case_matched = false;
	bool reachable = false;
	bool seen_case = false;
	int nr_top_cases = 0;
	int cw, is_signed;

	if (!sel || !valid_type(sel->ctype) ||
	    !is_int_or_restricted_type(sel->ctype))
		return false;
	if (!body || !stmt->switch_case)
		return false;

	ctype = integer_promotion(sel->ctype);
	cw = effective_int_width(ctype);
	if (cw <= 0 && ctype->bit_size > 0)
		cw = ctype->bit_size;
	if (cw <= 0 || cw > 128)
		return false;
	if (!probe_switch_expr(sel, false, ctype, &slo, &shi))
		return false;

	if (body->type == STMT_COMPOUND) {
		if (body->args &&
		    (stmt_contains(body->args, STMT_LABEL, 0) ||
		     stmt_contains(body->args, STMT_CASE, 0)))
			return false;
		FOR_EACH_PTR(body->stmts, s) {
			if (!count_flat_switch_cases(s, &nr_top_cases))
				return false;
		} END_FOR_EACH_PTR(s);
	} else {
		if (!count_flat_switch_cases(body, &nr_top_cases))
			return false;
	}
	if (nr_top_cases != symbol_list_size(stmt->switch_case->symbol_list))
		return false;
	if (stmt_contains(body, STMT_LABEL, 0))
		return false;

	is_signed = is_signed_type(ctype);
	FOR_EACH_PTR(stmt->switch_case->symbol_list, sym) {
		struct statement *cs = sym->stmt;
		bool matched = false;

		if (!cs || cs->type != STMT_CASE)
			return false;
		cs->case_matched = 0;
		if (!cs->case_expression)
			continue;
		if (!const_case_matches(cs, ctype, slo, shi, is_signed,
					&matched))
			return false;
		if (matched) {
			cs->case_matched = 1;
			any_case_matched = true;
		}
	} END_FOR_EACH_PTR(sym);

	if (body->type == STMT_COMPOUND) {
		evaluate_symbol(body->ret);
		evaluate_statement(body->args);
		FOR_EACH_PTR(body->stmts, s) {
			eval_const_switch_item(s, any_case_matched,
					       &reachable, &seen_case, 0);
		} END_FOR_EACH_PTR(s);
	} else {
		eval_const_switch_item(body, any_case_matched, &reachable,
				       &seen_case, 0);
	}
	return true;
}

static void evaluate_switch_statement(struct statement *stmt)
{
	struct symbol *sym;
	struct expression *enumcase = NULL;
	struct expression **enumcase_holder = &enumcase;
	struct expression *sel = stmt->switch_expression;
	bool seen_case_expr = false;

	evaluate_expression(sel);
	if (!evaluate_const_switch(stmt))
		evaluate_statement(stmt->switch_statement);
	if (!sel)
		return;
	if (valid_type(sel->ctype) && !is_int_type(sel->ctype) &&
	    !is_restricted_type(sel->ctype) && !is_fouled_type(sel->ctype))
		expression_error(sel, "switch quantity is not an integer");
	if (sel->ctype && is_enum_type(sel->ctype))
		enumcase_holder = NULL; /* Only check cases against switch */

	FOR_EACH_PTR(stmt->switch_case->symbol_list, sym) {
		struct statement *case_stmt = sym->stmt;
		int op = case_stmt->case_to ? SPECIAL_LTE : SPECIAL_EQUAL;

		if (case_stmt->case_expression)
			seen_case_expr = true;
		check_case_type(sel, case_stmt->case_expression, enumcase_holder, op);
		check_case_type(sel, case_stmt->case_to, enumcase_holder, SPECIAL_GTE);
	} END_FOR_EACH_PTR(sym);

	if (!seen_case_expr && valid_type(sel->ctype)) {
		struct symbol *stype;
		int sclass = classify_type(sel->ctype, &stype);

		if (sclass & TYPE_FOULED) {
			unrestrict(sel, sclass, &stype);
			stmt->switch_expression = cast_to(sel,
							  integer_promotion(stype));
		}
	}
}

static void evaluate_goto_statement(struct statement *stmt)
{
	struct symbol *label = stmt->goto_label;

	if (!label) {
		// no label associated, may be a computed goto
		evaluate_expression(stmt->goto_expression);
		return;
	}

	check_label_declaration(stmt->pos, label);
}

static bool has_prior_type_conflict(struct symbol *later, struct symbol *stop)
{
	unsigned long ignore = 0;
	struct symbol *p;

	if (later->namespace != NS_TYPEDEF &&
	    later->ctype.base_type && later->ctype.base_type->type == SYM_FN)
		ignore = MOD_FUN_ATTR;
	for (p = later->same_symbol; p && p != stop; p = p->same_symbol) {
		if (in_earlier_translation_unit(p))
			continue;
		if (!p->evaluated && type_is_context_dependent(p))
			continue;
		if (type_difference(&later->ctype, &p->ctype, ignore, ignore))
			return true;
	}
	return false;
}

static struct symbol *find_shared_decl_ancestor(const struct symbol *a,
						const struct symbol *b)
{
	struct symbol *p;

	for (p = a->same_symbol; p; p = p->same_symbol) {
		if (in_earlier_translation_unit(p))
			continue;
		if (in_decl_chain(b->same_symbol, p))
			return p;
	}
	return NULL;
}

static void check_later_block_extern_duplicates(struct symbol *s,
						bool checked_dups,
						struct symbol_list *skip)
{
	struct symbol_list *checked = NULL;
	bool seen_self = false;
	struct symbol *later;

	if (!s->ident || s->namespace != NS_SYMBOL)
		return;
	for (later = s->ident->symbols; later; later = later->next_id) {
		struct symbol *cand, *newer, *older, *stop;
		int init;

		cand = later->namespace == NS_BLOCK_EXTERN ?
		       later->block_extern : later;
		if (!cand)
			continue;
		if (same_block_extern_sym(cand, s)) {
			seen_self = true;
			continue;
		}
		if (cand->namespace != NS_SYMBOL || cand->builtin ||
		    cand->enum_member || in_earlier_translation_unit(cand))
			continue;
		if (sym_in_list(checked, cand) || sym_in_list(skip, cand))
			continue;
		add_symbol(&checked, cand);
		if (!((cand->evaluated && !cand->deferred_typeof_check) ||
		      cand->deferred_dup_done ||
		      (cand->deferred_typeof_check && cand->examined &&
		       deferred_duplicate_checks_done)))
			continue;
		if (!seen_self && !cand->eval_dup_checked &&
		    !deferred_duplicate_checks_done &&
		    sym_has_init_or_body(cand) &&
		    in_decl_chain(cand->same_symbol, s))
			continue;
		if (seen_self) {
			if (checked_dups && in_decl_chain(s->same_symbol, cand))
				continue;
			if (in_decl_chain(cand->same_symbol, s))
				stop = s;
			else if (in_decl_chain(s->same_symbol, cand))
				stop = cand;
			else {
				stop = find_shared_decl_ancestor(s, cand);
				if (!stop || has_prior_type_conflict(cand, stop))
					continue;
			}
			if (has_prior_type_conflict(s, stop))
				continue;
			newer = s;
			older = cand;
		} else {
			if (in_decl_chain(cand->same_symbol, s)) {
				stop = s;
			} else {
				stop = find_shared_decl_ancestor(cand, s);
				if (!stop || has_prior_type_conflict(s, stop))
					continue;
			}
			if (has_prior_type_conflict(cand, stop))
				continue;
			newer = cand;
			older = s;
		}
		init = newer->initializer != NULL;
		check_duplicate_pair(newer, older, &init);
	}
	free_ptr_list(&checked);
}

struct symbol *evaluate_statement(struct statement *stmt)
{
	if (!stmt)
		return NULL;

	switch (stmt->type) {
	case STMT_DECLARATION: {
		struct symbol *s;
		FOR_EACH_PTR(stmt->declaration, s) {
			bool was_ext_or_inl =
				!!(s->ctype.modifiers & (MOD_EXTERN | MOD_INLINE));
			bool was_ctx_dep = s->context_dependent ||
					   type_is_context_dependent(s);
			if (unevaluated_expr_depth)
				s->uneval_decl = 1;
			evaluate_symbol(s);
			if (!unevaluated_expr_depth && !suppress_errors) {
				struct symbol_list *resolved_pending = NULL;
				bool did_check_dups = false;

				if (s->ctype.modifiers & MOD_EXTERN)
					s->context_dependent = 0;
				if ((was_ctx_dep || !was_ext_or_inl) &&
				    (s->ctype.modifiers & MOD_EXTERN))
					update_block_extern_clone(s);
				if (!was_ext_or_inl &&
				    (s->ctype.modifiers & MOD_EXTERN) &&
				    has_pending_block_extern(s))
					resolve_pending_block_externs(s,
						&resolved_pending);
				if (s->same_symbol && !s->eval_dup_checked &&
				    (was_ctx_dep || !was_ext_or_inl)) {
					__check_duplicates(s, true);
					did_check_dups = true;
				}
				if ((was_ctx_dep ||
				     (!was_ext_or_inl &&
				      (s->ctype.modifiers & MOD_EXTERN))) &&
				    !s->eval_dup_checked &&
				    (s->ctype.modifiers & MOD_EXTERN))
					check_later_block_extern_duplicates(s,
						did_check_dups,
						resolved_pending);
				free_ptr_list(&resolved_pending);
				s->eval_dup_checked = 1;
			}
		} END_FOR_EACH_PTR(s);
		FOR_EACH_PTR(stmt->deferred_checks, s) {
			examine_symbol_type(s);
		} END_FOR_EACH_PTR(s);
		FOR_EACH_PTR(stmt->deferred_member_checks, s) {
			if (current_eval_member_checks && !suppress_warnings)
				add_symbol(current_eval_member_checks, s);
			else
				examine_symbol_type(s);
		} END_FOR_EACH_PTR(s);
		return NULL;
	}

	case STMT_RETURN:
		return evaluate_return_expression(stmt);

	case STMT_EXPRESSION:
		if (!evaluate_expression(stmt->expression))
			return NULL;
		if (stmt->expression->ctype == &null_ctype)
			stmt->expression = cast_to(stmt->expression, &ptr_ctype);
		return unqualify_type(degenerate(stmt->expression));

	case STMT_COMPOUND: {
		struct statement *s;
		struct symbol *type = NULL;
		struct symbol_list **saved_mc = current_eval_member_checks;
		struct symbol_list *mc = NULL;
		struct symbol *ms;

		/* Evaluate the return symbol in the compound statement */
		evaluate_symbol(stmt->ret);

		/*
		 * Then, evaluate each statement, making the type of the
		 * compound statement be the type of the last statement
		 */
		current_eval_member_checks = &mc;
		type = evaluate_statement(stmt->args);
		FOR_EACH_PTR(stmt->stmts, s) {
			type = evaluate_statement(s);
		} END_FOR_EACH_PTR(s);
		current_eval_member_checks = saved_mc;
		FOR_EACH_PTR(mc, ms) {
			examine_symbol_type(ms);
		} END_FOR_EACH_PTR(ms);
		free_ptr_list(&mc);
		if (!type)
			type = &void_ctype;
		return type;
	}
	case STMT_IF:
		evaluate_if_statement(stmt);
		return NULL;
	case STMT_ITERATOR:
		evaluate_iterator(stmt);
		return NULL;
	case STMT_SWITCH:
		evaluate_switch_statement(stmt);
		return NULL;
	case STMT_CASE:
		evaluate_case_statement(stmt);
		return NULL;
	case STMT_LABEL:
		return evaluate_statement(stmt->label_statement);
	case STMT_GOTO:
		evaluate_goto_statement(stmt);
		return NULL;
	case STMT_NONE:
		break;
	case STMT_ASM:
		evaluate_asm_statement(stmt);
		return NULL;
	case STMT_CONTEXT:
		evaluate_expression(stmt->expression);
		return NULL;
	case STMT_RANGE:
		evaluate_expression(stmt->range_expression);
		evaluate_expression(stmt->range_low);
		evaluate_expression(stmt->range_high);
		return NULL;
	}
	return NULL;
}
