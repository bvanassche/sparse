/*
 * builtin evaluation & expansion.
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
 */

#include "builtin.h"
#include "expression.h"
#include "evaluate.h"
#include "expand.h"
#include "parse.h"
#include "symbol.h"
#include "compat/bswap.h"
#include "string.h"
#include <stdarg.h>

#define dyntype incomplete_ctype
static bool is_dynamic_type(struct symbol *t)
{
	if (t->type == SYM_NODE)
		t = t->ctype.base_type;
	return t == &dyntype;
}

static int evaluate_to_int_const_expr(struct expression *expr)
{
	expr->ctype = &int_ctype;
	expr->flags |= CEF_SET_ICE;
	return 1;
}

static int evaluate_pure_unop(struct expression *expr)
{
	struct expression *arg = first_expression(expr->args);
	int flags = arg->flags;

	/*
	 * Allow such functions with a constant integer expression
	 * argument to be treated as a *constant* integer.
	 * This allow us to use them in switch() { case ...:
	 */
	flags |= (flags & CEF_ICE) ? CEF_SET_INT : 0;
	expr->flags = flags;
	return 1;
}

/*
 * eval_args - check the number of arguments and evaluate them.
 */
static int eval_args(struct expression *expr, int n)
{
	struct expression *arg;
	struct symbol *sym = expr->fn->ctype;
	const char *msg;
	int rc = 1;

	FOR_EACH_PTR(expr->args, arg) {
		if (n-- == 0) {
			msg = "too many arguments";
			goto error;
		}
		if (!evaluate_expression(arg))
			rc = 0;
	} END_FOR_EACH_PTR(arg);
	if (n > 0) {
		msg = "not enough arguments";
		goto error;
	}
	return rc;

error:
	expression_error(expr, "%s for %s", msg, show_ident(sym->ident));
	return 0;
}

static int args_prototype(struct expression *expr)
{
	struct symbol *fntype = expr->fn->ctype->ctype.base_type;
	int n = symbol_list_size(fntype->arguments);
	return eval_args(expr, n);
}

static int args_triadic(struct expression *expr)
{
	return eval_args(expr, 3);
}

/*
 * Return the truth value of @cond if it is a constant expression or -1 if
 * it is not. @cond is not modified. Evaluate a clone of @cond if it has not
 * been evaluated yet.
 */
static int probe_truth_value(struct expression *cond)
{
	struct readonly_probe_state state;
	struct expression *probe;
	int ret = -1;

	if (!cond)
		return -1;
	probe = clone_probe_expr_readonly(cond);
	if (!probe)
		return -1;
	begin_readonly_probe(&state);
	if (probe->ctype || evaluate_expression(probe)) {
		expand_expression_const_conservative(probe);
		if (probe->type == EXPR_VALUE)
			ret = probe->value || probe->value_hi;
		else if (probe->type == EXPR_FVALUE)
			ret = !fvalue_is_zero(probe);
	}
	if (!end_readonly_probe(&state))
		ret = -1;
	return ret;
}

/*
 * Return the association selected by the not yet evaluated generic
 * selection @expr, evaluated in an unevaluated context, or NULL if the
 * selection fails.
 */
static struct expression *probe_generic_selection(struct expression *expr)
{
	struct readonly_probe_state state;
	struct expression *probe;
	struct symbol *ctype;
	bool ok;

	if (expr->ctype)
		return NULL;
	probe = clone_probe_expr_readonly(expr);
	if (!probe)
		return NULL;
	begin_readonly_probe(&state);
	ctype = evaluate_expression(probe);
	ok = end_readonly_probe(&state);
	if (!ok || !ctype || probe->type == EXPR_GENERIC)
		return NULL;
	return probe;
}

bool is_uneval_builtin_name(const char *name)
{
	return !strcmp(name, "__builtin_constant_p") ||
	       !strcmp(name, "__builtin_safe_p") ||
	       !strcmp(name, "__builtin_infer_alloc_token");
}

/*
 * Whether evaluating @expr may involve a function call or a statement
 * expression. Subexpressions that are never evaluated, e.g. the controlling
 * expression and the unselected associations of a generic selection, the
 * unchosen arm of __builtin_choose_expr(), dead arms of a conditional
 * operator with a constant condition, and short-circuited right-hand
 * operands of logical operators, are ignored.
 */
bool expr_has_call_or_stmt(struct expression *expr, int depth)
{
	if (!expr)
		return false;
	if (depth > 64)
		return true;

	switch (expr->type) {
	case EXPR_CALL: {
		struct expression *fn = expr->fn;
		const char *name = NULL;

		if (fn && fn->type == EXPR_PREOP && fn->op == '*' && fn->unop)
			fn = fn->unop;
		if (fn && fn->type == EXPR_SYMBOL) {
			if (fn->symbol && fn->symbol->ident)
				name = fn->symbol->ident->name;
			else if (fn->symbol_name)
				name = fn->symbol_name->name;
		}
		if (name) {
			if (is_uneval_builtin_name(name))
				return false;
			if (!strcmp(name, "__builtin_expect")) {
				struct expression *arg;

				FOR_EACH_PTR(expr->args, arg) {
					if (expr_has_call_or_stmt(arg, depth + 1))
						return true;
				} END_FOR_EACH_PTR(arg);
				return false;
			}
			if (!strcmp(name, "__builtin_choose_expr")) {
				struct expression *arg;
				int idx = 0, cond = -1;

				FOR_EACH_PTR(expr->args, arg) {
					if (idx == 0)
						cond = probe_truth_value(arg);
					else if ((cond < 0 || cond == (idx == 1)) &&
						 expr_has_call_or_stmt(arg, depth + 1))
						return true;
					idx++;
				} END_FOR_EACH_PTR(arg);
				return false;
			}
			if (!strcmp(name, "__builtin_object_size") ||
			    !strcmp(name, "__builtin_dynamic_object_size")) {
				struct expression *arg;
				int idx = 0;

				FOR_EACH_PTR(expr->args, arg) {
					if (idx < 2 &&
					    expr_has_call_or_stmt(arg, depth + 1))
						return true;
					idx++;
				} END_FOR_EACH_PTR(arg);
				return false;
			}
		}
		return true;
	}
	case EXPR_STATEMENT:
		return true;
	case EXPR_PREOP:
	case EXPR_POSTOP:
		return expr_has_call_or_stmt(expr->unop, depth + 1);
	case EXPR_DEREF:
		return expr_has_call_or_stmt(expr->deref, depth + 1);
	case EXPR_SLICE:
		return expr_has_call_or_stmt(expr->base, depth + 1);
	case EXPR_BINOP:
	case EXPR_COMPARE:
	case EXPR_COMMA:
	case EXPR_ASSIGNMENT:
		return expr_has_call_or_stmt(expr->left, depth + 1) ||
		       expr_has_call_or_stmt(expr->right, depth + 1);
	case EXPR_LOGICAL: {
		int cond;

		if (expr_has_call_or_stmt(expr->left, depth + 1))
			return true;
		cond = probe_truth_value(expr->left);
		if ((expr->op == SPECIAL_LOGICAL_AND && cond == 0) ||
		    (expr->op == SPECIAL_LOGICAL_OR && cond == 1))
			return false;
		return expr_has_call_or_stmt(expr->right, depth + 1);
	}
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		return expr_has_call_or_stmt(expr->cast_expression, depth + 1);
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		if (expr_has_call_or_stmt(expr->conditional, depth + 1))
			return true;
		switch (probe_truth_value(expr->conditional)) {
		case 0:
			return expr_has_call_or_stmt(expr->cond_false, depth + 1);
		case 1:
			return expr_has_call_or_stmt(expr->cond_true, depth + 1);
		}
		return expr_has_call_or_stmt(expr->cond_true, depth + 1) ||
		       expr_has_call_or_stmt(expr->cond_false, depth + 1);
	case EXPR_INITIALIZER: {
		struct expression *e;
		FOR_EACH_PTR(expr->expr_list, e) {
			if (expr_has_call_or_stmt(e, depth + 1))
				return true;
		} END_FOR_EACH_PTR(e);
		return false;
	}
	case EXPR_POS:
		return expr_has_call_or_stmt(expr->init_expr, depth + 1);
	case EXPR_IDENTIFIER:
		return expr_has_call_or_stmt(expr->ident_expression, depth + 1);
	case EXPR_INDEX:
		return expr_has_call_or_stmt(expr->idx_expression, depth + 1);
	case EXPR_GENERIC: {
		struct type_expression *map;
		struct expression *sel = probe_generic_selection(expr);

		if (sel)
			return expr_has_call_or_stmt(sel, depth + 1);
		if (expr_has_call_or_stmt(expr->def, depth + 1))
			return true;
		for (map = expr->map; map; map = map->next) {
			if (expr_has_call_or_stmt(map->expr, depth + 1))
				return true;
		}
		return false;
	}
	case EXPR_SYMBOL: {
		struct symbol *sym = expr->symbol;
		if (sym && !sym->ident && sym->initializer)
			return expr_has_call_or_stmt(sym->initializer, depth + 1);
		return false;
	}
	default:
		return false;
	}
}

static bool expr_list_has_reexam_type(struct expression_list *list)
{
	struct expression *arg;

	FOR_EACH_PTR(list, arg) {
		if (expr_has_reexam_type(arg))
			return true;
	} END_FOR_EACH_PTR(arg);
	return false;
}

static bool expr_needs_raw_snapshot(struct expression *expr)
{
	if (!expr)
		return false;
	switch (expr->type) {
	case EXPR_VALUE:
	case EXPR_FVALUE:
	case EXPR_STRING:
	case EXPR_SYMBOL:
		return false;
	default:
		return true;
	}
}

static bool expr_list_needs_raw_snapshot(struct expression_list *list)
{
	struct expression *arg;

	FOR_EACH_PTR(list, arg) {
		if (expr_needs_raw_snapshot(arg))
			return true;
	} END_FOR_EACH_PTR(arg);
	return false;
}

static int args_unevaluated(struct expression *expr)
{
	struct symbol *fntype = expr->fn->ctype->ctype.base_type;
	struct expression_list *raw_args = NULL;
	int rc;

	if (expr->raw_args) {
		if (expr->raw_args_gen != tag_def_gen) {
			struct expression_list *fresh_args = NULL;
			struct expression *raw, *fresh;

			FOR_EACH_PTR(expr->raw_args, raw) {
				fresh = clone_probe_expr(raw);
				if (!fresh) {
					free_ptr_list(&fresh_args);
					break;
				}
				add_expression(&fresh_args, fresh);
			} END_FOR_EACH_PTR(raw);
			if (fresh_args) {
				expr->args = fresh_args;
				expr->raw_args_gen = tag_def_gen;
			}
		}
	} else if (expr_list_needs_raw_snapshot(expr->args)) {
		struct expression *arg, *clone;

		FOR_EACH_PTR(expr->args, arg) {
			clone = clone_probe_expr(arg);
			if (!clone) {
				free_ptr_list(&raw_args);
				break;
			}
			add_expression(&raw_args, clone);
		} END_FOR_EACH_PTR(arg);
	}

	unevaluated_expr_depth++;
	rc = evaluate_arguments(fntype->arguments, expr->args);
	unevaluated_expr_depth--;

	if (rc && raw_args &&
	    (expr_list_has_reexam_type(expr->args) ||
	     expr_list_has_reexam_type(raw_args))) {
		expr->raw_args = raw_args;
		expr->raw_args_gen = tag_def_gen;
	} else {
		free_ptr_list(&raw_args);
	}
	return rc;
}

static int args_choose(struct expression *expr)
{
	struct symbol *sym = expr->fn->ctype;
	struct expression *arg, *args[3];
	bool cond;
	int n = 0;
	int rc = 1;

	FOR_EACH_PTR(expr->args, arg) {
		if (n == 3) {
			expression_error(expr, "too many arguments for %s",
					 show_ident(sym->ident));
			return 0;
		}
		args[n++] = arg;
	} END_FOR_EACH_PTR(arg);
	if (n < 3) {
		expression_error(expr, "not enough arguments for %s",
				 show_ident(sym->ident));
		return 0;
	}

	if (!evaluate_expression(args[0]))
		return 0;
	get_expression_value(args[0]);
	if (args[0]->type == EXPR_VALUE) {
		cond = args[0]->value || args[0]->value_hi;
	} else {
		expr_set_value(args[0], 0);
		args[0]->ctype = &int_ctype;
		cond = false;
	}

	if (cond) {
		if (!evaluate_expression(args[1]))
			rc = 0;
		unevaluated_expr_depth++;
		if (!evaluate_expression(args[2]))
			rc = 0;
		unevaluated_expr_depth--;
	} else {
		unevaluated_expr_depth++;
		if (!evaluate_expression(args[1]))
			rc = 0;
		unevaluated_expr_depth--;
		if (!evaluate_expression(args[2]))
			rc = 0;
	}
	return rc;
}

static int evaluate_choose(struct expression *expr)
{
	struct expression_list *list = expr->args;
	struct expression *arg, *args[3];
	int n = 0;

	/* there will be exactly 3; we'd already verified that */
	FOR_EACH_PTR(list, arg) {
		args[n++] = arg;
	} END_FOR_EACH_PTR(arg);

	*expr = (args[0]->type == EXPR_VALUE &&
		 (args[0]->value || args[0]->value_hi)) ? *args[1] : *args[2];

	return 1;
}

static int expand_expect(struct expression *expr, int cost)
{
	struct expression *arg = first_ptr_list((struct ptr_list *) expr->args);

	if (arg)
		*expr = *arg;
	return 0;
}

/*
 * __builtin_warning() has type "int" and always returns 1,
 * so that you can use it in conditionals or whatever
 */
static int expand_warning(struct expression *expr, int cost)
{
	struct expression *arg;
	struct expression_list *arglist = expr->args;

	FOR_EACH_PTR (arglist, arg) {
		/*
		 * Constant strings get printed out as a warning. By the
		 * time we get here, the EXPR_STRING has been fully 
		 * evaluated, so by now it's an anonymous symbol with a
		 * string initializer.
		 *
		 * Just for the heck of it, allow any constant string
		 * symbol.
		 */
		if (arg->type == EXPR_SYMBOL) {
			struct symbol *sym = arg->symbol;
			if (sym->initializer && sym->initializer->type == EXPR_STRING) {
				struct string *string = sym->initializer->string;
				warning(expr->pos, "%*s", string->length-1, string->data);
			}
			continue;
		}

		/*
		 * Any other argument is a conditional. If it's
		 * non-constant, or it is false, we exit and do
		 * not print any warning.
		 */
		if (arg->type != EXPR_VALUE)
			goto out;
		if (!arg->value)
			goto out;
	} END_FOR_EACH_PTR(arg);
out:
	expr_set_value(expr, 1);
	return 0;
}

/* The arguments are constant if the cost of all of them is zero */
static int expand_constant_p(struct expression *expr, int cost)
{
	if (cost && expand_conservative_const_only())
		return cost;
	expr_set_value(expr, !cost);
	return 0;
}

/* The arguments are safe, if their cost is less than SIDE_EFFECTS */
static int expand_safe_p(struct expression *expr, int cost)
{
	if (cost >= SIDE_EFFECTS && expand_conservative_const_only())
		return cost;
	expr_set_value(expr, cost < SIDE_EFFECTS);
	return 0;
}

static struct symbol_op constant_p_op = {
	.args = args_unevaluated,
	.evaluate = evaluate_to_int_const_expr,
	.expand = expand_constant_p
};

static struct symbol_op safe_p_op = {
	.args = args_unevaluated,
	.evaluate = evaluate_to_int_const_expr,
	.expand = expand_safe_p
};

static struct symbol_op warning_op = {
	.evaluate = evaluate_to_int_const_expr,
	.expand = expand_warning
};

static struct symbol_op expect_op = {
	.expand = expand_expect
};

static struct symbol_op choose_op = {
	.args = args_choose,
	.evaluate = evaluate_choose,
};

/* The argument is constant and valid if the cost is zero */
static int expand_bswap(struct expression *expr, int cost)
{
	struct expression *arg;
	long long val;

	if (cost)
		return cost;

	/* the arguments number & type have already been checked */
	arg = first_expression(expr->args);
	val = get_expression_value_silent(arg);
	switch (expr->ctype->bit_size) {
	case 16: val = bswap16(val); break;
	case 32: val = bswap32(val); break;
	case 64: val = bswap64(val); break;
	default: /* impossible error */
		return SIDE_EFFECTS;
	}

	expr_set_value(expr, val);
	return 0;
}

static struct symbol_op bswap_op = {
	.evaluate = evaluate_pure_unop,
	.expand = expand_bswap,
};


#define EXPAND_FINDBIT(name, zero_is_ub)			\
static int expand_##name(struct expression *expr, int cost)	\
{								\
	struct expression *arg;					\
	long long val;						\
								\
	if (cost)						\
		return cost;					\
								\
	arg = first_expression(expr->args);			\
	val = get_expression_value_silent(arg);			\
	if (zero_is_ub && !val)					\
		return SIDE_EFFECTS;				\
	switch (arg->ctype->bit_size) {				\
	case sizeof(int) * 8:					\
		val = __builtin_##name(val); break;		\
	case sizeof(long long) * 8:				\
		val = __builtin_##name##ll(val); break;		\
	default: /* impossible error */				\
		return SIDE_EFFECTS;				\
	}							\
								\
	expr_set_value(expr, val);				\
	return 0;						\
}								\
								\
static struct symbol_op name##_op = {				\
	.evaluate = evaluate_pure_unop,				\
	.expand = expand_##name,				\
}

EXPAND_FINDBIT(clz, 1);
EXPAND_FINDBIT(ctz, 1);
EXPAND_FINDBIT(clrsb, 0);
EXPAND_FINDBIT(ffs, 0);
EXPAND_FINDBIT(parity, 0);
EXPAND_FINDBIT(popcount, 0);

static int evaluate_fp_unop(struct expression *expr)
{
	struct expression *arg;

	if (!eval_args(expr, 1))
		return 0;

	arg = first_expression(expr->args);
	if (!is_float_type(arg->ctype)) {
		expression_error(expr, "non-floating-point argument in call to %s()",
			show_ident(expr->fn->ctype->ident));
		return 0;
	}
	return 1;
}

static struct symbol_op fp_unop_op = {
	.evaluate = evaluate_fp_unop,
};


static int expand_isdigit(struct expression *expr, int cost)
{
	struct expression *arg = first_expression(expr->args);
	long long val = get_expression_value_silent(arg);

	if (cost)
		return cost;

	expr_set_value(expr, (val >= '0') && (val <= '9'));
	return 0;
}

static struct symbol_op isdigit_op = {
	.evaluate = evaluate_pure_unop,
	.expand = expand_isdigit,
};


static int evaluate_overflow_gen(struct expression *expr, int ptr)
{
	struct expression *arg;
	int n = 0;

	/* there will be exactly 3; we'd already verified that */
	FOR_EACH_PTR(expr->args, arg) {
		struct symbol *type;

		n++;
		if (!arg || !(type = arg->ctype))
			return 0;
		// 1st & 2nd args must be a basic integer type
		// 3rd arg must be a pointer to such a type.
		if (n == 3 && ptr) {
			if (type->type == SYM_NODE)
				type = type->ctype.base_type;
			if (!type)
				return 0;
			if (type->type != SYM_PTR)
				goto err;
			type = type->ctype.base_type;
			if (!type)
				return 0;
		}
		if (type->type == SYM_NODE)
			type = type->ctype.base_type;
		if (!type)
			return 0;
		if (type->ctype.base_type != &int_type || type == &bool_ctype)
			goto err;
	} END_FOR_EACH_PTR(arg);

	// the builtin returns a bool
	expr->ctype = &bool_ctype;
	return 1;

err:
	sparse_error(arg->pos, "invalid type for argument %d:", n);
	info(arg->pos, "        %s", show_typename(arg->ctype));
	expr->ctype = &bad_ctype;
	return 0;
}

static int evaluate_overflow(struct expression *expr)
{
	return evaluate_overflow_gen(expr, 1);
}

static struct symbol_op overflow_op = {
	.args = args_triadic,
	.evaluate = evaluate_overflow,
};

static int evaluate_overflow_p(struct expression *expr)
{
	return evaluate_overflow_gen(expr, 0);
}

static struct symbol_op overflow_p_op = {
	.args = args_triadic,
	.evaluate = evaluate_overflow_p,
};


///
// Evaluate the arguments of 'generic' integer operators.
//
// Parameters with a complete type are used like in a normal prototype.
// The first parameter with a 'dynamic' type will be consider
// as polymorphic and for each calls will be instancied with the type
// of its effective argument.
// The next dynamic parameters will the use this polymorphic type.
// This allows to declare functions with some parameters having
// a type variably defined at call time:
//	int foo(int, T, T);
static int evaluate_generic_int_op(struct expression *expr)
{
	struct symbol *fntype = expr->fn->ctype->ctype.base_type;
	struct symbol_list *types = NULL;
	struct symbol *ctype = NULL;
	struct expression *arg;
	struct symbol *t;
	int n = 0;

	PREPARE_PTR_LIST(fntype->arguments, t);
	FOR_EACH_PTR(expr->args, arg) {
		n++;

		if (!is_dynamic_type(t)) {
			;
		} else if (!ctype) {
			// first 'dynamic' type, check that it's an integer
			t = arg->ctype;
			if (!t)
				return 0;
			if (t->type == SYM_NODE)
				t = t->ctype.base_type;
			if (!t)
				return 0;
			if (t->ctype.base_type != &int_type)
				goto err;

			// next 'dynamic' arguments will use this type
			ctype = t;
		} else {
			// use the previous 'dynamic' type
			t = ctype;
		}
		add_ptr_list(&types, t);
		NEXT_PTR_LIST(t);
	} END_FOR_EACH_PTR(arg);
	FINISH_PTR_LIST(t);
	return evaluate_arguments(types, expr->args);

err:
	sparse_error(arg->pos, "non-integer type for argument %d:", n);
	info(arg->pos, "        %s", show_typename(arg->ctype));
	expr->ctype = &bad_ctype;
	return 0;
}

struct symbol_op generic_int_op = {
	.args = args_prototype,
	.evaluate = evaluate_generic_int_op,
};


static struct symbol *make_atomic_ptr_type(struct position pos,
					   struct symbol *target,
					   unsigned long mods,
					   struct ident *as)
{
	struct symbol *ptr = alloc_symbol(pos, SYM_PTR);
	ptr->ctype.base_type = target;
	ptr->ctype.modifiers = mods;
	ptr->ctype.as = as;
	ptr->bit_size = bits_in_pointer;
	ptr->ctype.alignment = pointer_alignment;
	return ptr;
}

static bool is_atomic_ptr_arith_op(const struct ident *id)
{
	if (!id)
		return false;
	return !strcmp(id->name, "__atomic_fetch_add") ||
	       !strcmp(id->name, "__atomic_fetch_sub") ||
	       !strcmp(id->name, "__atomic_add_fetch") ||
	       !strcmp(id->name, "__atomic_sub_fetch") ||
	       !strcmp(id->name, "__sync_fetch_and_add") ||
	       !strcmp(id->name, "__sync_fetch_and_sub") ||
	       !strcmp(id->name, "__sync_add_and_fetch") ||
	       !strcmp(id->name, "__sync_sub_and_fetch");
}

static int eval_atomic_common(struct expression *expr)
{
	struct symbol *fntype = expr->fn->ctype->ctype.base_type;
	bool ptr_arith = is_atomic_ptr_arith_op(expr->fn->ctype->ident);
	struct symbol_list *types = NULL;
	struct symbol *ctype = NULL;
	struct symbol *valtype = NULL;
	struct symbol *aptr = NULL;
	struct symbol *t;
	struct expression *arg;
	int n = 0;

	// The number of arguments has already be verified.
	// The first arg must be a pointer to an integral or pointer type.
	PREPARE_PTR_LIST(fntype->arguments, t);
	FOR_EACH_PTR(expr->args, arg) {
		if (++n == 1) {
			struct symbol *proto_ptr = t ? t->ctype.base_type : NULL;
			unsigned long proto_mods = MOD_VOLATILE;
			if (proto_ptr && proto_ptr->ctype.base_type)
				proto_mods = proto_ptr->ctype.base_type->ctype.modifiers;
			aptr = arg->ctype;
			if (!aptr)
				return 0;
			if (aptr->type == SYM_NODE)
				aptr = aptr->ctype.base_type;
			if (!aptr)
				return 0;
			if (aptr->type != SYM_PTR)
				goto err;
			ctype = examine_pointer_target(aptr);
			if (!ctype)
				return 0;
			if (ctype->type != SYM_PTR && ctype->ctype.base_type != &int_type &&
			    !is_int_type(ctype) && !is_restricted_type(ctype) &&
			    !(ptr_arith && is_fouled_type(ctype)))
				goto err;
			valtype = ctype;
			{
				struct symbol *rc = ctype;

				while (rc && (rc->type == SYM_NODE ||
					      rc->type == SYM_ENUM))
					rc = rc->ctype.base_type;
				if (is_restricted_type(rc) || is_fouled_type(rc)) {
					if (ptr_arith) {
						if (Wbitwise)
							warning(arg->pos,
								"%s degrades to integer",
								show_typename(ctype));
						valtype = rc->type == SYM_FOULED ?
							  &int_ctype :
							  rc->ctype.base_type;
					}
				}
			}
			if (aptr->ctype.modifiers & MOD_NOCAST) {
				struct symbol *node = alloc_symbol(arg->pos, SYM_NODE);
				node->bit_size = valtype->bit_size;
				node->bitint_width = valtype->bitint_width;
				node->rank = valtype->rank;
				node->ctype.alignment = valtype->ctype.alignment;
				node->ctype.base_type = valtype;
				node->ctype.modifiers = MOD_NOCAST;
				if (valtype->type != SYM_PTR)
					node->ctype.modifiers |=
						valtype->ctype.modifiers &
						(MOD_SPECIFIER | MOD_UNSIGNED | MOD_SIGNED);
				valtype = node;
			}
			t = make_atomic_ptr_type(
				arg->pos, ctype,
				proto_mods | (aptr->ctype.modifiers & (MOD_ATOMIC | MOD_NOCAST | MOD_NODEREF)),
				aptr->ctype.as);
		} else if (!t) {
			break;
		} else if (is_dynamic_type(t)) {
			if (n == 2 && ptr_arith && ctype->type == SYM_PTR &&
			    arg->ctype && is_int_type(arg->ctype))
				t = ssize_t_ctype;
			else
				t = valtype;
		} else if (t == &ptr_ctype || t->ctype.base_type == &ptr_ctype) {
			t = make_atomic_ptr_type(arg->pos, ctype,
						 aptr->ctype.modifiers & MOD_NOCAST, NULL);
		} else if (t == &const_ptr_ctype || t->ctype.base_type == &const_ptr_ctype) {
			t = make_atomic_ptr_type(arg->pos, ctype,
						 MOD_CONST | (aptr->ctype.modifiers & MOD_NOCAST), NULL);
		}
		add_ptr_list(&types, t);
		NEXT_PTR_LIST(t);
	} END_FOR_EACH_PTR(arg);
	FINISH_PTR_LIST(t);

	if (!expr->ctype)	// set the return type, if needed
		expr->ctype = valtype;
	return evaluate_arguments(types, expr->args);

err:
	sparse_error(arg->pos, "invalid type for argument %d:", n);
	info(arg->pos, "        %s", show_typename(arg->ctype));
	expr->ctype = &bad_ctype;
	return 0;
}

static struct symbol_op atomic_op = {
	.args = args_prototype,
	.evaluate = eval_atomic_common,
};


///
// expand __builtin_object_size()
//
// :note: type 1 and type 3 are not supported because the
//	needed information isn't available after evaluation.
static int expand_object_size(struct expression *expr, int cost)
{
	struct expression *arg = first_expression(expr->args);
	struct expression *arg1 = ptr_list_nth(expr->args, 1);
	int type;
	unsigned long long val = ~0ULL, off = 0;
	int hops = 0;

	if (!arg1)
		return UNSAFE;
	if (arg1->type != EXPR_VALUE) {
		if (expand_conservative_const_mode())
			return UNSAFE;
		type = get_expression_value_silent(arg1);
		if (arg1->type != EXPR_VALUE)
			return UNSAFE;
	} else {
		type = arg1->value;
	}

	while (arg) {
		if (++hops > 64) {
			val = ~0ULL;
			break;
		}
		switch (arg->type) {
		case EXPR_IMPLIED_CAST:
		case EXPR_CAST:
			// ignore those
			arg = arg->cast_expression;
			continue;
		case EXPR_BINOP:
			// a constant add is (maybe) an offset
			if (!arg->right || arg->op != '+' || arg->right->type != EXPR_VALUE)
				break;
			if (arg->right->ctype && arg->right->ctype->bit_size > 0 &&
			    arg->right->ctype->bit_size < 64 &&
			    is_signed_type(arg->right->ctype))
				off += (unsigned long long)sign_extend(
					arg->right->value,
					arg->right->ctype->bit_size);
			else
				off += arg->right->value;
			arg = arg->left;
			continue;
		case EXPR_PREOP:
			if (arg->op == '(') {
				arg = arg->unop;
				continue;
			}
			// a deref is just intermediate variable
			// and so the offset needs to be zeroed.
			if (arg->op == '*') {
				struct expression *parent = arg;
				arg = arg->unop;
				if (!arg)
					break;
				switch (arg->type) {
				case EXPR_SYMBOL:
					arg = arg->symbol ? arg->symbol->initializer : NULL;
					if (arg == parent) {
						// stop at self-initialized vars
						// and do not expand them.
						arg = NULL;
						val = ~0ULL;
						break;
					}
					continue;
				default:
					off = 0;
					break;
				}
			}
			break;
		case EXPR_SYMBOL: {
			// the symbol we're looking after
			int bytes;
			if (!arg->symbol)
				break;
			examine_symbol_type(arg->symbol);
			bytes = bits_to_bytes(arg->symbol->bit_size);
			val = bytes >= 0 ? (unsigned long long)bytes : ~0ULL;
			break;
		}
		case EXPR_CALL:
			// use alloc_size() attribute but only after linearization.
			return UNSAFE;
		default:
			break;
		}
		break;
	}

	if (val == ~0ULL && expand_conservative_const_blocked())
		return UNSAFE;

	if (val == ~0ULL)
		val = (type & 2) ? 0 : val;
	else if (type & 1)
		return UNSAFE;
	else
		val = (off > val) ? 0 : val - off;

	if (expr->ctype && expr->ctype->bit_size > 0)
		val &= bits_mask(expr->ctype->bit_size);
	expr->flags |= CEF_SET_ICE;
	expr_set_value(expr, val);
	return 0;
}

bool bos_arg1_is_uneval(struct expression *arg1)
{
	struct readonly_probe_state state;
	struct expression *probe;
	bool ok;

	if (!arg1)
		return false;
	if (arg1->type == EXPR_VALUE)
		return !(arg1->value & 1);
	probe = clone_probe_expr_readonly(arg1);
	if (!probe)
		return false;
	begin_readonly_probe(&state);
	expand_expression_const_inline_conservative(probe);
	ok = end_readonly_probe(&state);
	return ok && probe->type == EXPR_VALUE && !(probe->value & 1);
}

static int args_object_size(struct expression *expr)
{
	struct symbol *sym = expr->fn->ctype;
	struct symbol *fntype = sym->ctype.base_type;
	struct expression *arg, *args[2];
	bool uneval = false;
	int n = 0;

	FOR_EACH_PTR(expr->args, arg) {
		if (n == 2) {
			expression_error(expr, "too many arguments for %s",
					 show_ident(sym->ident));
			return 0;
		}
		args[n++] = arg;
	} END_FOR_EACH_PTR(arg);
	if (n < 2) {
		expression_error(expr, "not enough arguments for %s",
				 show_ident(sym->ident));
		return 0;
	}

	if (!evaluate_expression(args[1]))
		return 0;
	if (bos_arg1_is_uneval(args[1]) && !expr_has_call_or_stmt(args[0], 0))
		uneval = true;

	if (uneval) {
		struct expression *raw0 = NULL;
		struct symbol *arg0_type;

		expr->bos_uneval = 1;
		if (expr->raw_args) {
			if (expr->raw_args_gen != tag_def_gen) {
				struct expression *fresh0 = clone_probe_expr(
					first_expression(expr->raw_args));
				if (fresh0) {
					struct expression_list *new_args = NULL;

					add_expression(&new_args, fresh0);
					add_expression(&new_args, args[1]);
					expr->args = new_args;
					args[0] = fresh0;
					expr->raw_args_gen = tag_def_gen;
				}
			}
		} else if (expr_needs_raw_snapshot(args[0])) {
			raw0 = clone_probe_expr(args[0]);
		}

		unevaluated_expr_depth++;
		arg0_type = evaluate_expression(args[0]);
		if (!arg0_type) {
			unevaluated_expr_depth--;
			return 0;
		}
		if (raw0 && (expr_has_reexam_type(args[0]) ||
			     expr_has_reexam_type(raw0))) {
			add_expression(&expr->raw_args, raw0);
			expr->raw_args_gen = tag_def_gen;
		}
		{
			int rc = evaluate_arguments(fntype->arguments, expr->args);
			unevaluated_expr_depth--;
			return rc;
		}
	}

	return evaluate_arguments(fntype->arguments, expr->args);
}

static struct symbol_op object_size_op = {
	.args = args_object_size,
	.expand = expand_object_size,
};

static struct symbol_op infer_alloc_token_op;

bool is_uneval_builtin_call(struct expression *expr)
{
	struct symbol *sym;

	if (!expr || expr->type != EXPR_CALL || !expr->fn)
		return false;
	sym = expr->fn->ctype;
	if (!sym)
		return false;
	if (sym->op == &constant_p_op || sym->op == &safe_p_op ||
	    sym->op == &infer_alloc_token_op)
		return true;
	return sym->op == &object_size_op && expr->bos_uneval;
}

bool is_constant_p_call(struct expression *expr)
{
	struct symbol *sym;

	if (!expr || expr->type != EXPR_CALL || !expr->fn)
		return false;
	sym = expr->fn->ctype;
	return sym && sym->op == &constant_p_op;
}

int builtin_no_mode2_collapse(struct expression *expr)
{
	struct symbol *sym;

	if (!expr || expr->type != EXPR_CALL || !expr->fn)
		return 0;
	sym = expr->fn->ctype;
	if (!sym)
		return 0;
	if (sym->op == &constant_p_op || sym->op == &safe_p_op ||
	    sym->op == &object_size_op)
		return -1;
	return 0;
}

void reexamine_uneval_builtin_args(struct expression *expr)
{
	struct symbol *sym, *fntype;
	struct expression *raw, *fresh;
	struct expression_list *new_args = NULL;

	if (!expr || expr->type != EXPR_CALL || !expr->raw_args ||
	    expr->raw_args_gen == tag_def_gen)
		return;
	if (!expr->fn || !expr->fn->ctype)
		return;
	sym = expr->fn->ctype;
	fntype = sym->ctype.base_type;
	if (!fntype)
		return;

	if (sym->op == &object_size_op) {
		struct expression *raw0 = first_expression(expr->raw_args);
		struct expression *arg1 = ptr_list_nth(expr->args, 1);

		int rc;

		fresh = clone_probe_expr_readonly(raw0);
		if (!fresh)
			return;
		add_expression(&new_args, fresh);
		if (arg1)
			add_expression(&new_args, arg1);
		suppress_warnings++;
		suppress_errors++;
		suppress_type_warn_defer++;
		unevaluated_expr_depth++;
		/* Convert the replayed arguments like args_object_size() does. */
		rc = evaluate_arguments(fntype->arguments, new_args);
		unevaluated_expr_depth--;
		suppress_type_warn_defer--;
		suppress_errors--;
		suppress_warnings--;
		if (!rc) {
			free_ptr_list(&new_args);
			return;
		}
		expr->args = new_args;
		expr->raw_args_gen = tag_def_gen;
		return;
	}

	FOR_EACH_PTR(expr->raw_args, raw) {
		fresh = clone_probe_expr_readonly(raw);
		if (!fresh) {
			free_ptr_list(&new_args);
			return;
		}
		add_expression(&new_args, fresh);
	} END_FOR_EACH_PTR(raw);
	suppress_warnings++;
	suppress_errors++;
	suppress_type_warn_defer++;
	unevaluated_expr_depth++;
	if (evaluate_arguments(fntype->arguments, new_args)) {
		expr->args = new_args;
		expr->raw_args_gen = tag_def_gen;
	} else {
		free_ptr_list(&new_args);
	}
	unevaluated_expr_depth--;
	suppress_type_warn_defer--;
	suppress_errors--;
	suppress_warnings--;
}

static int evaluate_infer_alloc_token(struct expression *expr)
{
	expr->flags |= CEF_SET_ICE;
	return 1;
}

static int expand_infer_alloc_token(struct expression *expr, int cost)
{
	expr->flags = CEF_SET_ICE;
	expr_set_value(expr, 0);
	return 0;
}

static struct symbol_op infer_alloc_token_op = {
	.args = args_unevaluated,
	.evaluate = evaluate_infer_alloc_token,
	.expand = expand_infer_alloc_token,
};

static int args_va_start(struct expression *expr)
{
	struct symbol *sym = expr->fn->ctype;
	bool is_c23 = !strcmp(show_ident(sym->ident), "__builtin_c23_va_start");
	int n = expression_list_size(expr->args);
	struct expression *arg;
	int i = 0;

	if (n < 1 || (!is_c23 && standard < STANDARD_C23 && n < 2)) {
		expression_error(expr, "not enough arguments for %s",
				 show_ident(sym->ident));
		return 0;
	}
	if (!is_c23 && n > 2) {
		expression_error(expr, "too many arguments for %s",
				 show_ident(sym->ident));
		return 0;
	}
	FOR_EACH_PTR(expr->args, arg) {
		if (i == 1 && !is_c23) {
			if (!evaluate_expression(arg))
				return 0;
		}
		i++;
	} END_FOR_EACH_PTR(arg);
	return 1;
}

static int evaluate_va_start(struct expression *expr)
{
	struct expression *ap = first_expression(expr->args);
	struct symbol *fntype = current_fn ? current_fn->ctype.base_type : NULL;
	struct expression *assign, *rhs;

	if (current_fn && current_fn->type == SYM_FN)
		fntype = current_fn;
	if (!fntype || !fntype->variadic) {
		expression_error(expr, "'va_start' used in function with fixed args");
		return 1;
	}

	if (!evaluate_expression(ap) || !valid_type(ap->ctype))
		return 1;
	{
		struct symbol *atype = ap->ctype;
		while (atype && atype->type == SYM_NODE)
			atype = atype->ctype.base_type;
		if (atype != &ptr_ctype) {
			expression_error(expr, "incorrect type in 'va_start'");
			return 1;
		}
	}

	rhs = alloc_expression(expr->pos, EXPR_VALUE);
	rhs->ctype = &ptr_ctype;
	rhs->value = 0;

	assign = alloc_expression(expr->pos, EXPR_ASSIGNMENT);
	assign->op = '=';
	assign->left = ap;
	assign->right = rhs;
	evaluate_expression(assign);

	expr->type = EXPR_CAST;
	expr->cast_type = &void_ctype;
	expr->cast_expression = assign;
	expr->ctype = &void_ctype;
	return 1;
}

static struct symbol_op va_start_op = {
	.args = args_va_start,
	.evaluate = evaluate_va_start,
};

static int args_counted_by_ref(struct expression *expr)
{
	return eval_args(expr, 1);
}

static int expand_counted_by_ref(struct expression *expr, int cost)
{
	expr_set_value(expr, 0);
	return 0;
}

static struct symbol_op counted_by_ref_op = {
	.args = args_counted_by_ref,
	.expand = expand_counted_by_ref,
};

static int evaluate_strlen(struct expression *expr)
{
	struct expression *arg = first_expression(expr->args);

	if (arg && arg->type == EXPR_SYMBOL)
		arg = arg->symbol->initializer;
	if (arg && arg->type == EXPR_STRING && arg->string->length)
		expr->flags |= CEF_ICE;
	return 1;
}

static int expand_strlen(struct expression *expr, int cost)
{
	struct expression *arg = first_expression(expr->args);

	if (!arg)
		return UNSAFE;
	if (arg->type == EXPR_SYMBOL)
		arg = arg->symbol->initializer;
	if (!arg || arg->type != EXPR_STRING || !arg->string->length)
		return UNSAFE;

	expr->flags |= CEF_SET_ICE;
	expr_set_value(expr, strlen(arg->string->data));
	return 0;
}

static struct symbol_op strlen_op = {
	.evaluate = evaluate_strlen,
	.expand = expand_strlen,
};

/*
 * Builtin functions
 */
static struct symbol size_t_alias;
static struct symbol uint32_alias;
static struct symbol uint64_alias;

static struct symbol *get_ctype(struct symbol *sym)
{
	if (sym == &size_t_alias)
		return size_t_ctype;
	if (sym == &uint32_alias)
		return uint32_ctype;
	if (sym == &uint64_alias)
		return uint64_ctype;
	return sym;
}

static void declare_builtin(int stream, const struct builtin_fn *entry)
{
	struct symbol *sym = create_symbol(stream, entry->name, SYM_NODE, NS_SYMBOL);
	struct symbol *fun = alloc_symbol(sym->pos, SYM_FN);
	struct symbol *arg;
	int i;

	sym->ctype.base_type = fun;
	sym->ctype.modifiers = MOD_TOPLEVEL | entry->mods;
	sym->builtin = 1;
	sym->op = entry->op;
	if (entry->op == &va_start_op)
		sym->context_dependent = 1;

	fun->ctype.base_type = get_ctype(entry->ret_type);
	fun->variadic = entry->variadic;

	for (i = 0; i < ARRAY_SIZE(entry->args) && (arg = entry->args[i]); i++) {
		struct symbol *anode = alloc_symbol(sym->pos, SYM_NODE);
		anode->ctype.base_type = get_ctype(arg);
		add_symbol(&fun->arguments, anode);
	}
}

void declare_builtins(int stream, const struct builtin_fn tbl[])
{
	if (!tbl)
		return;

	while (tbl->name)
		declare_builtin(stream, tbl++);
}

static const struct builtin_fn builtins_common[] = {
#define size_t_ctype	&size_t_alias
#define uint32_t_ctype	&uint32_alias
#define uint64_t_ctype	&uint64_alias
#define va_list_ctype	&ptr_ctype
#define vol_ptr		&volatile_ptr_ctype
#define cv_ptr		&const_volatile_ptr_ctype
	{ "__atomic_add_fetch", NULL, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_always_lock_free", &bool_ctype, 0, { size_t_ctype, cv_ptr }},
	{ "__atomic_and_fetch", NULL, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_clear", &void_ctype, 0, { vol_ptr, &int_ctype }},
	{ "__atomic_compare_exchange", &bool_ctype, 0, { vol_ptr, &ptr_ctype, &const_ptr_ctype, &bool_ctype, &int_ctype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_compare_exchange_n", &bool_ctype, 0, { vol_ptr, &ptr_ctype, &dyntype, &bool_ctype, &int_ctype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_exchange", &void_ctype, 0, { vol_ptr, &const_ptr_ctype, &ptr_ctype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_exchange_n", NULL, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_fetch_add", NULL, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_fetch_and", NULL, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_fetch_nand",NULL, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_fetch_or",  NULL, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_fetch_sub", NULL, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_fetch_xor", NULL, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_is_lock_free", &bool_ctype, 0, { size_t_ctype, cv_ptr }},
	{ "__atomic_load", &void_ctype, 0, { cv_ptr, &ptr_ctype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_load_n", NULL, 0, { cv_ptr, &int_ctype }, .op = &atomic_op },
	{ "__atomic_nand_fetch",NULL, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_or_fetch",  NULL, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_signal_fence", &void_ctype, 0, { &int_ctype }},
	{ "__atomic_store", &void_ctype, 0, { vol_ptr, &const_ptr_ctype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_store_n", &void_ctype, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_sub_fetch", NULL, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__atomic_test_and_set", &bool_ctype, 0, { vol_ptr, &int_ctype }},
	{ "__atomic_thread_fence", &void_ctype, 0, { &int_ctype }},
	{ "__atomic_xor_fetch", NULL, 0, { vol_ptr, &dyntype, &int_ctype }, .op = &atomic_op },
	{ "__builtin_choose_expr", NULL, 1, .op = &choose_op },
	{ "__builtin_constant_p", NULL, 1, .op = &constant_p_op },
	{ "__builtin_expect", &long_ctype, 0, { &long_ctype ,&long_ctype }, .op = &expect_op },
	{ "__builtin_safe_p", NULL, 1, .op = &safe_p_op },
	{ "__builtin_warning", NULL, 1, .op = &warning_op },

	{ "__builtin_abort", &void_ctype, 0, .mods = MOD_NORETURN },
	{ "__builtin_abs", &int_ctype , 0, { &int_ctype }},
	{ "__builtin_add_overflow", &bool_ctype, 1, .op = &overflow_op },
	{ "__builtin_add_overflow_p", &bool_ctype, 1, .op = &overflow_p_op },
	{ "__builtin_alloca", &ptr_ctype, 0, { size_t_ctype }},
	{ "__builtin_alloca_uninitialized", &ptr_ctype, 0, { size_t_ctype }},
	{ "__builtin_bcmp", &int_ctype , 0, { &const_ptr_ctype, &const_ptr_ctype, size_t_ctype }},
	{ "__builtin_bcopy", &void_ctype, 0, { &const_ptr_ctype, &ptr_ctype, size_t_ctype }},
	{ "__builtin_bswap16", &ushort_ctype, 0, { &ushort_ctype }, .op = &bswap_op },
	{ "__builtin_bswap32", uint32_t_ctype, 0, { uint32_t_ctype }, .op = &bswap_op },
	{ "__builtin_bswap64", uint64_t_ctype, 0, { uint64_t_ctype }, .op = &bswap_op },
	{ "__builtin_bzero", &void_ctype, 0, { &ptr_ctype, size_t_ctype }},
	{ "__builtin_calloc", &ptr_ctype, 0, { size_t_ctype, size_t_ctype }},
	{ "__builtin_counted_by_ref", &ptr_ctype, 1, .op = &counted_by_ref_op },
	{ "__builtin_clrsb", &int_ctype, 0, { &int_ctype }, .op = &clrsb_op },
	{ "__builtin_clrsbl", &int_ctype, 0, { &long_ctype }, .op = &clrsb_op },
	{ "__builtin_clrsbll", &int_ctype, 0, { &llong_ctype }, .op = &clrsb_op },
	{ "__builtin_clz", &int_ctype, 0, { &uint_ctype }, .op = &clz_op },
	{ "__builtin_clzl", &int_ctype, 0, { &ulong_ctype }, .op = &clz_op },
	{ "__builtin_clzll", &int_ctype, 0, { &ullong_ctype }, .op = &clz_op },
	{ "__builtin_ctz", &int_ctype, 0, { &uint_ctype }, .op = &ctz_op },
	{ "__builtin_ctzl", &int_ctype, 0, { &ulong_ctype }, .op = &ctz_op },
	{ "__builtin_ctzll", &int_ctype, 0, { &ullong_ctype }, .op = &ctz_op },
	{ "__builtin_dynamic_object_size", size_t_ctype, 0, { &const_ptr_ctype, &int_ctype }, .op = &object_size_op},
	{ "__builtin_exit", &void_ctype, 0, { &int_ctype }, .mods = MOD_NORETURN },
	{ "__builtin_extract_return_addr", &ptr_ctype, 0, { &ptr_ctype }},
	{ "__builtin_fabs", &double_ctype, 0, { &double_ctype }},
	{ "__builtin_ffs", &int_ctype, 0, { &int_ctype }, .op = &ffs_op },
	{ "__builtin_ffsl", &int_ctype, 0, { &long_ctype }, .op = &ffs_op },
	{ "__builtin_ffsll", &int_ctype, 0, { &llong_ctype }, .op = &ffs_op },
	{ "__builtin_fma", &double_ctype, 0, { &double_ctype, &double_ctype, &double_ctype }},
	{ "__builtin_fmaf", &float_ctype, 0, { &float_ctype, &float_ctype, &float_ctype }},
	{ "__builtin_fmal", &ldouble_ctype, 0, { &ldouble_ctype, &ldouble_ctype, &ldouble_ctype }},
	{ "__builtin_frame_address", &ptr_ctype, 0, { &uint_ctype }},
	{ "__builtin_free", &void_ctype, 0, { &ptr_ctype }},
	{ "__builtin_has_attribute", &int_ctype, 1 },
	{ "__builtin_huge_val", &double_ctype, 0 },
	{ "__builtin_huge_valf", &float_ctype, 0 },
	{ "__builtin_huge_vall", &ldouble_ctype, 0 },
	{ "__builtin_index", &string_ctype, 0, { &const_string_ctype, &int_ctype }},
	{ "__builtin_inf", &double_ctype, 0 },
	{ "__builtin_inff", &float_ctype, 0 },
	{ "__builtin_infer_alloc_token", size_t_ctype, 1, .op = &infer_alloc_token_op },
	{ "__builtin_infl", &ldouble_ctype, 0 },
	{ "__builtin_isdigit", &int_ctype, 0, { &int_ctype }, .op = &isdigit_op },
	{ "__builtin_isfinite", &int_ctype, 1, .op = &fp_unop_op },
	{ "__builtin_isgreater", &int_ctype, 0, { &float_ctype, &float_ctype }},
	{ "__builtin_isgreaterequal", &int_ctype, 0, { &float_ctype, &float_ctype }},
	{ "__builtin_isinf", &int_ctype, 1, .op = &fp_unop_op },
	{ "__builtin_isinf_sign", &int_ctype, 1, .op = &fp_unop_op },
	{ "__builtin_isless", &int_ctype, 0, { &float_ctype, &float_ctype }},
	{ "__builtin_islessequal", &int_ctype, 0, { &float_ctype, &float_ctype }},
	{ "__builtin_islessgreater", &int_ctype, 0, { &float_ctype, &float_ctype }},
	{ "__builtin_isnan", &int_ctype, 1, .op = &fp_unop_op },
	{ "__builtin_isnormal", &int_ctype, 1, .op = &fp_unop_op },
	{ "__builtin_isunordered", &int_ctype, 0, { &float_ctype, &float_ctype }},
	{ "__builtin_labs", &long_ctype, 0, { &long_ctype }},
	{ "__builtin_llabs", &llong_ctype, 0, { &llong_ctype }},
	{ "__builtin_malloc", &ptr_ctype, 0, { size_t_ctype }},
	{ "__builtin_memchr", &ptr_ctype, 0, { &const_ptr_ctype, &int_ctype, size_t_ctype }},
	{ "__builtin_memcmp", &int_ctype, 0, { &const_ptr_ctype, &const_ptr_ctype, size_t_ctype }},
	{ "__builtin_memcpy", &ptr_ctype, 0, { &ptr_ctype, &const_ptr_ctype, size_t_ctype }},
	{ "__builtin_memmove", &ptr_ctype, 0, { &ptr_ctype, &const_ptr_ctype, size_t_ctype }},
	{ "__builtin_mempcpy", &ptr_ctype, 0, { &ptr_ctype, &const_ptr_ctype, size_t_ctype }},
	{ "__builtin_memset", &ptr_ctype, 0, { &ptr_ctype, &int_ctype, size_t_ctype }},
	{ "__builtin_mul_overflow", &bool_ctype, 1, .op = &overflow_op },
	{ "__builtin_mul_overflow_p", &bool_ctype, 1, .op = &overflow_p_op },
	{ "__builtin_nan", &double_ctype, 0, { &const_string_ctype }},
	{ "__builtin_nanf", &float_ctype, 0, { &const_string_ctype }},
	{ "__builtin_nanl", &ldouble_ctype, 0, { &const_string_ctype }},
	{ "__builtin_object_size", size_t_ctype, 0, { &const_ptr_ctype, &int_ctype }, .op = &object_size_op},
	{ "__builtin_parity", &int_ctype, 0, { &uint_ctype }, .op = &parity_op },
	{ "__builtin_parityl", &int_ctype, 0, { &ulong_ctype }, .op = &parity_op },
	{ "__builtin_parityll", &int_ctype, 0, { &ullong_ctype }, .op = &parity_op },
	{ "__builtin_popcount", &int_ctype, 0, { &uint_ctype }, .op = &popcount_op },
	{ "__builtin_popcountl", &int_ctype, 0, { &ulong_ctype }, .op = &popcount_op },
	{ "__builtin_popcountll", &int_ctype, 0, { &ullong_ctype }, .op = &popcount_op },
	{ "__builtin_prefetch", &void_ctype, 1, { &const_ptr_ctype }},
	{ "__builtin_printf", &int_ctype, 1, { &const_string_ctype }},
	{ "__builtin_puts", &int_ctype, 0, { &const_string_ctype }},
	{ "__builtin_realloc", &ptr_ctype, 0, { &ptr_ctype, size_t_ctype }},
	{ "__builtin_return_address", &ptr_ctype, 0, { &uint_ctype }},
	{ "__builtin_rindex", &string_ctype, 0, { &const_string_ctype, &int_ctype }},
	{ "__builtin_sadd_overflow", &bool_ctype, 0, { &int_ctype, &int_ctype, &int_ptr_ctype }},
	{ "__builtin_saddl_overflow", &bool_ctype, 0, { &long_ctype, &long_ctype, &long_ptr_ctype }},
	{ "__builtin_saddll_overflow", &bool_ctype, 0, { &llong_ctype, &llong_ctype, &llong_ptr_ctype }},
	{ "__builtin_signbit", &int_ctype, 1 , .op = &fp_unop_op },
	{ "__builtin_smul_overflow", &bool_ctype, 0, { &int_ctype, &int_ctype, &int_ptr_ctype }},
	{ "__builtin_smull_overflow", &bool_ctype, 0, { &long_ctype, &long_ctype, &long_ptr_ctype }},
	{ "__builtin_smulll_overflow", &bool_ctype, 0, { &llong_ctype, &llong_ctype, &llong_ptr_ctype }},
	{ "__builtin_snprintf", &int_ctype, 1, { &string_ctype, size_t_ctype, &const_string_ctype }},
	{ "__builtin_sprintf", &int_ctype, 1, { &string_ctype, &const_string_ctype }},
	{ "__builtin_ssub_overflow", &bool_ctype, 0, { &int_ctype, &int_ctype, &int_ptr_ctype }},
	{ "__builtin_ssubl_overflow", &bool_ctype, 0, { &long_ctype, &long_ctype, &long_ptr_ctype }},
	{ "__builtin_ssubll_overflow", &bool_ctype, 0, { &llong_ctype, &llong_ctype, &llong_ptr_ctype }},
	{ "__builtin_stpcpy", &string_ctype, 0, { &string_ctype, &const_string_ctype }},
	{ "__builtin_stpncpy", &string_ctype, 0, { &string_ctype, &const_string_ctype, size_t_ctype }},
	{ "__builtin_strcasecmp", &int_ctype, 0, { &const_string_ctype, &const_string_ctype }},
	{ "__builtin_strcasestr", &string_ctype, 0, { &const_string_ctype, &const_string_ctype }},
	{ "__builtin_strcat", &string_ctype, 0, { &string_ctype, &const_string_ctype }},
	{ "__builtin_strchr", &string_ctype, 0, { &const_string_ctype, &int_ctype }},
	{ "__builtin_strcmp", &int_ctype, 0, { &const_string_ctype, &const_string_ctype }},
	{ "__builtin_strcpy", &string_ctype, 0, { &string_ctype, &const_string_ctype }},
	{ "__builtin_strcspn", size_t_ctype, 0, { &const_string_ctype, &const_string_ctype }},
	{ "__builtin_strdup", &string_ctype, 0, { &const_string_ctype }},
	{ "__builtin_strlen", size_t_ctype, 0, { &const_string_ctype }, .op = &strlen_op},
	{ "__builtin_strncasecmp", &int_ctype, 0, { &const_string_ctype, &const_string_ctype, size_t_ctype }},
	{ "__builtin_strncat", &string_ctype, 0, { &string_ctype, &const_string_ctype, size_t_ctype }},
	{ "__builtin_strncmp", &int_ctype, 0, { &const_string_ctype, &const_string_ctype, size_t_ctype }},
	{ "__builtin_strncpy", &string_ctype, 0, { &string_ctype, &const_string_ctype, size_t_ctype }},
	{ "__builtin_strndup", &string_ctype, 0, { &const_string_ctype, size_t_ctype }},
	{ "__builtin_strnstr", &string_ctype, 0, { &const_string_ctype, &const_string_ctype, size_t_ctype }},
	{ "__builtin_strpbrk", &string_ctype, 0, { &const_string_ctype, &const_string_ctype }},
	{ "__builtin_strrchr", &string_ctype, 0, { &const_string_ctype, &int_ctype }},
	{ "__builtin_strspn", size_t_ctype, 0, { &const_string_ctype, &const_string_ctype }},
	{ "__builtin_strstr", &string_ctype, 0, { &const_string_ctype, &const_string_ctype }},
	{ "__builtin_sub_overflow", &bool_ctype, 1, .op = &overflow_op },
	{ "__builtin_sub_overflow_p", &bool_ctype, 1, .op = &overflow_p_op },
	{ "__builtin_thread_pointer", &ptr_ctype, 0 },
	{ "__builtin_trap", &void_ctype, 0, .mods = MOD_NORETURN },
	{ "__builtin_uadd_overflow", &bool_ctype, 0, { &uint_ctype, &uint_ctype, &uint_ptr_ctype }},
	{ "__builtin_uaddl_overflow", &bool_ctype, 0, { &ulong_ctype, &ulong_ctype, &ulong_ptr_ctype }},
	{ "__builtin_uaddll_overflow", &bool_ctype, 0, { &ullong_ctype, &ullong_ctype, &ullong_ptr_ctype }},
	{ "__builtin_umul_overflow", &bool_ctype, 0, { &uint_ctype, &uint_ctype, &uint_ptr_ctype }},
	{ "__builtin_umull_overflow", &bool_ctype, 0, { &ulong_ctype, &ulong_ctype, &ulong_ptr_ctype }},
	{ "__builtin_umulll_overflow", &bool_ctype, 0, { &ullong_ctype, &ullong_ctype, &ullong_ptr_ctype }},
	{ "__builtin_unreachable", &void_ctype, 0, .mods = MOD_NORETURN },
	{ "__builtin_usub_overflow", &bool_ctype, 0, { &uint_ctype, &uint_ctype, &uint_ptr_ctype }},
	{ "__builtin_usubl_overflow", &bool_ctype, 0, { &ulong_ctype, &ulong_ctype, &ulong_ptr_ctype }},
	{ "__builtin_usubll_overflow", &bool_ctype, 0, { &ullong_ctype, &ullong_ctype, &ullong_ptr_ctype }},
	{ "__builtin_c23_va_start", &void_ctype, 1, .op = &va_start_op },
	{ "__builtin_va_arg_pack_len", &int_ctype, 0 },
	{ "__builtin_va_start", &void_ctype, 1, .op = &va_start_op },
	{ "__builtin_vprintf", &int_ctype, 0, { &const_string_ctype, va_list_ctype }},
	{ "__builtin_vsnprintf", &int_ctype, 0, { &string_ctype, size_t_ctype, &const_string_ctype, va_list_ctype }},
	{ "__builtin_vsprintf", &int_ctype, 0, { &string_ctype, &const_string_ctype, va_list_ctype }},

	{ "__builtin___memcpy_chk", &ptr_ctype, 0, { &ptr_ctype, &const_ptr_ctype, size_t_ctype, size_t_ctype }},
	{ "__builtin___memmove_chk", &ptr_ctype, 0, { &ptr_ctype, &const_ptr_ctype, size_t_ctype, size_t_ctype }},
	{ "__builtin___mempcpy_chk", &ptr_ctype, 0, { &ptr_ctype, &const_ptr_ctype, size_t_ctype, size_t_ctype }},
	{ "__builtin___memset_chk", &ptr_ctype, 0, { &ptr_ctype, &int_ctype, size_t_ctype, size_t_ctype }},
	{ "__builtin___snprintf_chk", &int_ctype, 1, { &string_ctype, size_t_ctype, &int_ctype , size_t_ctype, &const_string_ctype }},
	{ "__builtin___sprintf_chk", &int_ctype, 1, { &string_ctype, &int_ctype, size_t_ctype, &const_string_ctype }},
	{ "__builtin___stpcpy_chk", &string_ctype, 0, { &string_ctype, &const_string_ctype, size_t_ctype }},
	{ "__builtin___strcat_chk", &string_ctype, 0, { &string_ctype, &const_string_ctype, size_t_ctype }},
	{ "__builtin___strcpy_chk", &string_ctype, 0, { &string_ctype, &const_string_ctype, size_t_ctype }},
	{ "__builtin___strncat_chk", &string_ctype, 0, { &string_ctype, &const_string_ctype, size_t_ctype, size_t_ctype }},
	{ "__builtin___strncpy_chk", &string_ctype, 0, { &string_ctype, &const_string_ctype, size_t_ctype, size_t_ctype }},
	{ "__builtin___vsnprintf_chk", &int_ctype, 0, { &string_ctype, size_t_ctype, &int_ctype, size_t_ctype, &const_string_ctype, va_list_ctype }},
	{ "__builtin___vsprintf_chk", &int_ctype, 0, { &string_ctype, &int_ctype, size_t_ctype, &const_string_ctype, va_list_ctype }},

	{ "__sync_add_and_fetch", NULL, 1, { vol_ptr, &dyntype }, .op = &atomic_op },
	{ "__sync_and_and_fetch", NULL, 1, { vol_ptr, &dyntype }, .op = &atomic_op },
	{ "__sync_bool_compare_and_swap", &bool_ctype, 1, { vol_ptr, &dyntype, &dyntype }, .op = &atomic_op},
	{ "__sync_fetch_and_add", NULL, 1, { vol_ptr, &dyntype }, .op = &atomic_op },
	{ "__sync_fetch_and_and", NULL, 1, { vol_ptr, &dyntype }, .op = &atomic_op },
	{ "__sync_fetch_and_nand", NULL, 1, { vol_ptr, &dyntype }, .op = &atomic_op },
	{ "__sync_fetch_and_or", NULL, 1, { vol_ptr, &dyntype }, .op = &atomic_op },
	{ "__sync_fetch_and_sub", NULL, 1, { vol_ptr, &dyntype }, .op = &atomic_op },
	{ "__sync_fetch_and_xor", NULL, 1, { vol_ptr, &dyntype }, .op = &atomic_op },
	{ "__sync_lock_release", &void_ctype, 1, { vol_ptr }, .op = &atomic_op },
	{ "__sync_lock_test_and_set", NULL, 1, { vol_ptr, &dyntype }, .op = &atomic_op },
	{ "__sync_nand_and_fetch", NULL, 1, { vol_ptr, &dyntype }, .op = &atomic_op },
	{ "__sync_or_and_fetch", NULL, 1, { vol_ptr, &dyntype }, .op = &atomic_op },
	{ "__sync_sub_and_fetch", NULL, 1, { vol_ptr, &dyntype }, .op = &atomic_op },
	{ "__sync_synchronize", &void_ctype, 0 },
	{ "__sync_val_compare_and_swap", NULL, 1, { vol_ptr, &dyntype, &dyntype }, .op = &atomic_op },
	{ "__sync_xor_and_fetch", NULL, 1, { vol_ptr, &dyntype }, .op = &atomic_op },

	{ }
};

void init_builtins(int stream)
{
	declare_builtins(stream, builtins_common);
	declare_builtins(stream, arch_target->builtins);
	init_linearized_builtins(stream);
}
