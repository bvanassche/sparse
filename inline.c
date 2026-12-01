/*
 * Sparse - a semantic source parser.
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

#include <stdlib.h>
#include <stdio.h>

#include "lib.h"
#include "allocate.h"
#include "token.h"
#include "parse.h"
#include "symbol.h"
#include "expression.h"
#include "evaluate.h"

static void copy_statement(struct statement *src, struct statement *dst);
static struct statement *copy_one_statement(struct statement *stmt);
static struct expression *copy_expression(struct expression *expr);
static void set_replace(struct symbol *old, struct symbol *new);
static bool copy_allow_unreplaced;
static bool copy_set_tu_local;
static struct symbol_list *copied_types;

static struct expression * dup_expression(struct expression *expr)
{
	struct expression *dup = alloc_expression(expr->pos, expr->type);
	if (copy_set_tu_local)
		dup->ts_tu_local = 1;
	expr_copy_from(dup, expr);
	return dup;
}

static struct statement * dup_statement(struct statement *stmt)
{
	struct statement *dup = alloc_statement(stmt->pos, stmt->type);
	*dup = *stmt;
	dup->cleanup_scope = NULL;
	return dup;
}

static struct symbol *copy_symbol(struct position pos, struct symbol *sym)
{
	if (!sym)
		return sym;
	if (sym->ctype.modifiers & (MOD_STATIC | MOD_EXTERN | MOD_TOPLEVEL | MOD_INLINE))
		return sym;
	if (!sym->replace) {
		if (!copy_allow_unreplaced)
			warning(pos, "unreplaced symbol '%s'", show_ident(sym->ident));
		return sym;
	}
	return sym->replace;
}

static struct symbol *copy_type(struct symbol *type)
{
	if (!type)
		return NULL;
	if (type->replace)
		return type->replace;
	switch (type->type) {
	case SYM_NODE: {
		struct symbol *base = copy_type(type->ctype.base_type);
		struct symbol *n;
		if (base == type->ctype.base_type)
			return type;
		n = alloc_symbol(type->pos, SYM_NODE);
		*n = *type;
		n->ctype.base_type = base;
		if (!copy_allow_unreplaced && base && base->bit_size < 0)
			n->examined = 0;
		set_replace(type, n);
		add_symbol(&copied_types, n);
		return n;
	}
	case SYM_ARRAY: {
		struct symbol *elem = copy_type(type->ctype.base_type);
		struct expression *size = copy_expression(type->array_size);
		struct symbol *arr;
		if (elem == type->ctype.base_type && size == type->array_size && !type->array_size)
			return type;
		arr = alloc_symbol(type->pos, SYM_ARRAY);
		*arr = *type;
		arr->ctype.base_type = elem;
		arr->array_size = size;
		if (!copy_allow_unreplaced &&
		    (type->array_size || elem != type->ctype.base_type))
			arr->examined = 0;
		set_replace(type, arr);
		add_symbol(&copied_types, arr);
		return arr;
	}
	case SYM_PTR: {
		struct symbol *base = copy_type(type->ctype.base_type);
		struct symbol *ptr;
		if (base == type->ctype.base_type)
			return type;
		ptr = alloc_symbol(type->pos, SYM_PTR);
		*ptr = *type;
		ptr->ctype.base_type = base;
		set_replace(type, ptr);
		add_symbol(&copied_types, ptr);
		return ptr;
	}
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL: {
		struct expression *init = copy_expression(type->initializer);
		struct symbol *t;
		if (init == type->initializer)
			return type;
		t = alloc_symbol(type->pos, type->type);
		*t = *type;
		t->initializer = init;
		if (!copy_allow_unreplaced)
			t->examined = 0;
		set_replace(type, t);
		add_symbol(&copied_types, t);
		return t;
	}
	default:
		return type;
	}
}

static struct symbol_list *copy_symbol_list(struct symbol_list *src)
{
	struct symbol_list *dst = NULL;
	struct symbol *sym;

	FOR_EACH_PTR(src, sym) {
		struct symbol *newsym = copy_symbol(sym->pos, sym);
		add_symbol(&dst, newsym);
	} END_FOR_EACH_PTR(sym);
	return dst;
}

static struct expression * copy_expression(struct expression *expr)
{
	bool force_dup;

	if (!expr)
		return NULL;
	force_dup = (stream_tu_gen(expr->pos.stream) == 0 && input_stream_tu_gen != 0);

	switch (expr->type) {
	/*
	 * EXPR_SYMBOL is the interesting case, we may need to replace the
	 * symbol to the new copy.
	 */
	case EXPR_SYMBOL: {
		struct symbol *sym = copy_symbol(expr->pos, expr->symbol);
		if (!force_dup && sym == expr->symbol)
			break;
		expr = dup_expression(expr);
		expr->symbol = sym;
		break;
	}

	/* Atomics, never change, just return the expression directly */
	case EXPR_VALUE:
	case EXPR_FVALUE:
		break;

	/* The type may refer to symbols (typeof, VLA sizes) that get replaced. */
	case EXPR_TYPE: {
		struct symbol *sym = copy_type(expr->symbol);
		if (!force_dup && sym == expr->symbol)
			break;
		expr = dup_expression(expr);
		expr->symbol = sym;
		break;
	}

	case EXPR_STRING:
		if (force_dup)
			expr = dup_expression(expr);
		break;

	/* Unops: check if the subexpression is unique */
	case EXPR_PREOP:
	case EXPR_POSTOP: {
		struct expression *unop = copy_expression(expr->unop);
		if (!force_dup && expr->unop == unop)
			break;
		expr = dup_expression(expr);
		expr->unop = unop;
		break;
	}

	case EXPR_SLICE: {
		struct expression *base = copy_expression(expr->base);
		expr = dup_expression(expr);
		expr->base = base;
		break;
	}

	/* Binops: copy left/right expressions */
	case EXPR_BINOP:
	case EXPR_COMMA:
	case EXPR_COMPARE:
	case EXPR_LOGICAL: {
		struct expression *left = copy_expression(expr->left);
		struct expression *right = copy_expression(expr->right);
		if (!force_dup && left == expr->left && right == expr->right)
			break;
		expr = dup_expression(expr);
		expr->left = left;
		expr->right = right;
		break;
	}

	case EXPR_ASSIGNMENT: {
		struct expression *left = copy_expression(expr->left);
		struct expression *right = copy_expression(expr->right);
		if (!force_dup && expr->op == '=' && left == expr->left && right == expr->right)
			break;
		expr = dup_expression(expr);
		expr->left = left;
		expr->right = right;
		break;
	}

	/* Dereference */
	case EXPR_DEREF: {
		struct expression *deref = copy_expression(expr->deref);
		expr = dup_expression(expr);
		expr->deref = deref;
		break;
	}

	/* Cast/sizeof/__alignof__ */
	case EXPR_CAST:
		if (!expr->cast_expression) {
			struct symbol *cast_type = copy_type(expr->cast_type);
			if (force_dup || cast_type != expr->cast_type) {
				expr = dup_expression(expr);
				expr->cast_type = cast_type;
			}
			return expr;
		}
		if (expr->cast_expression->type == EXPR_INITIALIZER ||
		    (expr->cast_type && expr->cast_type->ctype.base_type &&
		     expr->cast_type->ctype.base_type->type == SYM_UNION)) {
			struct expression *cast = expr->cast_expression;
			struct symbol *sym = copy_type(expr->cast_type);
			expr = dup_expression(expr);
			expr->cast_expression = copy_expression(cast);
			expr->cast_type = alloc_symbol(sym->pos, sym->type);
			*expr->cast_type = *sym;
			expr->cast_type->replace = NULL;
			break;
		}
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
	case EXPR_SIZEOF: 
	case EXPR_PTRSIZEOF:
	case EXPR_ALIGNOF: {
		struct expression *cast = copy_expression(expr->cast_expression);
		struct symbol *cast_type = copy_type(expr->cast_type);
		if (!force_dup && cast == expr->cast_expression && cast_type == expr->cast_type)
			break;
		expr = dup_expression(expr);
		expr->cast_expression = cast;
		expr->cast_type = cast_type;
		break;
	}

	/* Conditional expression */
	case EXPR_SELECT:
	case EXPR_CONDITIONAL: {
		struct expression *cond = copy_expression(expr->conditional);
		struct expression *valt = copy_expression(expr->cond_true);
		struct expression *valf = copy_expression(expr->cond_false);
		if (!force_dup && cond == expr->conditional && valt == expr->cond_true && valf == expr->cond_false)
			break;
		expr = dup_expression(expr);
		expr->conditional = cond;
		expr->cond_true = valt;
		expr->cond_false = valf;
		break;
	}

	/* Statement expression */
	case EXPR_STATEMENT: {
		struct statement *stmt;

		/*
		 * expand_compound() collapses a compound statement that
		 * contains a single statement into that statement. Hence,
		 * after expansion, the statement of a statement expression
		 * is not necessarily a compound statement.
		 */
		if (expr->statement->type == STMT_COMPOUND) {
			stmt = alloc_statement(expr->pos, STMT_COMPOUND);
			copy_statement(expr->statement, stmt);
		} else {
			stmt = copy_one_statement(expr->statement);
		}
		expr = dup_expression(expr);
		expr->statement = stmt;
		break;
	}

	/* Call expression */
	case EXPR_CALL: {
		struct expression *fn = copy_expression(expr->fn);
		struct expression_list *list = expr->args;
		struct expression *arg;

		expr = dup_expression(expr);
		expr->fn = fn;
		expr->args = NULL;
		FOR_EACH_PTR(list, arg) {
			add_expression(&expr->args, copy_expression(arg));
		} END_FOR_EACH_PTR(arg);
		break;
	}

	/* Initializer list statement */
	case EXPR_INITIALIZER: {
		struct expression_list *list = expr->expr_list;
		struct expression *entry;
		expr = dup_expression(expr);
		expr->expr_list = NULL;
		FOR_EACH_PTR(list, entry) {
			add_expression(&expr->expr_list, copy_expression(entry));
		} END_FOR_EACH_PTR(entry);
		break;
	}

	/* Label in inline function - hmm. */
	case EXPR_LABEL: {
		struct symbol *label_symbol = copy_symbol(expr->pos, expr->label_symbol);
		expr = dup_expression(expr);
		expr->label_symbol = label_symbol;
		break;
	}

	case EXPR_INDEX: {
		struct expression *sub_expr = copy_expression(expr->idx_expression);
		expr = dup_expression(expr);
		expr->idx_expression = sub_expr;
		break;
	}
		
	case EXPR_IDENTIFIER: {
		struct expression *sub_expr = copy_expression(expr->ident_expression);
		expr = dup_expression(expr);
		expr->ident_expression = sub_expr;
		break;
	}

	/* Position in initializer.. */
	case EXPR_POS: {
		struct expression *val = copy_expression(expr->init_expr);
		expr = dup_expression(expr);
		expr->init_expr = val;
		break;
	}
	case EXPR_OFFSETOF: {
		struct expression *val = copy_expression(expr->down);
		struct symbol *in = copy_type(expr->in);
		if (expr->op == '.') {
			if (force_dup || expr->down != val || expr->in != in) {
				expr = dup_expression(expr);
				expr->in = in;
				expr->down = val;
			}
		} else {
			struct expression *idx = copy_expression(expr->index);
			if (force_dup || expr->down != val || expr->index != idx ||
			    expr->in != in) {
				expr = dup_expression(expr);
				expr->in = in;
				expr->down = val;
				expr->index = idx;
			}
		}
		break;
	}
	case EXPR_GENERIC: {
		struct type_expression *map, **p;
		expr = dup_expression(expr);
		expr->control = copy_expression(expr->control);
		expr->def = copy_expression(expr->def);
		p = &expr->map;
		for (map = expr->map; map; map = map->next) {
			struct type_expression *new_map = __alloc_type_expression(0);
			*new_map = *map;
			new_map->type = copy_type(map->type);
			new_map->expr = copy_expression(map->expr);
			*p = new_map;
			p = &new_map->next;
		}
		*p = NULL;
		break;
	}

	case EXPR_HAS_ATTRIBUTE:
		expr = dup_expression(expr);
		if (expr->has_attr_expr)
			expr->has_attr_expr = copy_expression(expr->has_attr_expr);
		break;

	default:
		warning(expr->pos, "trying to copy expression type %d", expr->type);
	}
	return expr;
}

static struct asm_operand_list *copy_asm_operands(struct asm_operand_list *in)
{
	struct asm_operand_list *out = NULL;
	struct asm_operand *old;

	FOR_EACH_PTR(in, old) {
		struct asm_operand *new = __alloc_asm_operand(0);
		/*
		 * Copy the constraint flags too since cleanup expressions
		 * are copied after evaluation and are not re-evaluated.
		 */
		*new = *old;
		new->constraint = copy_expression(old->constraint);
		new->expr = copy_expression(old->expr);
		add_ptr_list(&out, new);
	} END_FOR_EACH_PTR(old);
	return out;
}

static void set_replace(struct symbol *old, struct symbol *new)
{
	new->replace = old;
	old->replace = new;
}

static void unset_replace(struct symbol *sym)
{
	struct symbol *r = sym->replace;
	if (!r) {
		warning(sym->pos, "symbol '%s' not replaced?", show_ident(sym->ident));
		return;
	}
	r->replace = NULL;
	sym->replace = NULL;
}

static void unset_replace_list(struct symbol_list *list)
{
	struct symbol *sym;
	FOR_EACH_PTR(list, sym) {
		unset_replace(sym);
	} END_FOR_EACH_PTR(sym);
}

static struct statement *copy_one_statement(struct statement *stmt)
{
	if (!stmt)
		return NULL;
	switch(stmt->type) {
	case STMT_NONE:
		break;
	case STMT_DECLARATION: {
		struct symbol *sym;
		struct statement *newstmt = dup_statement(stmt);
		newstmt->declaration = NULL;
		newstmt->typedefs = NULL;
		FOR_EACH_PTR(stmt->declaration, sym) {
			struct symbol *newsym = copy_symbol(stmt->pos, sym);
			if (newsym != sym) {
				newsym->ctype.base_type = copy_type(newsym->ctype.base_type);
				newsym->initializer = copy_expression(sym->initializer);
				newsym->cleanup = copy_expression(sym->cleanup);
			}
			add_symbol(&newstmt->declaration, newsym);
		} END_FOR_EACH_PTR(sym);
		FOR_EACH_PTR(stmt->typedefs, sym) {
			struct symbol *base = copy_type(sym->ctype.base_type);
			if (base != sym->ctype.base_type) {
				struct symbol *newsym = alloc_symbol(sym->pos, sym->type);
				*newsym = *sym;
				newsym->ctype.base_type = base;
				if (!copy_allow_unreplaced)
					newsym->examined = 0;
				set_replace(sym, newsym);
				add_symbol(&copied_types, newsym);
				add_symbol(&newstmt->typedefs, newsym);
			} else {
				add_symbol(&newstmt->typedefs, sym);
			}
		} END_FOR_EACH_PTR(sym);
		stmt = newstmt;
		break;
	}
	case STMT_CONTEXT:
	case STMT_EXPRESSION: {
		struct expression *expr = copy_expression(stmt->expression);
		if (expr == stmt->expression)
			break;
		stmt = dup_statement(stmt);
		stmt->expression = expr;
		break;
	}
	case STMT_RANGE: {
		struct expression *expr = copy_expression(stmt->range_expression);
		if (expr == stmt->expression)
			break;
		stmt = dup_statement(stmt);
		stmt->range_expression = expr;
		break;
	}
	case STMT_COMPOUND: {
		struct statement *new = alloc_statement(stmt->pos, STMT_COMPOUND);
		copy_statement(stmt, new);
		stmt = new;
		break;
	}
	case STMT_IF: {
		struct expression *cond = stmt->if_conditional;
		struct statement *valt = stmt->if_true;
		struct statement *valf = stmt->if_false;

		cond = copy_expression(cond);
		valt = copy_one_statement(valt);
		valf = copy_one_statement(valf);
		if (stmt->if_conditional == cond &&
		    stmt->if_true == valt &&
		    stmt->if_false == valf)
			break;
		stmt = dup_statement(stmt);
		stmt->if_conditional = cond;
		stmt->if_true = valt;
		stmt->if_false = valf;
		break;
	}
	case STMT_RETURN: {
		struct expression *retval = copy_expression(stmt->ret_value);
		struct symbol *sym = copy_symbol(stmt->pos, stmt->ret_target);

		stmt = dup_statement(stmt);
		stmt->ret_value = retval;
		stmt->ret_target = sym;
		break;
	}
	case STMT_CASE: {
		stmt = dup_statement(stmt);
		stmt->case_label = copy_symbol(stmt->pos, stmt->case_label);
		stmt->case_label->stmt = stmt;
		stmt->case_expression = copy_expression(stmt->case_expression);
		stmt->case_to = copy_expression(stmt->case_to);
		stmt->case_statement = copy_one_statement(stmt->case_statement);
		break;
	}
	case STMT_SWITCH: {
		struct symbol *switch_break = copy_symbol(stmt->pos, stmt->switch_break);
		struct symbol *switch_case = copy_symbol(stmt->pos, stmt->switch_case);
		struct expression *expr = copy_expression(stmt->switch_expression);
		struct statement *switch_stmt = copy_one_statement(stmt->switch_statement);

		stmt = dup_statement(stmt);
		switch_case->symbol_list = copy_symbol_list(switch_case->symbol_list);
		stmt->switch_break = switch_break;
		stmt->switch_case = switch_case;
		stmt->switch_expression = expr;
		stmt->switch_statement = switch_stmt;
		break;		
	}
	case STMT_ITERATOR: {
		struct symbol_list *old_syms = stmt->iterator_syms;
		struct symbol *sym;
		stmt = dup_statement(stmt);
		stmt->iterator_break = copy_symbol(stmt->pos, stmt->iterator_break);
		stmt->iterator_continue = copy_symbol(stmt->pos, stmt->iterator_continue);
		stmt->iterator_syms = NULL;
		FOR_EACH_PTR(old_syms, sym) {
			struct symbol *newsym = copy_symbol(stmt->pos, sym);
			if (newsym != sym) {
				newsym->ctype.base_type = copy_type(newsym->ctype.base_type);
				newsym->initializer = copy_expression(sym->initializer);
				newsym->cleanup = copy_expression(sym->cleanup);
			}
			add_symbol(&stmt->iterator_syms, newsym);
		} END_FOR_EACH_PTR(sym);

		stmt->iterator_pre_statement = copy_one_statement(stmt->iterator_pre_statement);
		stmt->iterator_pre_condition = copy_expression(stmt->iterator_pre_condition);

		stmt->iterator_statement = copy_one_statement(stmt->iterator_statement);

		stmt->iterator_post_statement = copy_one_statement(stmt->iterator_post_statement);
		stmt->iterator_post_condition = copy_expression(stmt->iterator_post_condition);
		break;
	}
	case STMT_LABEL: {
		stmt = dup_statement(stmt);
		stmt->label_identifier = copy_symbol(stmt->pos, stmt->label_identifier);
		stmt->label_statement = copy_one_statement(stmt->label_statement);
		break;
	}
	case STMT_GOTO: {
		stmt = dup_statement(stmt);
		stmt->goto_label = copy_symbol(stmt->pos, stmt->goto_label);
		stmt->goto_expression = copy_expression(stmt->goto_expression);
		stmt->target_list = copy_symbol_list(stmt->target_list);
		break;
	}
	case STMT_ASM: {
		stmt = dup_statement(stmt);
		stmt->asm_inputs = copy_asm_operands(stmt->asm_inputs);
		stmt->asm_outputs = copy_asm_operands(stmt->asm_outputs);
		/* no need to dup "clobbers", since they are all constant strings */
		break;
	}
	default:
		warning(stmt->pos, "trying to copy statement type %d", stmt->type);
		break;
	}
	return stmt;
}

/*
 * Copy a statement tree from 'src' to 'dst', where both
 * source and destination are of type STMT_COMPOUND.
 *
 * We do this for the tree-level inliner.
 *
 * This doesn't do the symbol replacement right: it's not
 * re-entrant.
 */
static void copy_statement(struct statement *src, struct statement *dst)
{
	struct statement *stmt;

	FOR_EACH_PTR(src->stmts, stmt) {
		add_statement(&dst->stmts, copy_one_statement(stmt));
	} END_FOR_EACH_PTR(stmt);
	dst->args = copy_one_statement(src->args);
	dst->ret = copy_symbol(src->pos, src->ret);
	dst->inline_fn = src->inline_fn;
}

static struct symbol *create_copy_symbol(struct symbol *orig)
{
	struct symbol *sym = orig;
	if (orig) {
		sym = alloc_symbol(orig->pos, orig->type);
		*sym = *orig;
		sym->bb_target = NULL;
		sym->pseudo = NULL;
		sym->cleanup_scope = NULL;
		sym->init_expanded = 0;
		sym->expanding = 0;
		set_replace(orig, sym);
		orig = sym;
	}
	return orig;
}

static struct symbol_list *create_symbol_list(struct symbol_list *src)
{
	struct symbol_list *dst = NULL;
	struct symbol *sym;

	FOR_EACH_PTR(src, sym) {
		struct symbol *newsym = create_copy_symbol(sym);
		add_symbol(&dst, newsym);
	} END_FOR_EACH_PTR(sym);
	return dst;
}

static void collect_stmt_local_symbols(struct statement *stmt, struct symbol_list **list);

static void register_local_sym(struct symbol *sym, struct symbol_list **list)
{
	if (!sym || sym->replace)
		return;
	if (sym->ctype.modifiers & (MOD_STATIC | MOD_EXTERN | MOD_TOPLEVEL | MOD_INLINE))
		return;
	add_symbol(list, create_copy_symbol(sym));
}

static void collect_expr_local_symbols(struct expression *expr, struct symbol_list **list)
{
	if (!expr)
		return;
	switch (expr->type) {
	case EXPR_STATEMENT:
		collect_stmt_local_symbols(expr->statement, list);
		break;
	case EXPR_PREOP:
	case EXPR_POSTOP:
		collect_expr_local_symbols(expr->unop, list);
		break;
	case EXPR_SLICE:
		collect_expr_local_symbols(expr->base, list);
		break;
	case EXPR_BINOP:
	case EXPR_COMMA:
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
	case EXPR_ASSIGNMENT:
		collect_expr_local_symbols(expr->left, list);
		collect_expr_local_symbols(expr->right, list);
		break;
	case EXPR_DEREF:
		collect_expr_local_symbols(expr->deref, list);
		break;
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
	case EXPR_SIZEOF:
	case EXPR_PTRSIZEOF:
	case EXPR_ALIGNOF:
		collect_expr_local_symbols(expr->cast_expression, list);
		break;
	case EXPR_SELECT:
	case EXPR_CONDITIONAL:
		collect_expr_local_symbols(expr->conditional, list);
		collect_expr_local_symbols(expr->cond_true, list);
		collect_expr_local_symbols(expr->cond_false, list);
		break;
	case EXPR_CALL: {
		struct expression *arg;
		collect_expr_local_symbols(expr->fn, list);
		FOR_EACH_PTR(expr->args, arg) {
			collect_expr_local_symbols(arg, list);
		} END_FOR_EACH_PTR(arg);
		break;
	}
	case EXPR_INITIALIZER: {
		struct expression *entry;
		FOR_EACH_PTR(expr->expr_list, entry) {
			collect_expr_local_symbols(entry, list);
		} END_FOR_EACH_PTR(entry);
		break;
	}
	case EXPR_INDEX:
		collect_expr_local_symbols(expr->idx_expression, list);
		break;
	case EXPR_IDENTIFIER:
		collect_expr_local_symbols(expr->ident_expression, list);
		break;
	case EXPR_POS:
		collect_expr_local_symbols(expr->init_expr, list);
		break;
	default:
		break;
	}
}

static void collect_stmt_local_symbols(struct statement *stmt, struct symbol_list **list)
{
	struct symbol *sym;

	if (!stmt)
		return;
	switch (stmt->type) {
	case STMT_COMPOUND: {
		struct statement *s;
		register_local_sym(stmt->ret, list);
		collect_stmt_local_symbols(stmt->args, list);
		FOR_EACH_PTR(stmt->stmts, s) {
			collect_stmt_local_symbols(s, list);
		} END_FOR_EACH_PTR(s);
		break;
	}
	case STMT_DECLARATION:
		FOR_EACH_PTR(stmt->declaration, sym) {
			register_local_sym(sym, list);
			collect_expr_local_symbols(sym->initializer, list);
			collect_expr_local_symbols(sym->cleanup, list);
		} END_FOR_EACH_PTR(sym);
		break;
	case STMT_ITERATOR:
		register_local_sym(stmt->iterator_break, list);
		register_local_sym(stmt->iterator_continue, list);
		FOR_EACH_PTR(stmt->iterator_syms, sym) {
			register_local_sym(sym, list);
			collect_expr_local_symbols(sym->initializer, list);
			collect_expr_local_symbols(sym->cleanup, list);
		} END_FOR_EACH_PTR(sym);
		collect_stmt_local_symbols(stmt->iterator_pre_statement, list);
		collect_expr_local_symbols(stmt->iterator_pre_condition, list);
		collect_stmt_local_symbols(stmt->iterator_statement, list);
		collect_stmt_local_symbols(stmt->iterator_post_statement, list);
		collect_expr_local_symbols(stmt->iterator_post_condition, list);
		break;
	case STMT_SWITCH:
		register_local_sym(stmt->switch_break, list);
		register_local_sym(stmt->switch_case, list);
		collect_expr_local_symbols(stmt->switch_expression, list);
		collect_stmt_local_symbols(stmt->switch_statement, list);
		break;
	case STMT_CASE:
		register_local_sym(stmt->case_label, list);
		collect_stmt_local_symbols(stmt->case_statement, list);
		break;
	case STMT_LABEL:
		register_local_sym(stmt->label_identifier, list);
		collect_stmt_local_symbols(stmt->label_statement, list);
		break;
	case STMT_IF:
		collect_expr_local_symbols(stmt->if_conditional, list);
		collect_stmt_local_symbols(stmt->if_true, list);
		collect_stmt_local_symbols(stmt->if_false, list);
		break;
	case STMT_EXPRESSION:
	case STMT_CONTEXT:
		collect_expr_local_symbols(stmt->expression, list);
		break;
	case STMT_RETURN:
		collect_expr_local_symbols(stmt->ret_value, list);
		break;
	case STMT_GOTO:
		collect_expr_local_symbols(stmt->goto_expression, list);
		break;
	case STMT_ASM: {
		struct asm_operand *op;
		FOR_EACH_PTR(stmt->asm_inputs, op) {
			collect_expr_local_symbols(op->expr, list);
		} END_FOR_EACH_PTR(op);
		FOR_EACH_PTR(stmt->asm_outputs, op) {
			collect_expr_local_symbols(op->expr, list);
		} END_FOR_EACH_PTR(op);
		break;
	}
	default:
		break;
	}
}

struct expression *copy_cleanup_expression(struct expression *expr)
{
	struct symbol_list *syms = NULL;
	struct symbol_list *saved_types = copied_types;
	bool saved_tu_local = copy_set_tu_local;
	struct expression *dup;

	if (!expr || expr->type != EXPR_STATEMENT)
		return expr;

	copy_set_tu_local = (input_stream_tu_gen != 0);
	copied_types = NULL;
	collect_expr_local_symbols(expr, &syms);
	copy_allow_unreplaced = true;
	dup = copy_expression(expr);
	copy_allow_unreplaced = false;
	copy_set_tu_local = saved_tu_local;
	unset_replace_list(copied_types);
	free_ptr_list(&copied_types);
	copied_types = saved_types;
	unset_replace_list(syms);
	free_ptr_list(&syms);
	return dup;
}

struct expression *copy_gen0_expression(struct expression *expr)
{
	struct symbol_list *syms = NULL;
	struct symbol_list *saved_types = copied_types;
	bool saved_tu_local = copy_set_tu_local;
	struct expression *dup;

	if (!expr)
		return NULL;

	copy_set_tu_local = (input_stream_tu_gen != 0);
	copied_types = NULL;
	collect_expr_local_symbols(expr, &syms);
	copy_allow_unreplaced = true;
	dup = copy_expression(expr);
	copy_allow_unreplaced = false;
	copy_set_tu_local = saved_tu_local;
	unset_replace_list(copied_types);
	free_ptr_list(&copied_types);
	copied_types = saved_types;
	unset_replace_list(syms);
	free_ptr_list(&syms);
	return dup;
}

int inline_function(struct expression *expr, struct symbol *sym)
{
	struct symbol_list * fn_symbol_list;
	struct symbol_list *saved_types;
	struct symbol *fn = sym->ctype.base_type;
	struct statement *stmt;
	struct symbol_list *arg_decl;
	struct symbol *name;
	struct expression *arg;

	if (!fn->inline_stmt) {
		/*
		 * A function that has been declared inline may have been
		 * defined without 'inline'. Call such a function instead of
		 * inlining it. A definition in an earlier translation unit
		 * does not count since an inline function must be defined in
		 * the translation unit in which it is declared.
		 */
		if (in_earlier_translation_unit(sym))
			sparse_error(expr->pos, "marked inline, but without a definition");
		else if (!fn->stmt)
			sparse_error(fn->pos, "marked inline, but without a definition");
		return 0;
	}
	if (fn->expanding)
		return 0;

	saved_types = copied_types;
	copied_types = NULL;
	stmt = alloc_statement(expr->pos, STMT_COMPOUND);
	expr->type = EXPR_STATEMENT;
	expr->statement = stmt;
	expr->ctype = fn->ctype.base_type;

	fn_symbol_list = create_symbol_list(sym->inline_symbol_list);

	arg_decl = NULL;
	PREPARE_PTR_LIST(fn->arguments, name);
	FOR_EACH_PTR(expr->args, arg) {
		struct symbol *a = alloc_symbol(arg->pos, SYM_NODE);

		if (name && name->ident) {
			*a = *name;
			a->bb_target = NULL;
			a->pseudo = NULL;
			a->cleanup_scope = NULL;
			a->init_expanded = 0;
			a->expanding = 0;
			set_replace(name, a);
			add_symbol(&fn_symbol_list, a);
			a->initializer = arg;
			add_symbol(&arg_decl, a);
		} else if (name) {
			*a = *name;
			a->init_expanded = 0;
			a->expanding = 0;
			a->initializer = arg;
			add_symbol(&arg_decl, a);
		} else {
			// This may create a node of a node but it will
			// be resolved later when the corresponding
			// STMT_DECLARATION will be evaluated.
			a->ctype.base_type = arg->ctype;
		}

		NEXT_PTR_LIST(name);
	} END_FOR_EACH_PTR(arg);
	FINISH_PTR_LIST(name);

	bool saved_tu_local = copy_set_tu_local;

	if (stream_tu_gen(expr->pos.stream) != 0)
		copy_set_tu_local = true;

	FOR_EACH_PTR(arg_decl, name) {
		name->ctype.base_type = copy_type(name->ctype.base_type);
	} END_FOR_EACH_PTR(name);

	copy_statement(fn->inline_stmt, stmt);
	copy_set_tu_local = saved_tu_local;

	if (arg_decl) {
		struct statement *decl = alloc_statement(expr->pos, STMT_DECLARATION);
		decl->declaration = arg_decl;
		stmt->args = decl;
	}
	stmt->inline_fn = sym;

	unset_replace_list(copied_types);
	free_ptr_list(&copied_types);
	copied_types = saved_types;
	unset_replace_list(fn_symbol_list);
	free_ptr_list(&fn_symbol_list);

	return 1;
}

void uninline(struct symbol *sym)
{
	struct symbol *fn = sym->ctype.base_type;
	struct symbol_list *arg_list = fn->arguments;
	struct symbol_list *saved_types = copied_types;
	struct symbol *p;

	copied_types = NULL;
	sym->symbol_list = create_symbol_list(sym->inline_symbol_list);
	FOR_EACH_PTR(arg_list, p) {
		p->replace = p;
	} END_FOR_EACH_PTR(p);
	fn->stmt = alloc_statement(fn->pos, STMT_COMPOUND);
	copy_statement(fn->inline_stmt, fn->stmt);
	unset_replace_list(copied_types);
	free_ptr_list(&copied_types);
	copied_types = saved_types;
	unset_replace_list(sym->symbol_list);
	unset_replace_list(arg_list);
}
