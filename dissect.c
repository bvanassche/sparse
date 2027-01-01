/*
 * sparse/dissect.c
 *
 * Started by Oleg Nesterov <oleg@redhat.com>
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

#include <string.h>
#include "dissect.h"

#define	U_VOID	 0x00
#define	U_SELF	((1 << U_SHIFT) - 1)
#define	U_MASK	(U_R_VAL | U_W_VAL | U_R_AOF)

#define	DO_LIST(l__, p__, expr__)		\
	do {					\
		typeof(l__->list[0]) p__;	\
		FOR_EACH_PTR(l__, p__)		\
			expr__;			\
		END_FOR_EACH_PTR(p__);		\
	} while (0)

#define	DO_2_LIST(l1__,l2__, p1__,p2__, expr__)	\
	do {					\
		typeof(l1__->list[0]) p1__;	\
		typeof(l2__->list[0]) p2__;	\
		PREPARE_PTR_LIST(l1__, p1__);	\
		FOR_EACH_PTR(l2__, p2__)	\
			expr__;			\
			NEXT_PTR_LIST(p1__);	\
		END_FOR_EACH_PTR(p2__);		\
		FINISH_PTR_LIST(p1__);		\
	} while (0)


typedef unsigned usage_t;

struct symbol *dissect_ctx;

static struct reporter *reporter;

static void do_sym_list(struct symbol_list *list);

static struct symbol
	*base_type(struct symbol *sym),
	*do_initializer(struct symbol *type, struct expression *expr),
	*do_expression(usage_t mode, struct expression *expr),
	*do_statement(usage_t mode, struct statement *stmt);

static inline int is_ptr(struct symbol *type)
{
	return type->type == SYM_PTR || type->type == SYM_ARRAY;
}

static inline usage_t u_rval(usage_t mode)
{
	return mode & (U_R_VAL | (U_MASK << U_SHIFT))
		? U_R_VAL : 0;
}

static inline usage_t u_addr(usage_t mode)
{
	return mode = mode & U_MASK
		? U_R_AOF | (mode & U_W_AOF) : 0;
}

static usage_t u_lval(struct symbol *type)
{
	int wptr = is_ptr(type) && !(type->ctype.modifiers & MOD_CONST);
	return wptr || type == &bad_ctype
		? U_W_AOF | U_R_VAL : U_R_VAL;
}

static usage_t fix_mode(struct symbol *type, usage_t mode)
{
	mode &= (U_SELF | (U_SELF << U_SHIFT));

	switch (type->type) {
		case SYM_BASETYPE:
			if (!type->ctype.base_type)
				break;
		case SYM_ENUM:
		case SYM_BITFIELD:
			if (mode & U_MASK)
				mode &= U_SELF;
		default:

		break; case SYM_FN:
			if (mode & U_R_VAL)
				mode |= U_R_AOF;
			mode &= ~(U_R_VAL | U_W_AOF);

		break; case SYM_ARRAY:
			if (mode & (U_MASK << U_SHIFT))
				mode >>= U_SHIFT;
			else if (mode != U_W_VAL)
				mode = u_addr(mode);
	}

	if (!(mode & U_R_AOF))
		mode &= ~U_W_AOF;

	return mode;
}

static struct symbol *report_member(usage_t mode, struct position *pos,
					struct symbol *type, struct symbol *mem)
{
	struct symbol *ret = mem->ctype.base_type;

	if (mem->ident || mem->type == SYM_BAD)
		reporter->r_member(fix_mode(ret, mode), pos, type, mem);

	return ret;
}

static void flush_pending_su(struct symbol *su);

static void report_implicit_rec(usage_t mode, struct position *pos,
				struct symbol *type,
				const struct sym_visit_frame *active)
{
	struct sym_visit_frame frame;

	if (!type || (type->type != SYM_STRUCT && type->type != SYM_UNION))
		return;

	if (sym_visit_active(active, type))
		return;

	flush_pending_su(type);

	if (type->ident != NULL)
		reporter->r_member(mode, pos, type, NULL);

	frame.sym = type;
	frame.prev = active;

	DO_LIST(type->symbol_list, mem,
		report_implicit_rec(mode, pos, base_type(mem), &frame));
}

static void report_implicit(usage_t mode, struct position *pos, struct symbol *type)
{
	report_implicit_rec(mode, pos, type, NULL);
}

static inline struct symbol *expr_symbol(struct expression *expr)
{
	struct symbol *sym = expr->symbol;

	if (!sym) {
		sym = lookup_symbol(expr->symbol_name, NS_SYMBOL);

		if (!sym) {
			sym = alloc_symbol(expr->pos, SYM_BAD);
			bind_symbol(sym, expr->symbol_name, NS_SYMBOL);
			sym->kind = expr->op ?: 'v'; /* see EXPR_CALL */
		}
	}

	if (!sym->ctype.base_type)
		sym->ctype.base_type = &bad_ctype;

	return sym;
}

static struct symbol *report_symbol(usage_t mode, struct expression *expr)
{
	struct symbol *sym = expr_symbol(expr);
	struct symbol *ret = base_type(sym);

	if (0 && ret->type == SYM_ENUM)
		return report_member(mode, &expr->pos, ret, expr->symbol);

	reporter->r_symbol(fix_mode(ret, mode), &expr->pos, sym);

	return ret;
}

static bool deanon(struct symbol *base, struct ident *node, struct symbol *parent)
{
	struct ident *pi = parent ? parent->ident : NULL;
	char name[256];

	if (!node) {
		base->ident = pi;
		return false;
	}

	snprintf(name, sizeof(name), "%.*s:%.*s",
		pi ? pi->len : 0, pi ? pi->name : NULL, node->len, node->name);

	base->ident = built_in_ident(name);
	return true;
}

static void report_memdef(struct symbol *sym, struct symbol *mem)
{
	mem->kind = 'm';
	if (sym && mem->ident)
		reporter->r_memdef(sym, mem);
}

static bool dissect_reaches_cycle_rec(struct symbol *sym,
				      struct symbol *target, int depth)
{
	while (sym) {
		if (sym == target || sym->typeof_resolving)
			return true;
		if (depth++ > 256)
			return false;
		switch (sym->type) {
		case SYM_NODE:
		case SYM_BITFIELD:
		case SYM_RESTRICT:
		case SYM_FOULED:
		case SYM_PTR:
		case SYM_ARRAY:
		case SYM_TYPEOF:
		case SYM_TYPEOF_UNQUAL:
			sym = sym->ctype.base_type;
			continue;
		case SYM_FN: {
			struct symbol *arg;

			FOR_EACH_PTR(sym->arguments, arg) {
				if (dissect_reaches_cycle_rec(arg, target, depth + 1))
					return true;
			} END_FOR_EACH_PTR(arg);
			sym = sym->ctype.base_type;
			continue;
		}
		default:
			return false;
		}
	}
	return false;
}

static bool dissect_reaches_cycle(struct symbol *sym,
				  struct symbol *target, int depth)
{
	return dissect_reaches_cycle_rec(sym, target, depth);
}

static void active_push(struct symbol ***active, struct symbol **stack_buf,
			int *nactive, int *cap, struct symbol *sym)
{
	if (*nactive >= *cap) {
		int new_cap = *cap * 2;
		struct symbol **buf;

		if (*active == stack_buf) {
			buf = malloc(new_cap * sizeof(*buf));
			if (!buf)
				die("out of memory");
			memcpy(buf, stack_buf, *nactive * sizeof(*buf));
		} else {
			buf = realloc(*active, new_cap * sizeof(*buf));
			if (!buf)
				die("out of memory");
		}
		*active = buf;
		*cap = new_cap;
	}
	(*active)[(*nactive)++] = sym;
}

/*
 * Number of examine_sym_node() invocations that are still resolving the
 * type chain of their node. Struct and union members are only examined
 * when no such resolution is in progress: a member may legitimately refer
 * back to a type that is being resolved, e.g. a pointer typedef or a
 * typeof() of an object whose type is a pointer to the struct.
 */
static int dissect_resolving;

struct dissect_pending_su {
	struct dissect_pending_su *next;
	struct symbol *base, *parent, *ctx;
	unsigned int saved_examined : 1;
	unsigned int saved_needs_reexam : 1;
};

static struct dissect_pending_su *dissect_pending, **dissect_pending_tail =
	&dissect_pending;

static void examine_sym_node(struct symbol *node, struct symbol *parent);

static void examine_su_members(struct symbol *base, struct symbol *parent,
			       unsigned int saved_examined,
			       unsigned int saved_needs_reexam)
{
	struct symbol *dctx = dissect_ctx;

	if (toplevel(base->scope))
		dissect_ctx = NULL;

	if (base->ident)
		parent = base;
	DO_LIST(base->symbol_list, mem,
		mem->kind = 'm');
	DO_LIST(base->symbol_list, mem,
		examine_sym_node(mem, parent));
	base->examined = saved_examined;
	base->needs_reexam = saved_needs_reexam;
	DO_LIST(base->symbol_list, mem,
		report_memdef(parent, mem));
	dissect_ctx = dctx;
}

static void defer_su_members(struct symbol *base, struct symbol *parent)
{
	struct dissect_pending_su *p = malloc(sizeof(*p));

	if (!p)
		die("out of memory");
	p->next = NULL;
	p->base = base;
	p->parent = parent;
	p->ctx = dissect_ctx;
	p->saved_examined = base->examined;
	p->saved_needs_reexam = base->needs_reexam;
	/*
	 * Prevent show_typename() -> examine_pointer_target() ->
	 * examine_struct_union_type() from resolving SYM_TYPEOF members in
	 * place before dissect visits them.
	 */
	base->examined = 1;
	base->needs_reexam = 0;
	*dissect_pending_tail = p;
	dissect_pending_tail = &p->next;
}

static void run_pending_su(struct dissect_pending_su *p)
{
	struct symbol *dctx = dissect_ctx;

	dissect_ctx = p->ctx;
	examine_su_members(p->base, p->parent,
			   p->saved_examined, p->saved_needs_reexam);
	dissect_ctx = dctx;
	free(p);
}

static void flush_pending_su(struct symbol *su)
{
	struct dissect_pending_su **pp, *p;

	if (!su || (su->type != SYM_STRUCT && su->type != SYM_UNION))
		return;
	for (pp = &dissect_pending; (p = *pp) != NULL; pp = &p->next) {
		if (p->base == su) {
			*pp = p->next;
			if (!p->next)
				dissect_pending_tail = pp;
			run_pending_su(p);
			return;
		}
	}
}

static void examine_pending_su_members(void)
{
	static int draining;
	struct dissect_pending_su *p;

	if (draining)
		return;
	draining = 1;
	while ((p = dissect_pending) != NULL) {
		dissect_pending = p->next;
		if (!dissect_pending)
			dissect_pending_tail = &dissect_pending;
		run_pending_su(p);
	}
	draining = 0;
}

static void examine_sym_node(struct symbol *node, struct symbol *parent)
{
	struct ident *name = node->ident;
	struct symbol *base;
	struct symbol *stack_active[64];
	struct symbol **active = stack_active;
	int nactive = 0, cap = 64, i, resolving = 1;

	if (node->visited)
		return;
	node->visited = 1;
	if (node->type != SYM_STRUCT && node->type != SYM_UNION &&
	    node->kind != 'm')
		node->kind = 'v';
	dissect_resolving++;
	if (node->type != SYM_STRUCT && node->type != SYM_UNION &&
	    !node->typeof_resolving) {
		node->typeof_resolving = 1;
		active_push(&active, stack_active, &nactive, &cap, node);
	}

	while ((base = node->ctype.base_type) != NULL)
		switch (base->type) {
		case SYM_TYPEOF:
		case SYM_TYPEOF_UNQUAL: {
			struct symbol *res;

			if (base->typeof_resolving) {
				node->ctype.base_type = &bad_ctype;
				break;
			}
			base->typeof_resolving = 1;
			node->ctype.base_type = &bad_ctype;
			res = base->initializer ?
				do_expression(U_VOID, base->initializer) :
				base->ctype.base_type;
			if (sym_extra_get(base, typeof_mode) && res) {
				struct symbol *orig_res = res;
				struct symbol *mtype;

				while (res && res->type == SYM_NODE)
					res = res->ctype.base_type;
				if (res && (res->type == SYM_TYPEOF ||
					    res->type == SYM_TYPEOF_UNQUAL)) {
					struct symbol tmp = { .type = SYM_NODE };

					tmp.ctype.base_type = res;
					examine_sym_node(&tmp, parent);
					res = tmp.ctype.base_type;
				} else {
					res = orig_res;
				}
				if (res) {
					mtype = sym_extra_get(base, typeof_mode)->to_mode(res);
					if (mtype)
						res = mtype;
				}
			}
			if (dissect_reaches_cycle(res, node, 0))
				res = &bad_ctype;
			base->typeof_resolving = 0;
			node->ctype.base_type = res;
			break;
		}

		case SYM_NODE:
			if (base->typeof_resolving)
				node->ctype.base_type = &bad_ctype;
			else
				node->ctype.base_type = base->ctype.base_type;
			break;

		case SYM_BITFIELD:
		case SYM_RESTRICT:
			if (base->typeof_resolving) {
				node->ctype.base_type = &bad_ctype;
				break;
			}
			base->typeof_resolving = 1;
			active_push(&active, stack_active, &nactive, &cap, base);
			node = base;
			break;

		case SYM_ARRAY:
		case SYM_PTR:
			if (base->typeof_resolving) {
				node->ctype.base_type = &bad_ctype;
				break;
			}
			if (base->type == SYM_ARRAY)
				do_expression(U_R_VAL, base->array_size);
			base->typeof_resolving = 1;
			active_push(&active, stack_active, &nactive, &cap, base);
			node = base;
			break;

		case SYM_FN:
			if (node->kind != 'm')
				node->kind = 'f';
			if (base->typeof_resolving) {
				node->ctype.base_type = &bad_ctype;
				break;
			}
			base->typeof_resolving = 1;
			active_push(&active, stack_active, &nactive, &cap, base);
			node = base;
			break;

		case SYM_STRUCT: case SYM_UNION: //case SYM_ENUM:
			base->kind = 's';
			if (!base->symbol_list)
				goto out;
			if (base->inspected)
				goto out;
			base->inspected = 1;

			/*
			 * The type chain of this node has been resolved; the
			 * members may refer back to it.
			 */
			for (i = 0; i < nactive; i++)
				active[i]->typeof_resolving = 0;
			nactive = 0;
			dissect_resolving--;
			resolving = 0;
			{
				struct symbol *dctx = dissect_ctx;

				if (toplevel(base->scope))
					dissect_ctx = NULL;
				if (base->ident || deanon(base, name, parent))
					reporter->r_symdef(base);
				dissect_ctx = dctx;
			}
			if (dissect_resolving) {
				defer_su_members(base, parent);
			} else {
				unsigned int saved_examined = base->examined;
				unsigned int saved_needs_reexam =
					base->needs_reexam;

				base->examined = 1;
				base->needs_reexam = 0;
				examine_su_members(base, parent,
						   saved_examined,
						   saved_needs_reexam);
			}
			goto out;
		default:
			goto out;
		}
out:
	for (i = 0; i < nactive; i++)
		active[i]->typeof_resolving = 0;
	if (active != stack_active)
		free(active);
	if (resolving)
		dissect_resolving--;
	if (!dissect_resolving)
		examine_pending_su_members();
}

static struct symbol *base_type(struct symbol *sym)
{
	if (!sym)
		return &bad_ctype;

	if (sym->type == SYM_NODE)
		examine_sym_node(sym, NULL);

	return sym->ctype.base_type	// builtin_fn_type
		?: &bad_ctype;
}

static struct symbol *__lookup_member_rec(struct symbol *type,
					  struct ident *name, int *p_addr,
					  const struct sym_visit_frame *active)
{
	struct sym_visit_frame frame;
	struct symbol *node;
	int addr = 0;

	if (!type)
		return NULL;
	/* Skip cyclic anonymous struct or union members. */
	if (sym_visit_active(active, type))
		return NULL;
	frame.sym = type;
	frame.prev = active;
	flush_pending_su(type);
	FOR_EACH_PTR(type->symbol_list, node)
		if (!name) {
			if (addr == *p_addr)
				return node;
		}
		else if (node->ident == NULL) {
			if (!node->visited) {
				node->kind = 'm';
				examine_sym_node(node, type->ident ? type : NULL);
			}
			node = __lookup_member_rec(node->ctype.base_type, name,
						   NULL, &frame);
			if (node)
				goto found;
		}
		else if (node->ident == name) {
found:
			if (p_addr)
				*p_addr = addr;
			return node;
		}
		addr++;
	END_FOR_EACH_PTR(node);

	return NULL;
}

static struct symbol *__lookup_member(struct symbol *type, struct ident *name,
				      int *p_addr)
{
	return __lookup_member_rec(type, name, p_addr, NULL);
}

static struct symbol *lookup_member(struct symbol *type, struct ident *name, int *addr)
{
	struct symbol *mem = __lookup_member(type, name, addr);

	if (!mem) {
		static struct symbol bad_member = {
			.type = SYM_BAD,
			.ctype.base_type = &bad_ctype,
			.kind = 'm',
		};

		if (!type->symbol_list)
			type->scope = file_scope;

		mem = &bad_member;
		mem->ident = name;
	} else if (!mem->visited) {
		mem->kind = 'm';
		examine_sym_node(mem, type->ident ? type : NULL);
	}

	return mem;
}

static struct expression *peek_preop(struct expression *expr, int op)
{
	do {
		if (expr->type != EXPR_PREOP)
			break;
		if (expr->op == op)
			return expr->unop;
		if (expr->op == '(')
			expr = expr->unop;
		else
			break;
	} while (expr);

	return NULL;
}

static struct symbol *do_expression(usage_t mode, struct expression *expr)
{
	struct symbol *ret = &int_ctype;

again:
	if (expr) switch (expr->type) {
	default:
		warning(expr->pos, "bad expr->type: %d", expr->type);

	case EXPR_TYPE:		// [struct T]; Why ???
	case EXPR_VALUE:
	case EXPR_FVALUE:

	break; case EXPR_LABEL:
		ret = &label_ctype;

	break; case EXPR_STRING:
		ret = &string_ctype;

	break; case EXPR_STATEMENT:
		ret = do_statement(mode, expr->statement);

	break; case EXPR_SIZEOF: case EXPR_ALIGNOF: case EXPR_PTRSIZEOF:
		do_expression(U_VOID, expr->cast_expression);

	break; case EXPR_COMMA:
		do_expression(U_VOID, expr->left);
		ret = do_expression(mode, expr->right);

	break; case EXPR_CAST: case EXPR_FORCE_CAST: case EXPR_IMPLIED_CAST:
		ret = base_type(expr->cast_type);
		do_initializer(ret, expr->cast_expression);

	break; case EXPR_COMPARE: case EXPR_LOGICAL:
		mode = u_rval(mode);
		do_expression(mode, expr->left);
		do_expression(mode, expr->right);

	break; case EXPR_CONDITIONAL: //case EXPR_SELECT:
		do_expression(expr->cond_true
					? U_R_VAL : U_R_VAL | mode,
				expr->conditional);
		ret = do_expression(mode, expr->cond_true);
		ret = do_expression(mode, expr->cond_false);

	break; case EXPR_CALL:
		if (expr->fn->type == EXPR_SYMBOL)
			expr->fn->op = 'f'; /* for expr_symbol() */
		ret = do_expression(U_R_PTR, expr->fn);
		if (is_ptr(ret))
			ret = ret->ctype.base_type;
		DO_2_LIST(ret->arguments, expr->args, arg, val,
			do_expression(u_lval(base_type(arg)), val));
		ret = ret->type == SYM_FN ? base_type(ret)
			: &bad_ctype;

	break; case EXPR_ASSIGNMENT:
		mode |= U_W_VAL | U_R_VAL;
		if (expr->op == '=')
			mode &= ~U_R_VAL;
		ret = do_expression(mode, expr->left);
		report_implicit(mode, &expr->pos, ret);
		mode = expr->op == '='
			? u_lval(ret) : U_R_VAL;
		do_expression(mode, expr->right);

	break; case EXPR_BINOP: {
		struct symbol *l, *r;
		mode |= u_rval(mode);
		l = do_expression(mode, expr->left);
		r = do_expression(mode, expr->right);
		if (expr->op != '+' && expr->op != '-')
			;
		else if (!is_ptr_type(r))
			ret = l;
		else if (!is_ptr_type(l))
			ret = r;
	}

	break; case EXPR_PREOP: case EXPR_POSTOP: {
		struct expression *unop = expr->unop;

		switch (expr->op) {
		case SPECIAL_INCREMENT:
		case SPECIAL_DECREMENT:
			mode |= U_W_VAL | U_R_VAL;
		default:
			mode |= u_rval(mode);
		case '(':
			ret = do_expression(mode, unop);

		break; case '&':
			if ((expr = peek_preop(unop, '*')))
				goto again;
			ret = alloc_symbol(unop->pos, SYM_PTR);
			ret->ctype.base_type =
				do_expression(u_addr(mode), unop);

		break; case '*':
			if ((expr = peek_preop(unop, '&')))
				goto again;
			if (mode & (U_MASK << U_SHIFT))
				mode |= U_R_VAL;
			mode <<= U_SHIFT;
			if (mode & (U_R_AOF << U_SHIFT))
				mode |= U_R_VAL;
			if (mode & (U_W_VAL << U_SHIFT))
				mode |= U_W_AOF;
			ret = do_expression(mode, unop);
			ret = is_ptr(ret) ? base_type(ret)
				: &bad_ctype;
		}
	}

	break; case EXPR_DEREF: {
		struct symbol *p_type;
		usage_t p_mode;

		p_mode = mode & U_SELF;
		if (!(mode & U_MASK) && (mode & (U_MASK << U_SHIFT)))
			p_mode = U_R_VAL;
		p_type = do_expression(p_mode, expr->deref);

		ret = report_member(mode, &expr->pos, p_type,
			lookup_member(p_type, expr->member, NULL));
	}

	break; case EXPR_OFFSETOF: {
		struct symbol *in = base_type(expr->in);

		do {
			if (expr->op == '.') {
				in = report_member(U_VOID, &expr->pos, in,
					lookup_member(in, expr->ident, NULL));
			} else {
				do_expression(U_R_VAL, expr->index);
				in = base_type(in);
			}
		} while ((expr = expr->down));
	}

	break; case EXPR_GENERIC: {
		struct type_expression *map;

		do_expression(U_VOID, expr->control);

		for (map = expr->map; map; map = map->next)
			ret = do_expression(mode, map->expr);
		if (expr->def)
			ret = do_expression(mode, expr->def);
	}

	break; case EXPR_HAS_ATTRIBUTE:
		if (expr->has_attr_expr)
			do_expression(mode, expr->has_attr_expr);

	break; case EXPR_SYMBOL:
		ret = report_symbol(mode, expr);
	}

	return ret;
}

static void do_asm_xputs(usage_t mode, struct asm_operand_list *xputs)
{
	DO_LIST(xputs, op, do_expression(U_W_AOF | mode, op->expr));
}

static struct symbol *do_statement(usage_t mode, struct statement *stmt)
{
	struct symbol *ret = &void_ctype;

	if (stmt) switch (stmt->type) {
	default:
		warning(stmt->pos, "bad stmt->type: %d", stmt->type);

	case STMT_NONE:
	case STMT_RANGE:
	case STMT_CONTEXT:

	break; case STMT_DECLARATION:
		do_sym_list(stmt->declaration);

	break; case STMT_EXPRESSION:
		ret = do_expression(mode, stmt->expression);

	break; case STMT_RETURN: {
		struct symbol *type = dissect_ctx->ctype.base_type;
		do_expression(u_lval(base_type(type)), stmt->expression);
	}

	break; case STMT_ASM:
		do_expression(U_R_VAL, stmt->asm_string);
		do_asm_xputs(U_W_VAL, stmt->asm_outputs);
		do_asm_xputs(U_R_VAL, stmt->asm_inputs);

	break; case STMT_COMPOUND: {
		int count;

		count = statement_list_size(stmt->stmts);
		DO_LIST(stmt->stmts, st,
			ret = do_statement(--count ? U_VOID : mode, st));
	}

	break; case STMT_ITERATOR:
		do_sym_list(stmt->iterator_syms);
		do_statement(U_VOID, stmt->iterator_pre_statement);
		do_expression(U_R_VAL, stmt->iterator_pre_condition);
		do_statement(U_VOID, stmt->iterator_post_statement);
		do_statement(U_VOID, stmt->iterator_statement);
		do_expression(U_R_VAL, stmt->iterator_post_condition);

	break; case STMT_IF:
		do_expression(U_R_VAL, stmt->if_conditional);
		do_statement(U_VOID, stmt->if_true);
		do_statement(U_VOID, stmt->if_false);

	break; case STMT_SWITCH:
		do_expression(U_R_VAL, stmt->switch_expression);
		do_statement(U_VOID, stmt->switch_statement);

	break; case STMT_CASE:
		do_expression(U_R_VAL, stmt->case_expression);
		do_expression(U_R_VAL, stmt->case_to);
		do_statement(U_VOID, stmt->case_statement);

	break; case STMT_GOTO:
		do_expression(U_R_PTR, stmt->goto_expression);

	break; case STMT_LABEL:
		do_statement(mode, stmt->label_statement);

	}

	return ret;
}

static struct symbol *do_initializer(struct symbol *type, struct expression *expr)
{
	struct symbol *m_type;
	struct expression *m_expr;
	int m_addr;

	if (expr) switch (expr->type) {
	default:
		do_expression(u_lval(type), expr);

	break; case EXPR_INDEX:
		do_initializer(base_type(type), expr->idx_expression);

	break; case EXPR_INITIALIZER:
		m_addr = 0;
		FOR_EACH_PTR(expr->expr_list, m_expr) {
			if (type->type == SYM_ARRAY) {
				m_type = base_type(type);
				if (m_expr->type == EXPR_INDEX)
					m_expr = m_expr->idx_expression;
			} else {
				int *m_atop = &m_addr;

				m_type = type;
				while (m_expr->type == EXPR_IDENTIFIER) {
					m_type = report_member(U_W_VAL, &m_expr->pos, m_type,
							lookup_member(m_type, m_expr->expr_ident, m_atop));
					m_expr = m_expr->ident_expression;
					m_atop = NULL;
				}

				if (m_atop) {
					m_type = report_member(U_W_VAL, &m_expr->pos, m_type,
							lookup_member(m_type, NULL, m_atop));
				}

				if (m_expr->type != EXPR_INITIALIZER)
					report_implicit(U_W_VAL, &m_expr->pos, m_type);
			}
			do_initializer(m_type, m_expr);
			m_addr++;
		} END_FOR_EACH_PTR(m_expr);
	}

	return type;
}

static inline bool is_macro(struct symbol *sym)
{
	return (sym->namespace == NS_MACRO || sym->namespace == NS_UNDEF);
}

static inline bool is_typedef(struct symbol *sym)
{
	return (sym->namespace == NS_TYPEDEF);
}

static inline struct symbol *do_symbol(struct symbol *sym)
{
	struct symbol *type;
	struct symbol *dctx = dissect_ctx;
	struct statement *stmt;

	if (sym->reported)
		return base_type(sym);
	sym->reported = 1;
	type = base_type(sym);
	reporter->r_symdef(sym);

	switch (type->type) {
	default:
		if (!sym->initializer)
			break;
		reporter->r_symbol(U_W_VAL, &sym->pos, sym);
		if (!dctx)
			dissect_ctx = sym;
		do_initializer(type, sym->initializer);
		dissect_ctx = dctx;

	break; case SYM_FN:
		stmt = sym->ctype.modifiers & MOD_INLINE
			? type->inline_stmt : type->stmt;
		if (!stmt)
			break;

		if (dctx)
			sparse_error(dctx->pos, "dissect_ctx change %s -> %s",
				show_ident(dctx->ident), show_ident(sym->ident));

		dissect_ctx = sym;
		do_sym_list(type->arguments);
		do_statement(U_VOID, stmt);
		dissect_ctx = dctx;
	}

	return type;
}

static void do_sym_list(struct symbol_list *list)
{
	DO_LIST(list, sym, do_symbol(sym));
}

static inline bool valid_namespace(enum namespace ns)
{
	return (ns == NS_TYPEDEF || ns == NS_MACRO || ns == NS_UNDEF || ns == NS_STRUCT || ns == NS_SYMBOL);
}

/*
 * Report a symbol of the file or global scope. Symbols from '-include'
 * files are bound in the global (builtin) scope, so both scopes need
 * the same classification of typedefs, macros and struct/union tags.
 */
static void do_scope_symbol(struct symbol *sym)
{
	if (input_streams[sym->pos.stream].fd == -1 ||
	    !valid_namespace(sym->namespace))
		return;

	if (is_typedef(sym)) {
		if (sym->reported)
			return;
		sym->reported = 1;
		examine_sym_node(sym, NULL);
		sym->kind = 't';
		reporter->r_symdef(sym);
		return;
	}

	if (is_macro(sym)) {
		if (sym->reported)
			return;
		sym->reported = 1;
		sym->kind = 'd';
		reporter->r_symdef(sym);
		return;
	}

	if (sym->type == SYM_STRUCT || sym->type == SYM_UNION) {
		if (!sym->symbol_list || sym->inspected)
			return;
		sym->visited = 0;
		sym->ctype.base_type = sym;
		examine_sym_node(sym, NULL);
		return;
	}

	if (sym->type == SYM_ENUM)
		return;

	do_symbol(sym);
}

static void do_file(char *file)
{
	struct symbol_list *res = sparse_keep_tokens(file);

	if (!dissect_show_all_symbols) {
		do_sym_list(res);
		goto end;
	}

	DO_LIST(file_scope->symbols, sym, do_scope_symbol(sym));
	DO_LIST(global_scope->symbols, sym, do_scope_symbol(sym));

end:
	/* Drop the tokens for this file after parsing */
	clear_token_alloc();
}

void dissect(struct reporter *rep, struct string_list *filelist)
{
	reporter = rep;

	DO_LIST(filelist, file, do_file(file));
}
