#ifndef EXPRESSION_H
#define EXPRESSION_H
/*
 * sparse/expression.h
 *
 * Copyright (C) 2003 Transmeta Corp.
 *               2003 Linus Torvalds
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
 * Declarations and helper functions for expression parsing.
 */

#include "allocate.h"
#include "lib.h"
#include "symbol.h"

struct expression_list;

enum expression_type {
	EXPR_VALUE = 1,
	EXPR_STRING,
	EXPR_SYMBOL,
	EXPR_TYPE,
	EXPR_BINOP,
	EXPR_ASSIGNMENT,
	EXPR_LOGICAL,
	EXPR_DEREF,
	EXPR_PREOP,
	EXPR_POSTOP,
	EXPR_CAST,
	EXPR_FORCE_CAST,
	EXPR_IMPLIED_CAST,
	EXPR_SIZEOF,
	EXPR_ALIGNOF,
	EXPR_PTRSIZEOF,
	EXPR_CONDITIONAL,
	EXPR_SELECT,		// a "safe" conditional expression
	EXPR_STATEMENT,
	EXPR_CALL,
	EXPR_COMMA,
	EXPR_COMPARE,
	EXPR_LABEL,
	EXPR_INITIALIZER,	// initializer list
	EXPR_IDENTIFIER,	// identifier in initializer
	EXPR_INDEX,		// index in initializer
	EXPR_POS,		// position in initializer
	EXPR_FVALUE,
	EXPR_SLICE,
	EXPR_OFFSETOF,
	EXPR_GENERIC,
	EXPR_HAS_ATTRIBUTE,
};


/*
 * Flags for tracking the promotion of constness related attributes
 * from subexpressions to their parents.
 *
 * The flags are not independent as one might imply another.
 * The implications are as follows:
 * - CEF_INT, CEF_ENUM and
 *   CEF_CHAR imply CEF_ICE.
 *
 * Use the CEF_*_SET_MASK and CEF_*_CLEAR_MASK
 * helper macros defined below to set or clear one of these flags.
 */
enum constexpr_flag {
	CEF_NONE = 0,
	/*
	 * A constant in the sense of [6.4.4]:
	 * - Integer constant [6.4.4.1]
	 * - Floating point constant [6.4.4.2]
	 * - Enumeration constant [6.4.4.3]
	 * - Character constant [6.4.4.4]
	 */
	CEF_INT = (1 << 0),
	CEF_FLOAT = (1 << 1),
	CEF_ENUM = (1 << 2),
	CEF_CHAR = (1 << 3),

	/*
	 * A constant expression in the sense of [6.6]:
	 * - integer constant expression [6.6(6)]
	 * - arithmetic constant expression [6.6(8)]
	 * - address constant [6.6(9)]
	 */
	CEF_ICE = (1 << 4),
	CEF_ACE = (1 << 5),
	CEF_ADDR = (1 << 6),

	/* integer constant expression => arithmetic constant expression */
	CEF_SET_ICE = (CEF_ICE | CEF_ACE),

	/* integer constant => integer constant expression */
	CEF_SET_INT = (CEF_INT | CEF_SET_ICE),

	/* floating point constant => arithmetic constant expression */
	CEF_SET_FLOAT = (CEF_FLOAT | CEF_ACE),

	/* enumeration constant => integer constant expression */
	CEF_SET_ENUM = (CEF_ENUM | CEF_SET_ICE),

	/* character constant => integer constant expression */
	CEF_SET_CHAR = (CEF_CHAR | CEF_SET_ICE),

	/*
	 * Remove any "Constant" [6.4.4] flag, but retain the "constant
	 * expression" [6.6] flags.
	 */
	CEF_CONST_MASK = (CEF_INT | CEF_FLOAT | CEF_CHAR),

	/*
	 * not an integer constant expression => neither of integer,
	 * enumeration and character constant
	 */
	CEF_CLR_ICE = (CEF_ICE | CEF_INT | CEF_ENUM | CEF_CHAR),
};

enum {
	Taint_comma = 1,
}; /* for expr->taint */

struct asm_operand {
	struct ident *name;
	struct expression *constraint;
	struct expression *expr;
	unsigned int is_assign:1;
	unsigned int is_modify:1;
	unsigned int is_earlyclobber:1;
	unsigned int is_commutative:1;
	unsigned int is_register:1;
	unsigned int is_memory:1;
};

struct type_expression {
	struct symbol *type;
	struct expression *expr;
	struct type_expression *next;
};

struct init_union_step {
	struct init_union_step *next;
	unsigned int offset;
	struct symbol *union_type;
	struct symbol *member;
};

DECLARE_ALLOCATOR(type_expression);

struct expression {
	enum expression_type type:8;
	unsigned flags:8;
	unsigned zero_init:1;
	unsigned value_neg:1;
	unsigned fvalue_b128:1;
	unsigned fvalue_dd:1;
	unsigned init_sorted:1;
	unsigned init_unsorted:1;
	unsigned sizing:1;
	unsigned init_override_checked:1;
	unsigned vla_evaluated:1;
	unsigned evaluating:1;
	unsigned needs_reeval:1;
	unsigned taint:4;
	int op;
	struct position pos;
	struct symbol *ctype;
	struct symbol *enum_sym;
	union {
		// EXPR_VALUE
		struct {
			unsigned long long value;
			unsigned long long value_hi;
		};

		// EXPR_FVALUE
		struct {
			long double fvalue;
			unsigned long long fvalue_b128_hi;
			unsigned long long fvalue_b128_lo;
		};

		// EXPR_STRING
		struct {
			char wide;
			char utf8;
			struct string *string;
		};

		// EXPR_UNOP, EXPR_PREOP and EXPR_POSTOP
		struct /* unop */ {
			struct expression *unop;
			unsigned long op_value;
		};

		// EXPR_SYMBOL, EXPR_TYPE
		struct /* symbol_arg */ {
			struct symbol *symbol;
			struct ident *symbol_name;
		};

		// EXPR_STATEMENT
		struct statement *statement;

		// EXPR_BINOP, EXPR_COMMA, EXPR_COMPARE, EXPR_LOGICAL and EXPR_ASSIGNMENT
		struct /* binop_arg */ {
			struct expression *left, *right;
			struct symbol *op_ctype;
			struct symbol *shift_count_type;
		};
		// EXPR_DEREF
		struct /* deref_arg */ {
			struct expression *deref;
			struct ident *member;
		};
		// EXPR_SLICE
		struct /* slice */ {
			struct expression *base;
			unsigned r_bitpos;
		};
		// EXPR_CAST, EXPR_FORCE_CAST, EXPR_IMPLIED_CAST,
		// EXPR_SIZEOF, EXPR_ALIGNOF and EXPR_PTRSIZEOF
		struct /* cast_arg */ {
			struct symbol *cast_type;
			struct expression *cast_expression;
		};
		// EXPR_CONDITIONAL
		// EXPR_SELECT
		struct /* conditional_expr */ {
			struct expression *conditional, *cond_true, *cond_false;
		};
		// EXPR_CALL
		struct /* call_expr */ {
			struct expression *fn;
			struct expression_list *args;
			struct expression_list *raw_args;
			unsigned int raw_args_gen;
			bool bos_uneval;
		};
		// EXPR_LABEL
		struct /* label_expr */ {
			struct symbol *label_symbol;
		};
		// EXPR_INITIALIZER
		struct {
			struct expression_list *expr_list;
			unsigned int init_base_offset;
			struct init_union_step *init_union_steps;
		};
		// EXPR_IDENTIFIER
		struct /* ident_expr */ {
			int offset;
			struct ident *expr_ident;
			struct symbol *field;
			struct expression *ident_expression;
		};
		// EXPR_INDEX
		struct /* index_expr */ {
			unsigned int idx_from, idx_to;
			struct expression *idx_expression;
			bool idx_neg;
			bool idx_huge;
		};
		// EXPR_POS
		struct /* initpos_expr */ {
			unsigned int init_offset, init_nr;
			struct expression *init_expr;
			struct init_union_step *pos_union_steps;
		};
		// EXPR_OFFSETOF
		struct {
			struct symbol *in;
			struct expression *down;
			union {
				struct ident *ident;
				struct expression *index;
			};
		};
		// EXPR_GENERIC
		struct {
			struct expression *control;
			struct expression *def;
			struct type_expression *map;
		};
		// EXPR_HAS_ATTRIBUTE
		struct {
			struct symbol *has_attr_sym;
			struct expression *has_attr_expr;
			struct ident *has_attr_ident;
			bool has_attr_decl;
		};
	};
};

///
// Constant expression values
// --------------------------

///
// test if an expression evaluates to the constant ``0``.
// @return: ``1`` if @expr evaluate to ``0``,
//	``0`` otherwise.
int is_zero_constant(struct expression *expr);

///
// test the compile time truth value of an expression
// @return:
//	* ``-1`` if @expr is not constant,
//	* ``0`` or ``1`` depending on the truth value of @expr.
int expr_truth_value(struct expression *expr);

extern unsigned int context_dependent_exprs;
extern unsigned int context_dependent_tags;
extern unsigned int inline_fn_body_depth;
extern bool type_is_context_dependent(struct symbol *sym);

enum ast_walk_action {
	AST_WALK_CONTINUE = 0,
	AST_WALK_SKIP,
	AST_WALK_STOP,
};

enum ast_walk_flags {
	AST_WALK_RAW_ARGS	= 1 << 0,
	AST_WALK_SYM_RAW_INIT	= 1 << 1,
	AST_WALK_SYM_CLEANUP	= 1 << 2,
	AST_WALK_DEFERRED	= 1 << 3,
	AST_WALK_SKIP_CTYPE	= 1 << 4,
	AST_WALK_DECAYED_ARRAY	= 1 << 5,
	AST_WALK_TYPEDEF_SOURCE	= 1 << 6,
	AST_WALK_TYPE_EXPRS	= 1 << 7,
};

struct ast_walker {
	enum ast_walk_action (*expr)(struct ast_walker *w,
				     struct expression *expr, int depth);
	enum ast_walk_action (*stmt)(struct ast_walker *w,
				     struct statement *stmt, int depth);
	enum ast_walk_action (*sym)(struct ast_walker *w,
				    struct symbol *sym, int depth);
	enum ast_walk_action (*type)(struct ast_walker *w,
				     struct symbol *type, int depth);
	unsigned int flags;
	int max_depth;
	bool hit_max_depth;
	void *data;
};

enum ast_walk_action ast_walk_expr(struct ast_walker *w,
				   struct expression *expr, int depth);
enum ast_walk_action ast_walk_stmt(struct ast_walker *w,
				   struct statement *stmt, int depth);
enum ast_walk_action ast_walk_type(struct ast_walker *w,
				   struct symbol *type, int depth);

struct union_box_dim {
	unsigned int nr;
	unsigned int stride;
};

static inline bool union_box_span(unsigned long long base,
				  const struct union_box_dim *dims,
				  unsigned int ndims,
				  unsigned long long *span_out,
				  bool *hierarchical)
{
	unsigned long long span = 0;
	int i;

	*hierarchical = true;
	for (i = (int)ndims - 1; i >= 0; i--) {
		unsigned int nr = dims[i].nr;
		unsigned int stride = dims[i].stride;
		unsigned long long step;

		if (nr < 2 || stride == 0) {
			*hierarchical = false;
			return false;
		}
		if (i + 1 < (int)ndims && stride <= dims[i + 1].stride)
			*hierarchical = false;
		if (span >= stride)
			*hierarchical = false;
		step = (unsigned long long)(nr - 1) * stride;
		if (step / stride != nr - 1 || step > ~0ULL - span) {
			*hierarchical = false;
			return false;
		}
		span += step;
	}
	if (base > ~0ULL - span) {
		*hierarchical = false;
		return false;
	}
	*span_out = span;
	return true;
}

long long get_expression_value(struct expression *);
long long const_expression_value(struct expression *);
long long get_expression_value_silent(struct expression *expr);
long long get_expression_value_conservative(struct expression *expr);

/* Expression parsing */
struct token *parse_expression(struct token *token, struct expression **tree);
struct token *conditional_expression(struct token *token, struct expression **tree);
struct token *primary_expression(struct token *token, struct expression **tree);
struct token *parens_expression(struct token *token, struct expression **expr, const char *where);
struct token *string_expression(struct token *token, struct expression **expr, const char *where);
struct token *assignment_expression(struct token *token, struct expression **tree);

extern int expand_symbol(struct symbol *);

static inline struct expression *alloc_expression(struct position pos, int type)
{
	struct expression *expr = __alloc_expression(0);
	expr->type = type;
	expr->pos = pos;
	expr->flags = CEF_NONE;
	return expr;
}

static inline void expr_set_value(struct expression *expr, unsigned long long val)
{
	expr->type = EXPR_VALUE;
	expr->value = val;
	expr->value_hi = 0;
	expr->value_neg = 0;
	expr->fvalue_b128 = 0;
	expr->fvalue_dd = 0;
	expr->enum_sym = NULL;
	expr->taint = 0;
}

static inline void expr_set_fvalue(struct expression *expr, long double fval)
{
	expr->type = EXPR_FVALUE;
	expr->fvalue = fval;
	expr->fvalue_b128_hi = 0;
	expr->fvalue_b128_lo = 0;
	expr->fvalue_b128 = 0;
	expr->fvalue_dd = 0;
	expr->taint = 0;
}

static inline void expr_set_fvalue_b128(struct expression *expr,
					unsigned long long hi,
					unsigned long long lo,
					long double fval)
{
	expr->type = EXPR_FVALUE;
	expr->fvalue = fval;
	expr->fvalue_b128_hi = hi;
	expr->fvalue_b128_lo = lo;
	expr->fvalue_b128 = 1;
	expr->fvalue_dd = 0;
	expr->taint = 0;
}

static inline void expr_set_fvalue_dd(struct expression *expr,
				      unsigned long long hi,
				      unsigned long long lo,
				      long double fval)
{
	expr->type = EXPR_FVALUE;
	expr->fvalue = fval;
	expr->fvalue_b128_hi = hi;
	expr->fvalue_b128_lo = lo;
	expr->fvalue_b128 = 0;
	expr->fvalue_dd = 1;
	expr->taint = 0;
}

static inline bool fvalue_is_zero(const struct expression *expr)
{
	if (expr->fvalue_b128)
		return !(expr->fvalue_b128_hi & ~(1ULL << 63)) &&
		       !expr->fvalue_b128_lo;
	if (expr->fvalue_dd)
		return !(expr->fvalue_b128_hi & ~(1ULL << 63)) &&
		       !(expr->fvalue_b128_lo & ~(1ULL << 63));
	return expr->fvalue == 0.0L;
}

static inline struct expression *alloc_const_expression(struct position pos, int value)
{
	struct expression *expr = __alloc_expression(0);
	expr->type = EXPR_VALUE;
	expr->pos = pos;
	expr->value = value;
	expr->ctype = &int_ctype;
	expr->flags = CEF_SET_INT;
	return expr;
}

/* Type name parsing */
struct token *typename(struct token *, struct symbol **, int *);
void check_typename_storage(struct symbol *sym);

static inline struct symbol **typename_base_slot(struct symbol *sym)
{
	struct symbol **p = &sym->ctype.base_type;

	while (*p && ((*p)->type == SYM_NODE || (*p)->type == SYM_PTR ||
		      (*p)->type == SYM_ARRAY || (*p)->type == SYM_FN))
		p = &(*p)->ctype.base_type;
	return p;
}

static inline int lookup_type(struct token *token)
{
	if (token->pos.type == TOKEN_IDENT) {
		struct symbol *sym = lookup_symbol(token->ident, NS_SYMBOL | NS_TYPEDEF);
		return sym && (sym->namespace & NS_TYPEDEF);
	}
	return 0;
}

/* Statement parsing */
struct statement *alloc_statement(struct position pos, int type);
struct token *initializer(struct expression **tree, struct token *token);
struct token *compound_statement(struct token *, struct statement *);

/* The preprocessor calls this 'constant_expression()' */
#define constant_expression(token,tree) conditional_expression(token, tree)

/* Cast folding of constant values.. */
void cast_value(struct expression *expr, struct symbol *newtype, struct expression *old);
void cast_value_silent(struct expression *expr, struct symbol *newtype, struct expression *old);
void cast_value_const(struct expression *expr, struct symbol *newtype, struct expression *old);

/* Convert an evaluated constant integer case/switch expression to 128 bits. */
static inline void case_expr_to_128(const struct expression *e,
				    struct symbol *ctype,
				    long long *lo, unsigned long long *hi)
{
	int ew = effective_int_width(e->ctype);
	bool esigned = e->ctype ? is_signed_type(e->ctype) : true;
	int cw = effective_int_width(ctype);
	bool csigned = is_signed_type(ctype);
	unsigned long long elo, ehi;

	if (ew > 64) {
		elo = e->value;
		ehi = (e->value_neg && !e->value_hi) ? ~0ULL : e->value_hi;
		if (ew < 128)
			ehi = (unsigned long long)bits_extend((long long)ehi,
							      ew - 64, esigned);
	} else {
		elo = ew > 0 ?
		      (unsigned long long)bits_extend(e->value, ew, esigned) :
		      0ULL;
		ehi = (esigned && (long long)elo < 0) ? ~0ULL : 0ULL;
	}
	if (cw <= 0 && ctype->bit_size > 0)
		cw = ctype->bit_size;
	if (cw > 64) {
		if (cw < 128)
			ehi = (unsigned long long)bits_extend((long long)ehi,
							      cw - 64, csigned);
	} else if (cw > 0) {
		elo = (unsigned long long)bits_extend(elo, cw, csigned);
		ehi = (csigned && (long long)elo < 0) ? ~0ULL : 0ULL;
	}
	*lo = (long long)elo;
	*hi = ehi;
}

#endif
