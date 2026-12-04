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
#include <stdlib.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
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
#include "diag.h"
#include "thread-safety.h"
#include "allocate.h"
#include "bits.h"
#include "parse.h"
#include "token.h"
#include "symbol.h"
#include "scope.h"
#include "target.h"
#include "expression.h"

struct symbol *current_fn;

struct ident bad_address_space = { .len = 6, .name = "bad AS", };

static struct symbol *degenerate(struct expression *expr);
struct symbol *evaluate_symbol(struct symbol *sym);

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

		*unqual = *ctype;
		unqual->ctype.modifiers &= ~MOD_QUALIFIER;
		return unqual;
	}
	return ctype;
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

	examine_symbol_type(sym);
	if (sym->ctype.modifiers & MOD_CONSTEXPR)
		evaluate_symbol(sym);

	base_type = get_base_type(sym);
	if (!base_type) {
		expression_error(expr, "identifier '%s' has no type", show_ident(expr->symbol_name));
		return NULL;
	}

	addr = alloc_expression(expr->pos, EXPR_SYMBOL);
	addr->symbol = sym;
	addr->symbol_name = expr->symbol_name;
	addr->ctype = &lazy_ptr_ctype;	/* Lazy evaluation: we need to do a proper job if somebody does &sym */
	addr->flags = expr->flags;
	expr->type = EXPR_PREOP;
	expr->op = '*';
	expr->ts_is_lval_deref = 1;
	expr->unop = addr;
	expr->flags = CEF_NONE;
	if (sym->ctype.modifiers & MOD_CONSTEXPR) {
		if (is_float_type(base_type))
			expr->flags = CEF_SET_FLOAT;
		else if (is_int_type(base_type))
			expr->flags = CEF_SET_ICE;
		else
			expr->flags = CEF_ADDR;
	}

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
	struct symbol *char_type = expr->wide ? wide_string_char_type(expr->wide) :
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
	expr->ts_is_lval_deref = 1;
	expr->unop = addr;  
	expr->ctype = sym;
	return sym;
}

/* type has come from classify_type and is an integer type */
static inline struct symbol *integer_promotion(struct symbol *type)
{
	unsigned long mod =  type->ctype.modifiers;
	int width = type->bit_size;

	/*
	 * Bitfields always promote to the base type,
	 * even if the bitfield might be bigger than
	 * an "int".
	 */
	if (type->type == SYM_BITFIELD) {
		type = type->ctype.base_type;
	}
	mod = type->ctype.modifiers;
	if (is_bitint_type(type))
		return type;
	if (width < bits_in_int)
		return &int_ctype;

	/* If char/short has as many bits as int, it still gets "promoted" */
	if (type->rank < 0) {
		if (mod & MOD_UNSIGNED)
			return &uint_ctype;
		return &int_ctype;
	}
	return type;
}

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

static int is_same_type(struct expression *expr, struct symbol *new)
{
	struct symbol *old = expr->ctype;
	unsigned long oldmod, newmod;
	struct ident *oldas, *newas;

	old = base_type(old, &oldmod, &oldas);
	new = base_type(new, &newmod, &newas);

	/* Same base type, same address space? */
	if (old == new && oldas == newas) {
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
static struct expression * cast_to(struct expression *old, struct symbol *type)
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

	if (is_bool_type(type))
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

/*
 * Can an object of @type be initialized with the string literal @str? @str
 * may be NULL if the kind of string literal is not known.
 */
static inline int is_string_type(struct symbol *type, struct expression *str)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	if (type->type != SYM_ARRAY)
		return 0;
	type = type->ctype.base_type;
	if (str && str->type == EXPR_STRING) {
		if (str->wide)
			return is_wide_string_elem(type, str->wide);
		return is_byte_type(type);
	}
	return is_byte_type(type) || is_wchar_type(type) ||
	       is_wide_string_elem(type, STRING_UTF16) ||
	       is_wide_string_elem(type, STRING_UTF32);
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
 * Hence look through the node, enum, bitwise, fouled and bitfield layers and
 * report whether any of these layers or the underlying type is unsigned.
 * Returns false for signed integer types and for non-integer types.
 */
static bool is_unsigned_restricted_or_int(struct symbol *sym)
{
	while (sym) {
		if (sym->type == SYM_NODE || sym->type == SYM_ENUM ||
		    sym->type == SYM_RESTRICT || sym->type == SYM_FOULED ||
		    sym->type == SYM_BITFIELD) {
			if (sym->ctype.modifiers & MOD_UNSIGNED)
				return true;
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
static int restricted_value(struct expression *v, struct symbol *type)
{
	if (v->type == EXPR_CAST || v->type == EXPR_FORCE_CAST) {
		struct symbol *ctype;
		int cclass = classify_type(v->ctype, &ctype);
		struct expression *leaf = v->cast_expression;

		if (!is_int(cclass))
			return 1;
		if (restricted_value(v->cast_expression, ctype))
			return 1;
		while (leaf && (leaf->type == EXPR_CAST || leaf->type == EXPR_FORCE_CAST))
			leaf = leaf->cast_expression;
		if (leaf && leaf->type == EXPR_VALUE &&
		    leaf->value == 0 && leaf->value_hi == 0)
			return 0;
		if (effective_int_width(ctype) < effective_int_width(type) &&
		    is_unsigned_restricted_or_int(ctype))
			return 1;
		return 0;
	}
	if (v->type != EXPR_VALUE)
		return 1;
	if (v->value != 0 || v->value_hi != 0) {
		int vbits = v->ctype ? effective_int_width(v->ctype) : 0;
		int tbits = type ? effective_int_width(type) : 0;
		bool vsigned = v->ctype && !is_unsigned_restricted_or_int(v->ctype);
		unsigned long long lo, hi, tlo, thi, vlo, vhi;

		if (vbits <= 0 || tbits <= 0 || vbits > 128 || tbits > 128)
			return 1;
		vlo = vbits >= 64 ? ~0ULL : bits_mask(vbits);
		vhi = vbits > 64 ? bits_mask(vbits - 64) : 0ULL;
		tlo = tbits >= 64 ? ~0ULL : bits_mask(tbits);
		thi = tbits > 64 ? bits_mask(tbits - 64) : 0ULL;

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
/* A two's complement integer of up to 128 bits. */
struct wide_int {
	unsigned long long lo, hi;
};

/*
 * Convert @val into an integer that is @width bits wide: truncate it and
 * next extend it to 128 bits according to @is_signed.
 */
static void wide_int_convert(struct wide_int *val, int width, bool is_signed)
{
	bool neg;

	if (width >= 128)
		return;
	if (width > 64) {
		neg = val->hi & (1ULL << (width - 65));
		val->hi &= (1ULL << (width - 64)) - 1;
		if (is_signed && neg)
			val->hi |= ~((1ULL << (width - 64)) - 1);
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
	default:
		return false;
	}
	while (type && (type->type == SYM_NODE || type->type == SYM_ENUM ||
			type->type == SYM_RESTRICT))
		type = type->ctype.base_type;
	/* Only integer types. A conversion to bool is not a truncation. */
	if (!type || type->ctype.base_type != &int_type || type == &bool_ctype)
		return false;
	width = effective_int_width(v->ctype);
	if (width <= 0 || width > 128)
		return false;
	wide_int_convert(val, width, !is_unsigned_restricted_or_int(v->ctype));
	return true;
}

/*
 * Whether the sign of the restricted constant @v of signed bitwise type
 * @type is the same in both byte orders, that is, whether the most
 * significant bit of its first byte equals that of its last byte.
 */
static bool sign_is_byte_order_independent(struct expression *v, struct symbol *type)
{
	int w = effective_int_width(type);
	struct wide_int val;
	bool lo, hi;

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
 * or -1. For signed bitwise types, allowing ordered comparisons with unsigned
 * or wider positive constants (e.g. 0U, ~0U, 0xffff) would convert them to the
 * signed bitwise type and disagree with C's usual arithmetic conversions.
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
		if ((*type)->bit_size < bits_in_int)
			*type = befoul(*type);
		return 0;
	} if (op == '+')
		return 0;
	return 1;
}

/* type should be SYM_FOULED */
static inline struct symbol *unfoul(struct symbol *type)
{
	return type->ctype.base_type;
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
			if (ltype == rtype) {
				ctype = ltype;
			} else if (lclass & TYPE_FOULED) {
				if (unfoul(ltype) == rtype)
					ctype = ltype;
			} else if (rclass & TYPE_FOULED) {
				if (unfoul(rtype) == ltype)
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
			if ((lclass ^ rclass) & TYPE_FOULED)
				ctype = unfoul(ctype);
			break;
		case 3:
			if (!(lclass & rclass & TYPE_FOULED))
				break;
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
	while (type) {
		switch (type->type) {
		case SYM_FOULED:
		case SYM_RESTRICT:
		case SYM_NODE:
		case SYM_ENUM:
			type = type->ctype.base_type;
			continue;
		case SYM_TYPEOF:
		case SYM_TYPEOF_UNQUAL:
			type = examine_symbol_type(type);
			continue;
		default:
			return type;
		}
	}
	return type;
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

static inline bool ts_track_provenance(void)
{
	return ts_analysis_enabled() || ts_in_attr_eval();
}

static void ts_preserve_folded_compare(struct expression *expr,
				       struct expression *left,
				       struct expression *right)
{
	if (!ts_track_provenance())
		return;
	if ((left && (left->type != EXPR_VALUE || left->ts_has_prov)) ||
	    (right && (right->type != EXPR_VALUE || right->ts_has_prov))) {
		struct ts_expr_prov *p = expr_ts_prov_alloc(expr);
		p->orig_base = left;
		p->orig_index = right;
	}
}

static struct symbol *evaluate_ptr_add(struct expression *expr, struct symbol *itype)
{
	struct expression *index = expr->right;
	struct symbol *ctype, *base;
	int multiply;

	if (ts_track_provenance())
		expr_ts_prov_alloc(expr)->orig_index = index;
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
	multiply = is_void_type(base) ? 1 : bits_to_bytes(base->bit_size);

	if (ctype == &null_ctype)
		ctype = &ptr_ctype;
	expr->ctype = ctype;

	if (multiply == 1 && itype->bit_size == bits_in_pointer)
		return ctype;

	if (index->type == EXPR_VALUE) {
		struct expression *val = alloc_expression(expr->pos, EXPR_VALUE);
		unsigned long long v = index->value, mask;
		mask = sign_bit(itype->bit_size);
		if (!(itype->ctype.modifiers & MOD_UNSIGNED) && (v & mask))
			v |= -mask;
		else
			v &= mask | (mask - 1);
		v *= multiply;
		v &= bits_mask(bits_in_pointer);
		val->value = v;
		val->ctype = ssize_t_ctype;
		if (ts_track_provenance() && index->ts_has_prov)
			expr_ts_prov_copy(val, index);
		expr->right = val;
		return ctype;
	}

	if (itype->bit_size != bits_in_pointer)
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

/* ========================================================================
 * C function overloading (__attribute__((overloadable)))
 * ======================================================================== */

static struct symbol *ov_unwrap_type(struct symbol *sym, unsigned long *quals,
				     struct ident **as)
{
	while (sym) {
		if (sym->type == SYM_TYPEOF || sym->type == SYM_TYPEOF_UNQUAL)
			examine_symbol_type(sym);
		if (sym->type == SYM_NODE) {
			if (quals)
				*quals |= sym->ctype.modifiers & (MOD_QUALIFIER | MOD_ATOMIC);
			if (as && sym->ctype.as)
				*as = sym->ctype.as;
			sym = sym->ctype.base_type;
			continue;
		}
		break;
	}
	return sym;
}

static struct symbol *ov_ptr_target(struct symbol *ptr, unsigned long *quals,
				    struct ident **as)
{
	struct symbol *target;

	*quals = ptr->ctype.modifiers & (MOD_QUALIFIER | MOD_ATOMIC);
	*as = ptr->ctype.as;
	target = examine_pointer_target(ptr);
	return ov_unwrap_type(target, quals, as);
}

static bool ov_basetypes_same(struct symbol *t1, struct symbol *t2)
{
	if (t1 == t2)
		return true;
	if (!t1 || !t2 || t1->type != SYM_BASETYPE || t2->type != SYM_BASETYPE)
		return false;
	if (t1->ctype.base_type != t2->ctype.base_type)
		return false;
	/* char, signed char, and unsigned char are three distinct types in C */
	if (t1 == &char_ctype || t2 == &char_ctype ||
	    t1 == &schar_ctype || t2 == &schar_ctype ||
	    t1 == &uchar_ctype || t2 == &uchar_ctype)
		return t1 == t2;
	if (t1->ctype.base_type == &int_type) {
		bool bi1 = !!(t1->ctype.modifiers & MOD_BITINT);
		bool bi2 = !!(t2->ctype.modifiers & MOD_BITINT);
		if (bi1 != bi2)
			return false;
		if (bi1 && t1->bitint_width != t2->bitint_width)
			return false;
		if (t1->rank != t2->rank)
			return false;
		if (t1->bit_size != t2->bit_size)
			return false;
		return ((t1->ctype.modifiers & MOD_UNSIGNED) ==
			(t2->ctype.modifiers & MOD_UNSIGNED));
	}
	return false;
}

static bool ov_types_same_ext(struct symbol *s1, struct symbol *s2,
			      bool ignore_top_qual,
			      unsigned long extra_q1, struct ident *extra_as1,
			      unsigned long extra_q2, struct ident *extra_as2);

static bool ov_types_same(struct symbol *s1, struct symbol *s2, bool ignore_top_qual)
{
	return ov_types_same_ext(s1, s2, ignore_top_qual, 0, NULL, 0, NULL);
}

static bool ov_fn_types_same(struct symbol *t1, struct symbol *t2,
			     bool ignore_pos)
{
	struct symbol *a1, *a2;
	unsigned long rq1, rq2;
	bool same = true;

	if (t1->variadic != t2->variadic || t1->no_proto != t2->no_proto)
		return false;
	rq1 = t1->ctype.modifiers & (MOD_QUALIFIER | MOD_ATOMIC);
	rq2 = t2->ctype.modifiers & (MOD_QUALIFIER | MOD_ATOMIC);
	if (!ov_types_same_ext(t1->ctype.base_type, t2->ctype.base_type,
			       false, rq1, t1->ctype.as, rq2, t2->ctype.as))
		return false;
	examine_fn_arguments(t1);
	examine_fn_arguments(t2);
	PREPARE_PTR_LIST(t1->arguments, a1);
	PREPARE_PTR_LIST(t2->arguments, a2);
	for (;;) {
		if (!a1 && !a2)
			break;
		if (!a1 || !a2 ||
		    (!ignore_pos && !!a1->pass_obj_size != !!a2->pass_obj_size) ||
		    !ov_types_same(a1, a2, true)) {
			same = false;
			break;
		}
		NEXT_PTR_LIST(a1);
		NEXT_PTR_LIST(a2);
	}
	FINISH_PTR_LIST(a2);
	FINISH_PTR_LIST(a1);
	return same;
}

static bool ov_types_same_ext(struct symbol *s1, struct symbol *s2,
			      bool ignore_top_qual,
			      unsigned long extra_q1, struct ident *extra_as1,
			      unsigned long extra_q2, struct ident *extra_as2)
{
	unsigned long q1 = extra_q1, q2 = extra_q2;
	struct ident *as1 = extra_as1, *as2 = extra_as2;
	struct symbol *t1, *t2;

	t1 = ov_unwrap_type(s1, &q1, &as1);
	t2 = ov_unwrap_type(s2, &q2, &as2);
	if (!t1 || !t2 || t1->type != t2->type) {
		if (t1 == t2)
			return ((q1 & MOD_ATOMIC) == (q2 & MOD_ATOMIC)) &&
			       (ignore_top_qual || (q1 == q2 && as1 == as2));
		return false;
	}
	if (t1->type == SYM_ARRAY) {
		unsigned long eq1, eq2;
		struct ident *eas1, *eas2;
		struct symbol *b1, *b2;

		examine_symbol_type(t1);
		examine_symbol_type(t2);
		if ((t1->array_size == NULL) != (t2->array_size == NULL))
			return false;
		if (t1->array_size) {
			bool c1 = (t1->array_size->type == EXPR_VALUE);
			bool c2 = (t2->array_size->type == EXPR_VALUE);
			if (c1 != c2)
				return false;
			if (c1 && (t1->array_size->value != t2->array_size->value ||
				   t1->array_size->value_hi != t2->array_size->value_hi))
				return false;
		}
		eq1 = q1 | (t1->ctype.modifiers & (MOD_QUALIFIER | MOD_ATOMIC));
		eq2 = q2 | (t2->ctype.modifiers & (MOD_QUALIFIER | MOD_ATOMIC));
		eas1 = t1->ctype.as ? t1->ctype.as : as1;
		eas2 = t2->ctype.as ? t2->ctype.as : as2;
		b1 = ov_unwrap_type(t1->ctype.base_type, &eq1, &eas1);
		b2 = ov_unwrap_type(t2->ctype.base_type, &eq2, &eas2);
		return ov_types_same_ext(b1, b2, false, eq1, eas1, eq2, eas2);
	}
	if ((q1 & MOD_ATOMIC) != (q2 & MOD_ATOMIC))
		return false;
	if (!ignore_top_qual && (q1 != q2 || as1 != as2))
		return false;
	if (t1 == t2)
		return true;

	switch (t1->type) {
	case SYM_BASETYPE:
		return ov_basetypes_same(t1, t2);
	case SYM_ENUM:
	case SYM_RESTRICT:
	case SYM_FOULED:
	case SYM_STRUCT:
	case SYM_UNION:
		return t1 == t2;
	case SYM_PTR: {
		unsigned long pq1 = 0, pq2 = 0;
		struct ident *pas1 = NULL, *pas2 = NULL;
		struct symbol *b1 = ov_ptr_target(t1, &pq1, &pas1);
		struct symbol *b2 = ov_ptr_target(t2, &pq2, &pas2);
		return ov_types_same_ext(b1, b2, false, pq1, pas1, pq2, pas2);
	}
	case SYM_FN:
		return ov_fn_types_same(t1, t2, false);
	default:
		return false;
	}
}

bool fn_params_same(struct symbol *s1, struct symbol *s2)
{
	struct symbol *fn1 = ov_unwrap_type(s1, NULL, NULL);
	struct symbol *fn2 = ov_unwrap_type(s2, NULL, NULL);
	struct symbol *a1, *a2;
	bool same = true;
	bool has_pos1 = false, has_pos2 = false;

	if (!fn1 || !fn2 || fn1->type != SYM_FN || fn2->type != SYM_FN)
		return false;
	if ((fn1->no_proto && !fn1->kr_args) || (fn2->no_proto && !fn2->kr_args))
		return true;
	if (fn1->variadic != fn2->variadic)
		return false;
	examine_fn_arguments(fn1);
	examine_fn_arguments(fn2);
	PREPARE_PTR_LIST(fn1->arguments, a1);
	PREPARE_PTR_LIST(fn2->arguments, a2);
	for (;;) {
		if (!a1 && !a2)
			break;
		if (!a1 || !a2 || !ov_types_same(a1, a2, true)) {
			same = false;
			break;
		}
		if (a1->pass_obj_size)
			has_pos1 = true;
		if (a2->pass_obj_size)
			has_pos2 = true;
		NEXT_PTR_LIST(a1);
		NEXT_PTR_LIST(a2);
	}
	FINISH_PTR_LIST(a2);
	FINISH_PTR_LIST(a1);
	if (!same)
		return false;
	return has_pos1 == has_pos2;
}

static bool sym_has_overloads(struct symbol *sym)
{
	struct symbol *cand;

	if (!sym || sym->namespace != NS_SYMBOL)
		return false;
	if (!sym->ident || !sym->ident->has_overloadable)
		return false;
	if (!is_fn_sym(sym))
		return false;
	if (sym->overloadable)
		return true;
	for (cand = sym->next_id; cand; cand = cand->next_id) {
		if (cand->namespace != NS_SYMBOL)
			continue;
		if (!stream_in_current_tu(cand->pos.stream))
			continue;
		if (!same_overload_scope(sym, cand))
			continue;
		if (is_fn_sym(cand) && cand->overloadable)
			return true;
	}
	return false;
}

static unsigned int collect_overload_candidates(struct symbol *sym,
						struct symbol ***out_cands)
{
	struct symbol **cands = NULL;
	unsigned int nr = 0, cap = 0, i;
	struct symbol *cand, *p;
	bool has_unchecked = false;

	/*
	 * Pass 1: deduplicate via same_symbol chains in O(N) without calling
	 * fn_params_same() so ov_seen cannot be observed re-entrantly.
	 */
	for (cand = sym; cand; cand = cand->next_id) {
		if (cand->namespace != NS_SYMBOL)
			continue;
		if (!stream_in_current_tu(cand->pos.stream))
			continue;
		if (!same_overload_scope(sym, cand))
			continue;
		if (!is_fn_sym(cand))
			continue;
		if (cand->ov_seen)
			continue;
		if (nr == cap) {
			cap = cap ? cap * 2 : 8;
			cands = realloc(cands, cap * sizeof(*cands));
			if (!cands)
				die("out of memory");
		}
		cands[nr++] = cand;
		for (p = cand->same_symbol; p; p = p->same_symbol)
			p->ov_seen = 1;
		if (!cand->decl_checked)
			has_unchecked = true;
	}
	for (i = 0; i < nr; i++) {
		for (p = cands[i]->same_symbol; p; p = p->same_symbol)
			p->ov_seen = 0;
	}

	/*
	 * Pass 2: only needed for declarations not yet linked by
	 * check_declaration() (e.g. parse-time ICE inside a function's own
	 * body).
	 */
	if (has_unchecked) {
		unsigned int out = 0;

		for (i = 0; i < nr; i++) {
			unsigned int j;
			bool dup = false;

			for (j = 0; j < out; j++) {
				if ((!cands[j]->decl_checked || !cands[i]->decl_checked) &&
				    fn_params_same(cands[j], cands[i])) {
					dup = true;
					break;
				}
			}
			if (!dup)
				cands[out++] = cands[i];
		}
		nr = out;
	}

	*out_cands = cands;
	return nr;
}

enum ov_ics_rank {
	OV_ICS_EXACT = 0,
	OV_ICS_QUAL_ADJUST = 1,
	OV_ICS_PROMOTION = 2,
	OV_ICS_CONVERSION = 3,
	OV_ICS_ELLIPSIS = 4,
	OV_ICS_INCOMPAT_PTR = 5,
	OV_ICS_INVALID = 6,
};

enum ov_ics_ord {
	OV_ORD_BETTER = -1,
	OV_ORD_EQUAL = 0,
	OV_ORD_WORSE = 1,
};

struct ov_ics {
	unsigned char rank;
	unsigned char subrank;
	uint64_t qual_mask;
};

static enum ov_ics_ord ov_ics_cmp(struct ov_ics a, struct ov_ics b)
{
	if (a.rank != b.rank)
		return a.rank < b.rank ? OV_ORD_BETTER : OV_ORD_WORSE;
	if (a.subrank != b.subrank)
		return a.subrank < b.subrank ? OV_ORD_BETTER : OV_ORD_WORSE;
	if (a.qual_mask == b.qual_mask)
		return OV_ORD_EQUAL;
	if ((a.qual_mask & ~b.qual_mask) == 0)
		return OV_ORD_BETTER;
	if ((b.qual_mask & ~a.qual_mask) == 0)
		return OV_ORD_WORSE;
	return OV_ORD_EQUAL;
}

static uint64_t ov_encode_quals(unsigned long q)
{
	uint64_t m = 0;
	if (q & MOD_CONST)
		m |= 1ULL;
	if (q & MOD_VOLATILE)
		m |= 2ULL;
	if (q & MOD_RESTRICT)
		m |= 4ULL;
	return m;
}

static bool ov_is_int_type(struct symbol *t)
{
	return t && ((t->type == SYM_BASETYPE && t->ctype.base_type == &int_type) ||
		     t->type == SYM_ENUM || t->type == SYM_BITFIELD);
}

static bool ov_is_float_type(struct symbol *t)
{
	return t && t->type == SYM_BASETYPE && t->ctype.base_type == &fp_type;
}

static struct symbol *ov_decay_arg_type(struct symbol *sym)
{
	unsigned long q = 0;
	struct ident *as = NULL;
	struct symbol *t = ov_unwrap_type(sym, &q, &as);

	if (!t)
		return NULL;
	if (t->type == SYM_ARRAY) {
		struct symbol *ptr = alloc_symbol(t->pos, SYM_PTR);
		ptr->ctype = t->ctype;
		ptr->ctype.modifiers |= q;
		if (as && !ptr->ctype.as)
			ptr->ctype.as = as;
		ptr->bit_size = bits_in_pointer;
		ptr->examined = 1;
		return ptr;
	}
	if (t->type == SYM_FN) {
		struct symbol *ptr = alloc_symbol(t->pos, SYM_PTR);
		ptr->ctype.base_type = t;
		ptr->bit_size = bits_in_pointer;
		ptr->examined = 1;
		return ptr;
	}
	return t;
}

static void ov_collect_array_quals(struct symbol *t, unsigned long *quals,
				   struct ident **as)
{
	while (t && t->type == SYM_ARRAY) {
		*quals |= t->ctype.modifiers & (MOD_QUALIFIER | MOD_ATOMIC);
		if (t->ctype.as)
			*as = t->ctype.as;
		t = ov_unwrap_type(t->ctype.base_type, quals, as);
	}
}

static bool ov_unwrap_matching_arrays(struct symbol **t1p, struct symbol **t2p,
				      bool allow_outer_unsized)
{
	struct symbol *t1 = *t1p, *t2 = *t2p;
	bool outer = true;

	while (t1 && t2 && t1->type == SYM_ARRAY && t2->type == SYM_ARRAY) {
		examine_symbol_type(t1);
		examine_symbol_type(t2);
		if (outer && allow_outer_unsized &&
		    ((t1->array_size == NULL) != (t2->array_size == NULL))) {
			/* sized <-> unsized outermost array compatibility */
		} else {
			if ((t1->array_size == NULL) != (t2->array_size == NULL))
				return false;
			if (t1->array_size) {
				bool c1 = (t1->array_size->type == EXPR_VALUE);
				bool c2 = (t2->array_size->type == EXPR_VALUE);
				if (c1 != c2)
					return false;
				if (c1 && (t1->array_size->value != t2->array_size->value ||
					   t1->array_size->value_hi != t2->array_size->value_hi))
					return false;
			}
		}
		outer = false;
		t1 = ov_unwrap_type(t1->ctype.base_type, NULL, NULL);
		t2 = ov_unwrap_type(t2->ctype.base_type, NULL, NULL);
	}
	if (!t1 || !t2 || t1->type == SYM_ARRAY || t2->type == SYM_ARRAY)
		return false;
	*t1p = t1;
	*t2p = t2;
	return true;
}

static bool ov_array_types_same_unqual_ext(struct symbol *t1, struct symbol *t2,
					   bool allow_outer_unsized)
{
	if (!ov_unwrap_matching_arrays(&t1, &t2, allow_outer_unsized))
		return false;
	return ov_types_same(t1, t2, true);
}

static bool ov_array_types_same_unqual(struct symbol *t1, struct symbol *t2)
{
	return ov_array_types_same_unqual_ext(t1, t2, false);
}

static bool ov_multilevel_ptr_qual_ok(struct symbol *a, struct symbol *p,
				      bool all_const_so_far, unsigned int level,
				      uint64_t *qual_mask)
{
	unsigned long qa = 0, qp = 0;
	unsigned long qa_cvr, qp_cvr, added;
	struct ident *asa = NULL, *asp = NULL;
	struct symbol *ta = ov_ptr_target(a, &qa, &asa);
	struct symbol *tp = ov_ptr_target(p, &qp, &asp);

	if (ta && ta->type == SYM_ARRAY)
		ov_collect_array_quals(ta, &qa, &asa);
	if (tp && tp->type == SYM_ARRAY)
		ov_collect_array_quals(tp, &qp, &asp);
	if (asa != asp)
		return false;
	if ((qa & MOD_ATOMIC) != (qp & MOD_ATOMIC))
		return false;
	qa_cvr = qa & MOD_QUALIFIER;
	qp_cvr = qp & MOD_QUALIFIER;
	if (qa_cvr & ~qp_cvr)
		return false;
	added = qp_cvr & ~qa_cvr;
	if (added && !all_const_so_far)
		return false;
	if (added) {
		/* Levels >= 15 saturate into the top nibble (bits 60..63). */
		if (level < 15)
			*qual_mask |= ov_encode_quals(added) << (level * 4);
		else
			*qual_mask |= (ov_encode_quals(added) | 8ULL) << 60;
	}
	if (ta && tp && ta->type == SYM_PTR && tp->type == SYM_PTR)
		return ov_multilevel_ptr_qual_ok(ta, tp,
						 all_const_so_far && !!(qp_cvr & MOD_CONST),
						 level + 1, qual_mask);
	if (ta && tp && ta->type == SYM_ARRAY && tp->type == SYM_ARRAY) {
		struct symbol *e1 = ta, *e2 = tp;
		if (!ov_unwrap_matching_arrays(&e1, &e2, false))
			return false;
		if (e1->type == SYM_PTR && e2->type == SYM_PTR)
			return ov_multilevel_ptr_qual_ok(e1, e2,
							 all_const_so_far && !!(qp_cvr & MOD_CONST),
							 level + 1, qual_mask);
		return ov_types_same(e1, e2, true);
	}
	return ov_types_same(ta, tp, true);
}

static bool ov_has_pass_obj_size(struct symbol *cand);

static struct symbol *ov_find_fn_arg_symbol(struct expression *arg)
{
	while (arg && arg->type == EXPR_PREOP && arg->op == '(')
		arg = arg->unop;
	if (!arg || arg->ov_resolved)
		return NULL;
	if (arg->type == EXPR_SYMBOL && arg->symbol &&
	    (arg->ts_is_fn_decay || arg->ts_is_addrof) &&
	    is_fn_sym(arg->symbol))
		return arg->symbol;
	if (arg->type == EXPR_PREOP && arg->op == '*' &&
	    arg->ts_is_lval_deref && arg->unop &&
	    arg->unop->type == EXPR_SYMBOL && arg->unop->symbol &&
	    is_fn_sym(arg->unop->symbol))
		return arg->unop->symbol;
	return NULL;
}

static bool ov_is_str_lit_arg(struct symbol *arg_type)
{
	if (!arg_type || arg_type->type != SYM_NODE || !arg_type->string)
		return false;
	if (arg_type->initializer && arg_type->initializer->type == EXPR_STRING &&
	    (arg_type->initializer->utf8 ||
	     arg_type->initializer->wide == STRING_UTF16 ||
	     arg_type->initializer->wide == STRING_UTF32))
		return false;
	return true;
}

static bool ov_enum_int_compatible(struct symbol *t1, struct symbol *t2)
{
	if (!t1 || !t2)
		return false;
	if (t1->type == SYM_ENUM && t2->type != SYM_ENUM)
		return t1->ctype.base_type &&
		       ov_types_same(t1->ctype.base_type, t2, true);
	if (t2->type == SYM_ENUM && t1->type != SYM_ENUM)
		return t2->ctype.base_type &&
		       ov_types_same(t2->ctype.base_type, t1, true);
	return false;
}

static bool ov_fn_types_compatible_rec(struct symbol *t1, struct symbol *t2, int depth);

static bool ov_types_compatible_ext(struct symbol *t1, struct symbol *t2,
				    int depth, bool qualified)
{
	unsigned long q1 = 0, q2 = 0;

	if (depth > 32)
		return false;
	t1 = ov_unwrap_type(t1, &q1, NULL);
	t2 = ov_unwrap_type(t2, &q2, NULL);
	if (!t1 || !t2)
		return false;
	if ((q1 & MOD_ATOMIC) != (q2 & MOD_ATOMIC))
		return false;
	if (ov_types_same(t1, t2, true))
		return true;
	if (!qualified && ov_enum_int_compatible(t1, t2))
		return true;
	if (t1->type == SYM_ARRAY && t2->type == SYM_ARRAY) {
		if (!ov_unwrap_matching_arrays(&t1, &t2, true))
			return false;
		return ov_types_compatible_ext(t1, t2, depth + 1, qualified);
	}
	if (t1->type == SYM_FN && t2->type == SYM_FN)
		return ov_fn_types_compatible_rec(t1, t2, depth + 1);
	if (t1->type == SYM_PTR && t2->type == SYM_PTR) {
		unsigned long pq1 = 0, pq2 = 0;
		struct ident *pas1 = NULL, *pas2 = NULL;
		struct symbol *p1 = ov_ptr_target(t1, &pq1, &pas1);
		struct symbol *p2 = ov_ptr_target(t2, &pq2, &pas2);

		if (p1 && p1->type == SYM_ARRAY)
			ov_collect_array_quals(p1, &pq1, &pas1);
		if (p2 && p2->type == SYM_ARRAY)
			ov_collect_array_quals(p2, &pq2, &pas2);
		if (pas1 != pas2)
			return false;
		if ((pq1 & (MOD_QUALIFIER | MOD_ATOMIC)) !=
		    (pq2 & (MOD_QUALIFIER | MOD_ATOMIC)))
			return false;
		return ov_types_compatible_ext(p1, p2, depth + 1,
					       !!((pq1 | pq2) & MOD_QUALIFIER));
	}
	return false;
}

static bool ov_types_compatible(struct symbol *t1, struct symbol *t2, int depth)
{
	return ov_types_compatible_ext(t1, t2, depth, false);
}

static bool ov_fn_types_compatible_rec(struct symbol *t1, struct symbol *t2, int depth)
{
	unsigned long rq1, rq2;
	struct ident *ras1, *ras2;
	struct symbol *rb1, *rb2;
	struct symbol *proto;

	if (depth > 32 || !t1 || !t2 || t1->type != SYM_FN || t2->type != SYM_FN)
		return false;
	rq1 = t1->ctype.modifiers & (MOD_QUALIFIER | MOD_ATOMIC);
	rq2 = t2->ctype.modifiers & (MOD_QUALIFIER | MOD_ATOMIC);
	ras1 = t1->ctype.as;
	ras2 = t2->ctype.as;
	rb1 = ov_unwrap_type(t1->ctype.base_type, &rq1, &ras1);
	rb2 = ov_unwrap_type(t2->ctype.base_type, &rq2, &ras2);
	if (!ov_types_same_ext(rb1, rb2, false, rq1, ras1, rq2, ras2) &&
	    !(rq1 == rq2 && ras1 == ras2 &&
	      ov_types_compatible_ext(rb1, rb2, depth + 1,
				      !!(rq1 & MOD_QUALIFIER))))
		return false;
	if (t1->no_proto && t2->no_proto)
		return true;
	if (!t1->no_proto && !t2->no_proto) {
		struct symbol *a1, *a2;
		bool ok = true;

		if (t1->variadic != t2->variadic)
			return false;
		examine_fn_arguments(t1);
		examine_fn_arguments(t2);
		if (symbol_list_size(t1->arguments) != symbol_list_size(t2->arguments))
			return false;
		PREPARE_PTR_LIST(t1->arguments, a1);
		PREPARE_PTR_LIST(t2->arguments, a2);
		while (a1 && a2) {
			if (!!a1->pass_obj_size != !!a2->pass_obj_size ||
			    !ov_types_compatible(a1, a2, depth + 1)) {
				ok = false;
				break;
			}
			NEXT_PTR_LIST(a1);
			NEXT_PTR_LIST(a2);
		}
		FINISH_PTR_LIST(a2);
		FINISH_PTR_LIST(a1);
		return ok;
	}
	proto = t1->no_proto ? t2 : t1;
	if (proto->variadic)
		return false;
	examine_fn_arguments(proto);
	{
		struct symbol *a;
		FOR_EACH_PTR(proto->arguments, a) {
			struct symbol *u = ov_unwrap_type(a, NULL, NULL);
			if (!u)
				return false;
			if (u == &float_ctype || u == &bool_ctype)
				return false;
			if (ov_is_int_type(u) && !(u->ctype.modifiers & MOD_BITINT) &&
			    u->bit_size > 0 && u->bit_size < bits_in_int)
				return false;
		} END_FOR_EACH_PTR(a);
	}
	return true;
}

static bool ov_fn_types_compatible(struct symbol *t1, struct symbol *t2)
{
	return ov_fn_types_compatible_rec(t1, t2, 0);
}

/*
 * @allow_tu: look inside a transparent union parameter. Only the outermost
 * union is transparent, as in compatible_transparent_union(); this also
 * bounds the recursion for (invalid) self-referential unions.
 */
static struct ov_ics __rank_overload_arg(struct expression *arg, struct symbol *arg_type,
					 struct symbol *decayed_arg,
					 int arg_is_null, struct symbol *param,
					 bool allow_tu)
{
	struct ov_ics invalid = { OV_ICS_INVALID, 0, 0 };
	struct symbol *a = decayed_arg ? decayed_arg : ov_decay_arg_type(arg_type);
	struct symbol *p = ov_unwrap_type(param, NULL, NULL);
	struct symbol *ov_fn;

	if (!a || !p)
		return invalid;

	ov_fn = ov_find_fn_arg_symbol(arg);
	if (ov_fn && sym_has_overloads(ov_fn)) {
		struct symbol **cands = NULL;
		unsigned int nr, i, nr_plain = 0, nr_match = 0;

		nr = collect_overload_candidates(ov_fn, &cands);
		if (p->type == SYM_PTR) {
			unsigned long qp = 0;
			struct ident *asp = NULL;
			struct symbol *tp = ov_ptr_target(p, &qp, &asp);

			if (tp && tp->type == SYM_FN && !asp) {
				for (i = 0; i < nr; i++) {
					struct symbol *cfn = ov_unwrap_type(cands[i], NULL, NULL);
					if (ov_has_pass_obj_size(cands[i]))
						continue;
					if (cfn && cfn->type == SYM_FN &&
					    ov_types_same(cfn, tp, true))
						nr_match++;
				}
				free(cands);
				if (nr_match == 1)
					return (struct ov_ics){ OV_ICS_EXACT, 0, 0 };
				return invalid;
			}
			free(cands);
			return invalid;
		}
		if (p == &bool_ctype) {
			for (i = 0; i < nr; i++) {
				if (!ov_has_pass_obj_size(cands[i]))
					nr_plain++;
			}
			free(cands);
			if (nr_plain == 1)
				return (struct ov_ics){ OV_ICS_CONVERSION, 2, 0 };
			return invalid;
		}
		free(cands);
		return invalid;
	}

	if (!ov_is_str_lit_arg(arg_type) && ov_types_same(a, p, true))
		return (struct ov_ics){ OV_ICS_EXACT, 0, 0 };

	if (a->type == SYM_BITFIELD) {
		struct symbol *bf_base = ov_unwrap_type(a->ctype.base_type, NULL, NULL);
		if (bf_base && ov_types_same(bf_base, p, true))
			return (struct ov_ics){ OV_ICS_EXACT, 0, 0 };
	}

	/* Transparent union parameter: rank against each member and take the best */
	if (allow_tu && p->type == SYM_UNION && p->transparent_union) {
		struct ov_ics best = invalid;
		struct symbol *member;

		FOR_EACH_PTR(p->symbol_list, member) {
			struct ov_ics m = __rank_overload_arg(arg, arg_type, decayed_arg,
							      arg_is_null, member, false);
			if (m.rank != OV_ICS_INVALID &&
			    (best.rank == OV_ICS_INVALID ||
			     ov_ics_cmp(m, best) == OV_ORD_BETTER))
				best = m;
		} END_FOR_EACH_PTR(member);
		return best;
	}

	/* Bitwise / restricted types */
	if (p->type == SYM_RESTRICT) {
		if (a->type == SYM_FOULED && unfoul(a) == p)
			return (struct ov_ics){ OV_ICS_CONVERSION, 0, 0 };
		if (ov_is_int_type(a) && !restricted_value(arg, p))
			return (struct ov_ics){ OV_ICS_CONVERSION, 0, 0 };
		return invalid;
	}
	if (a->type == SYM_RESTRICT || a->type == SYM_FOULED) {
		if (p == &bool_ctype)
			return (struct ov_ics){ OV_ICS_CONVERSION, 1, 0 };
		return invalid;
	}

	/* Pointer target */
	if (p->type == SYM_PTR) {
		unsigned long qa = 0, qp = 0;
		struct ident *asa = NULL, *asp = NULL;
		struct symbol *tp = ov_ptr_target(p, &qp, &asp);

		if (arg_is_null && a == &null_ctype) {
			if (tp == &void_ctype) {
				if (qp == 0 && asp == NULL)
					return (struct ov_ics){ OV_ICS_EXACT, 0, 0 };
				/*
				 * Like Clang, rank a conversion to a pointer
				 * to void, whether or not qualified or in
				 * another address space, below a conversion
				 * to another pointer type.
				 */
				return (struct ov_ics){ OV_ICS_CONVERSION, 1, 0 };
			}
			return (struct ov_ics){ OV_ICS_CONVERSION, 0, 0 };
		}

		if (a->type == SYM_PTR) {
			struct symbol *ta = ov_ptr_target(a, &qa, &asa);
			bool same_target;

			if (ta && ta->type == SYM_ARRAY)
				ov_collect_array_quals(ta, &qa, &asa);
			if (tp && tp->type == SYM_ARRAY)
				ov_collect_array_quals(tp, &qp, &asp);
			if (asa != asp)
				return invalid;
			same_target = (ta && tp && ta->type == SYM_ARRAY && tp->type == SYM_ARRAY)
				? ov_array_types_same_unqual(ta, tp)
				: ov_types_same(ta, tp, true);
			if (same_target) {
				unsigned long qa_cvr = qa & MOD_QUALIFIER;
				unsigned long qp_cvr = qp & MOD_QUALIFIER;
				if ((qa & MOD_ATOMIC) != (qp & MOD_ATOMIC))
					return (struct ov_ics){ OV_ICS_INCOMPAT_PTR, 0, 0 };
				if (qa_cvr & ~qp_cvr)
					return (struct ov_ics){ OV_ICS_INCOMPAT_PTR, 0, 0 };
				if (qa_cvr == qp_cvr) {
					if (ov_is_str_lit_arg(arg_type))
						return (struct ov_ics){ OV_ICS_QUAL_ADJUST, 0, 8ULL };
					return (struct ov_ics){ OV_ICS_EXACT, 0, 0 };
				}
				return (struct ov_ics){ OV_ICS_QUAL_ADJUST, 0,
							ov_encode_quals(qp_cvr & ~qa_cvr) };
			}
			if (ta && tp &&
			    ((ta->type == SYM_PTR && tp->type == SYM_PTR) ||
			     (ta->type == SYM_ARRAY && tp->type == SYM_ARRAY))) {
				uint64_t qmask = 0;
				unsigned long qa_cvr = qa & MOD_QUALIFIER;
				unsigned long qp_cvr = qp & MOD_QUALIFIER;
				bool arr_qual = (ta->type == SYM_ARRAY) &&
						(qa_cvr || qp_cvr);

				if (ov_multilevel_ptr_qual_ok(a, p, true, 0, &qmask))
					return (struct ov_ics){ OV_ICS_QUAL_ADJUST, 0, qmask };
				if (ov_types_compatible_ext(ta, tp, 0, arr_qual)) {
					if ((qa & MOD_ATOMIC) != (qp & MOD_ATOMIC))
						return (struct ov_ics){ OV_ICS_INCOMPAT_PTR, 0, 0 };
					if (qa_cvr & ~qp_cvr)
						return (struct ov_ics){ OV_ICS_INCOMPAT_PTR, 0, 0 };
					if (qp_cvr & ~qa_cvr)
						return (struct ov_ics){ OV_ICS_CONVERSION, 3, 0 };
					return (struct ov_ics){ OV_ICS_CONVERSION, 0, 0 };
				}
				if (arr_qual) {
					struct symbol *e1 = ta, *e2 = tp;
					if (ov_unwrap_matching_arrays(&e1, &e2, true) &&
					    ov_enum_int_compatible(e1, e2)) {
						if ((qa & MOD_ATOMIC) != (qp & MOD_ATOMIC))
							return (struct ov_ics){ OV_ICS_INCOMPAT_PTR, 0, 0 };
						if (qa_cvr & ~qp_cvr)
							return (struct ov_ics){ OV_ICS_INCOMPAT_PTR, 0, 0 };
						return (struct ov_ics){ OV_ICS_CONVERSION, 3, 0 };
					}
				}
			}
			if (ov_enum_int_compatible(ta, tp)) {
				unsigned long qa_cvr = qa & MOD_QUALIFIER;
				unsigned long qp_cvr = qp & MOD_QUALIFIER;
				if ((qa & MOD_ATOMIC) != (qp & MOD_ATOMIC))
					return (struct ov_ics){ OV_ICS_INCOMPAT_PTR, 0, 0 };
				if (qa_cvr & ~qp_cvr)
					return (struct ov_ics){ OV_ICS_INCOMPAT_PTR, 0, 0 };
				if (qa_cvr || qp_cvr)
					return (struct ov_ics){ OV_ICS_CONVERSION, 3, 0 };
				return (struct ov_ics){ OV_ICS_CONVERSION, 0, 0 };
			}
			if (ta && tp && ta->type == SYM_FN && tp->type == SYM_FN &&
			    ov_fn_types_compatible(ta, tp))
				return (struct ov_ics){ OV_ICS_CONVERSION, 0, 0 };
			if ((ta && ta->type == SYM_FN) || (tp && tp->type == SYM_FN))
				return invalid;
			if (tp == &void_ctype) {
				unsigned long qa_cvr = qa & MOD_QUALIFIER;
				unsigned long qp_cvr = qp & MOD_QUALIFIER;
				if (qa_cvr & ~qp_cvr)
					return (struct ov_ics){ OV_ICS_INCOMPAT_PTR, 0, 0 };
				return (struct ov_ics){ OV_ICS_CONVERSION, 1,
							ov_encode_quals(qp_cvr & ~qa_cvr) };
			}
			if (ta == &void_ctype) {
				unsigned long qa_cvr = qa & MOD_QUALIFIER;
				unsigned long qp_cvr = qp & MOD_QUALIFIER;
				if (qa_cvr & ~qp_cvr)
					return (struct ov_ics){ OV_ICS_INCOMPAT_PTR, 0, 0 };
				return (struct ov_ics){ OV_ICS_CONVERSION, 3, 0 };
			}
			return (struct ov_ics){ OV_ICS_INCOMPAT_PTR, 0, 0 };
		}
		if (arg_is_null || a == &nullptr_ctype)
			return (struct ov_ics){ OV_ICS_CONVERSION, 0, 0 };
		return invalid;
	}

	/* nullptr_t target */
	if (p == &nullptr_ctype) {
		if (arg_is_null)
			return (struct ov_ics){ OV_ICS_CONVERSION, 0, 0 };
		return invalid;
	}

	/* Pointer / nullptr_t -> _Bool (worse than T* -> void*) */
	if (a->type == SYM_PTR || a == &nullptr_ctype) {
		if (p == &bool_ctype)
			return (struct ov_ics){ OV_ICS_CONVERSION, 2, 0 };
		return invalid;
	}

	/* Arithmetic / enum conversions */
	if ((ov_is_int_type(a) || ov_is_float_type(a)) &&
	    (ov_is_int_type(p) || ov_is_float_type(p))) {
		/* C99 floating-point promotions (per Clang OverloadableDocs) */
		if (ov_is_float_type(a) && ov_is_float_type(p)) {
			if ((a == &float_ctype && (p == &double_ctype || p == &ldouble_ctype)) ||
			    (a == &double_ctype && p == &ldouble_ctype))
				return (struct ov_ics){ OV_ICS_PROMOTION, 0, 0 };
			return (struct ov_ics){ OV_ICS_CONVERSION, 0, 0 };
		}
		/* Integer promotions */
		if (ov_is_int_type(a) && p->type == SYM_BASETYPE &&
		    p->ctype.base_type == &int_type && !(p->ctype.modifiers & MOD_BITINT)) {
			if (a->type == SYM_BITFIELD) {
				struct symbol *promo = NULL;
				if (a->bit_size >= 0 && a->bit_size < bits_in_int)
					promo = &int_ctype;
				else if (a->bit_size == bits_in_int)
					promo = (a->ctype.modifiers & MOD_UNSIGNED)
						? &uint_ctype : &int_ctype;
				if (promo && ov_basetypes_same(promo, p))
					return (struct ov_ics){ OV_ICS_PROMOTION, 0, 0 };
			} else {
				struct symbol *ae = (a->type == SYM_ENUM) ? a->ctype.base_type : a;
				if (ae && ae->type == SYM_BASETYPE && ae->ctype.base_type == &int_type) {
					struct symbol *promo = NULL;
					if (a->type == SYM_ENUM) {
						if (a->fixed_type) {
							if (ov_basetypes_same(ae, p))
								return (struct ov_ics){ OV_ICS_PROMOTION, 0, 0 };
							if (ae->rank < 0)
								promo = ((ae->ctype.modifiers & MOD_UNSIGNED) &&
									 ae->bit_size == bits_in_int)
									? &uint_ctype : &int_ctype;
							if (promo && ov_basetypes_same(promo, p))
								return (struct ov_ics){ OV_ICS_PROMOTION, 1, 0 };
							promo = NULL;
						} else if (ae->rank < 0) {
							promo = ((ae->ctype.modifiers & MOD_UNSIGNED) &&
								 ae->bit_size == bits_in_int)
								? &uint_ctype : &int_ctype;
						} else {
							promo = ae;
						}
					} else if (ae->rank < 0 && !(ae->ctype.modifiers & MOD_BITINT)) {
						promo = ((ae->ctype.modifiers & MOD_UNSIGNED) &&
							 ae->bit_size == bits_in_int)
							? &uint_ctype : &int_ctype;
					}
					if (promo && ov_basetypes_same(promo, p))
						return (struct ov_ics){ OV_ICS_PROMOTION, 0, 0 };
				}
			}
		}
		return (struct ov_ics){ OV_ICS_CONVERSION, 0, 0 };
	}

	return invalid;
}

static struct ov_ics rank_overload_arg(struct expression *arg, struct symbol *arg_type,
				       struct symbol *decayed_arg,
				       int arg_is_null, struct symbol *param)
{
	return __rank_overload_arg(arg, arg_type, decayed_arg, arg_is_null,
				   param, true);
}

enum fn_resolve_status {
	FN_RESOLVE_NONE = 0,
	FN_RESOLVE_UPDATED,
	FN_RESOLVE_ERROR,
};

static struct expression *unwrap_fn_addr_expr(struct expression *e);
static enum fn_resolve_status resolve_overload_for_target(struct symbol *target_ptr,
							  struct expression **rp);
static enum fn_resolve_status resolve_unresolved_fn_expr(struct expression *e, bool allow_bare_pos);
static bool check_unresolved_fn_addr(struct expression *e);

/*
 * Whether the default argument promotions change @type. Arguments of
 * such a type are not compatible with an unprototyped function type.
 */
static bool changed_by_default_promotions(struct symbol *type)
{
	while (type && (type->type == SYM_NODE || type->type == SYM_ENUM ||
			type->type == SYM_RESTRICT || type->type == SYM_FOULED))
		type = type->ctype.base_type;
	if (!type)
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
	examine_fn_arguments(proto);
	FOR_EACH_PTR(proto->arguments, arg) {
		if (changed_by_default_promotions(arg)) {
			sprintf(argdiff, "incompatible argument %d (default argument promotion)", i);
			return argdiff;
		}
		i++;
	} END_FOR_EACH_PTR(arg);
	return NULL;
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
		struct symbol *base1 = t1->ctype.base_type;
		struct symbol *base2 = t2->ctype.base_type;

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

		if (t1 == t2)
			break;
		if (!t1 || !t2)
			return "different types";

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
			examine_fn_arguments(t1);
			examine_fn_arguments(t2);
			PREPARE_PTR_LIST(t1->arguments, arg1);
			PREPARE_PTR_LIST(t2->arguments, arg2);
			i = 1;
			for (;;) {
				const char *diffstr;
				if (!arg1 && !arg2)
					break;
				if (!arg1 || !arg2)
					return "different argument counts";
				diffstr = type_difference(&arg1->ctype,
							  &arg2->ctype,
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
					return argdiff;
				}
				NEXT_PTR_LIST(arg1);
				NEXT_PTR_LIST(arg2);
				i++;
			}
			FINISH_PTR_LIST(arg2);
			FINISH_PTR_LIST(arg1);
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
		if (ts_track_provenance())
			expr_ts_prov_alloc(div)->orig_base = sub;
	}
		
	return ssize_t_ctype;
}

#define is_safe_type(type) ((type)->ctype.modifiers & MOD_SAFE)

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
	{
		enum fn_resolve_status st = resolve_unresolved_fn_expr(expr, false);
		if (st == FN_RESOLVE_ERROR) {
			expr->ctype = &bad_ctype;
			return NULL;
		}
		if (st == FN_RESOLVE_UPDATED)
			ctype = expr->ctype;
	}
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
	struct symbol *ctype;
	enum fn_resolve_status st;

	check_unresolved_fn_expr(expr->left, false);
	ctype = degenerate(expr->right);
	st = resolve_unresolved_fn_expr(expr->right, false);
	if (st == FN_RESOLVE_ERROR) {
		expr->ctype = &bad_ctype;
		return NULL;
	}
	if (st == FN_RESOLVE_UPDATED)
		ctype = expr->right->ctype;
	expr->ctype = unqualify_type(ctype);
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

	if (lclass == TYPE_PTR && unwrap_fn_addr_expr(left)) {
		if (resolve_unresolved_fn_expr(expr->left, false) == FN_RESOLVE_ERROR) {
			expr->ctype = &bad_ctype;
			return NULL;
		}
		left = expr->left;
		lclass = classify_type(left->ctype, &ltype);
	}
	if (rclass == TYPE_PTR && unwrap_fn_addr_expr(right)) {
		if (resolve_unresolved_fn_expr(expr->right, false) == FN_RESOLVE_ERROR) {
			expr->ctype = &bad_ctype;
			return NULL;
		}
		right = expr->right;
		rclass = classify_type(right->ctype, &rtype);
	}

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
		ctype = usual_conversions(expr->op, expr->left, expr->right,
					  lclass, rclass, ltype, rtype);
		if (ctype->type == SYM_RESTRICT || ctype->type == SYM_FOULED) {
			struct symbol *lb = unrestricted_type(ltype);
			struct symbol *rb = unrestricted_type(rtype);

			if (lb && lb->type == SYM_BITFIELD)
				lb = unrestricted_type(integer_promotion(lb));
			if (rb && rb->type == SYM_BITFIELD)
				rb = unrestricted_type(integer_promotion(rb));
			if (lb && rb)
				ctype = bigger_int_type(lb, rb);
		}
		expr->left = cast_to(expr->left, ctype);
		expr->right = cast_to(expr->right, ctype);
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
			if (is_null1 && is_null2) {
				ts_preserve_folded_compare(expr, left, right);
				expr_set_value(expr, expr->op == SPECIAL_EQUAL);
				expr->flags |= CEF_ACE;
			}
			goto OK;
		}
		if (ltype == &nullptr_ctype) {
			if (rclass & TYPE_PTR) {
				if (is_null1 && is_null2) {
					if (is_null2 == NULL_ZERO)
						bad_null(right);
					ts_preserve_folded_compare(expr, left, right);
					expr_set_value(expr, expr->op == SPECIAL_EQUAL);
					expr->flags |= CEF_ACE;
					goto OK;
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
				if (is_null1) {
					ts_preserve_folded_compare(expr, left, right);
					expr_set_value(expr, expr->op == SPECIAL_EQUAL);
					expr->flags |= CEF_ACE;
				} else {
					expr->right = cast_to(right, &nullptr_ctype);
				}
				goto OK;
			}
			return bad_expr_type(expr);
		}
		if (lclass & TYPE_PTR) {
			if (is_null1 && is_null2) {
				if (is_null1 == NULL_ZERO)
					bad_null(left);
				ts_preserve_folded_compare(expr, left, right);
				expr_set_value(expr, expr->op == SPECIAL_EQUAL);
				expr->flags |= CEF_ACE;
				goto OK;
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
			if (is_null2) {
				ts_preserve_folded_compare(expr, left, right);
				expr_set_value(expr, expr->op == SPECIAL_EQUAL);
				expr->flags |= CEF_ACE;
			} else {
				expr->left = cast_to(left, &nullptr_ctype);
			}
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
			int positive = expr->op == SPECIAL_EQUAL;
			ts_preserve_folded_compare(expr, left, right);
			expr_set_value(expr, positive);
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
	{
		bool fn_err = false;
		enum fn_resolve_status st = resolve_unresolved_fn_expr(expr->cond_false, false);
		if (st == FN_RESOLVE_ERROR)
			fn_err = true;
		else if (st == FN_RESOLVE_UPDATED)
			rtype = expr->cond_false->ctype;

		cond = &expr->conditional;
		ltype = ctype;
		if (expr->cond_true) {
			if (!evaluate_expression(expr->cond_true))
				return NULL;
			ltype = degenerate(expr->cond_true);
			st = resolve_unresolved_fn_expr(expr->cond_true, false);
			if (st == FN_RESOLVE_ERROR)
				fn_err = true;
			else if (st == FN_RESOLVE_UPDATED)
				ltype = expr->cond_true->ctype;
			cond = &expr->cond_true;
		}
		if (fn_err) {
			expr->ctype = &bad_ctype;
			return NULL;
		}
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
		ctype = ltype;
		typediff = type_difference(&ltype->ctype, &rtype->ctype,
					   qual, qual);
		if (!typediff)
			goto Qual;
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
	expr->ctype = ctype;
	return ctype;

Qual:
	if (qual & ~ctype->ctype.modifiers) {
		struct symbol *sym = alloc_symbol(ctype->pos, SYM_PTR);
		*sym = *ctype;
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
		if (tclass & TYPE_FLOAT && !compatible_float_op(op)) {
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
			if (sclass & TYPE_FOULED && unfoul(s) == t)
				goto Cast;
			if (!restricted_value(expr->right, t))
				return 1;
		} else if (op == SPECIAL_SHR_ASSIGN || op == SPECIAL_SHL_ASSIGN) {
			// shifts do integer promotions, but that's it.
			unrestrict(expr->left, tclass, &t);
			target = integer_promotion(t);

			unrestrict(expr->right, sclass, &s);
			source = integer_promotion(s);
			expr->right = cast_to(expr->right, source);

			// both gcc & clang seems to do this, so ...
			if (target->bit_size > source->bit_size)
				expr->right = cast_to(expr->right, &uint_ctype);

			goto Cast;
		} else if (!(sclass & TYPE_RESTRICT))
			goto usual;
		/* source and target would better be identical restricted */
		if (t == s)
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
				tclass, sclass, target, source);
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
		if ((sclass & TYPE_PTR) &&
		    resolve_unresolved_fn_expr(*rp, false) == FN_RESOLVE_ERROR) {
			*typediff = NULL;
			return 0;
		}
		*typediff = "different base types";
		return 0;
	}

	if (tclass & sclass & TYPE_NUM) {
		if (tclass & TYPE_RESTRICT) {
			/* allowed assignments unfoul */
			if (sclass & TYPE_FOULED && unfoul(s) == t)
				goto Cast;
			if (!restricted_value(*rp, target))
				goto Cast;
			if (s == t)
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
		enum fn_resolve_status st = resolve_overload_for_target(t, rp);
		if (st == FN_RESOLVE_ERROR ||
		    (st == FN_RESOLVE_NONE &&
		     resolve_unresolved_fn_expr(*rp, false) == FN_RESOLVE_ERROR)) {
			*typediff = NULL;
			return 0;
		}
		source = degenerate(*rp);
		sclass = classify_type(source, &s);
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
		if ((sclass & TYPE_PTR) &&
		    resolve_unresolved_fn_expr(*rp, false) == FN_RESOLVE_ERROR) {
			*typediff = NULL;
			return 0;
		}
		/* XXX: need to turn into comparison with NULL */
		if (is_bool_type(t) && ((sclass & TYPE_PTR) || s == &nullptr_ctype))
			goto Cast;
		*typediff = "different base types";
		return 0;
	}
	if ((sclass & TYPE_PTR) &&
	    resolve_unresolved_fn_expr(*rp, false) == FN_RESOLVE_ERROR) {
		*typediff = NULL;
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
	const char *typediff = NULL;

	if (!check_assignment_types(target, rp, &typediff)) {
		struct symbol *source = *rp ? (*rp)->ctype : NULL;
		if (typediff) {
			warning(expr->pos, "incorrect type in %s (%s)", where, typediff);
			info(expr->pos, "   expected %s", show_typename(target));
			info(expr->pos, "   got %s", show_typename(source));
		}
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

	if (rp && resolve_unresolved_fn_expr(*rp, false) == FN_RESOLVE_ERROR)
		return -1;

	FOR_EACH_PTR(t->symbol_list, member) {
		const char *typediff = NULL;
		if (check_assignment_types(member, rp, &typediff))
			return 1;
		if (!typediff)
			return -1;
	} END_FOR_EACH_PTR(member);

	return 0;
}

static int compatible_argument_type(struct expression *expr, struct symbol *target,
	struct expression **rp, const char *where)
{
	int tu = compatible_transparent_union(target, rp);
	if (tu)
		return tu > 0;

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

void examine_fn_arguments(struct symbol *fn)
{
	struct symbol *s;

	if (fn->fn_args_examined)
		return;
	ts_save_gen0_fn_args(fn);
	fn->fn_args_examined = 1;
	FOR_EACH_PTR(fn->arguments, s) {
		struct symbol *arg = evaluate_symbol(s);
		/* Array/function arguments silently degenerate into pointers */
		if (arg) {
			struct symbol *ptr;
			switch(arg->type) {
			case SYM_ARRAY:
			case SYM_FN:
				ptr = alloc_symbol(s->pos, SYM_PTR);
				if (arg->type == SYM_ARRAY)
					ptr->ctype = arg->ctype;
				else
					ptr->ctype.base_type = arg;
				combine_address_space(s->pos, &ptr->ctype.as, s->ctype.as);
				ptr->ctype.modifiers |= s->ctype.modifiers & MOD_PTRINHERIT;

				s->ctype.base_type = ptr;
				s->ctype.as = NULL;
				s->ctype.modifiers &= ~MOD_PTRINHERIT;
				if (arg->type == SYM_ARRAY) {
					if (arg->arr_const)
						s->ctype.modifiers |= MOD_CONST;
					if (arg->arr_volatile)
						s->ctype.modifiers |= MOD_VOLATILE;
					if (arg->arr_restrict)
						s->ctype.modifiers |= MOD_RESTRICT;
				}
				s->bit_size = 0;
				s->examined = 0;
				examine_symbol_type(s);
				arg = ptr;
				break;
			default:
				/* nothing */
				break;
			}
		}
		if (s->pass_obj_size) {
			struct symbol *bt = arg;
			unsigned long mods = s->ctype.modifiers;
			while (bt && bt->type == SYM_NODE) {
				mods |= bt->ctype.modifiers;
				bt = bt->ctype.base_type;
			}
			if (!bt || (bt != &bad_ctype &&
				    (bt->type != SYM_PTR || (mods & MOD_ATOMIC)))) {
				const char *pos_name = s->pass_obj_size >= 5 ?
					"pass_dynamic_object_size" : "pass_object_size";
				sparse_error(s->pos,
					     "'%s' attribute only applies to pointer parameters",
					     pos_name);
				s->pass_obj_size = 0;
			} else {
				if ((fn->stmt || fn->inline_stmt) &&
				    bt != &bad_ctype &&
				    !(s->ctype.modifiers & MOD_CONST)) {
					const char *pos_name = s->pass_obj_size >= 5 ?
						"pass_dynamic_object_size" : "pass_object_size";
					sparse_error(s->pos,
						     "'%s' attribute only applies to constant pointer arguments",
						     pos_name);
				}
				fn->has_pass_obj_size = 1;
			}
		}
	} END_FOR_EACH_PTR(s);
}

static struct symbol *convert_to_as_mod(struct symbol *sym, struct ident *as, int mod)
{
	/* Take the modifiers of the pointer, and apply them to the member */
	mod |= sym->ctype.modifiers;
	if (sym->ctype.as != as || sym->ctype.modifiers != mod) {
		struct symbol *newsym = alloc_symbol(sym->pos, SYM_NODE);
		*newsym = *sym;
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

	access_symbol(sym);
	if (sym->ctype.modifiers & MOD_REGISTER) {
		if (sym->ident)
			warning(expr->pos, "taking address of 'register' variable '%s'", show_ident(sym->ident));
		else
			warning(expr->pos, "taking address of 'register' compound literal");
		sym->ctype.modifiers &= ~MOD_REGISTER;
	}
	if (sym->type == SYM_NODE) {
		combine_address_space(sym->pos, &ptr->ctype.as, sym->ctype.as);
		ptr->ctype.modifiers |= sym->ctype.modifiers & MOD_PTRINHERIT;
		if (sym->ctype.ts_cap)
			ptr->ctype.ts_cap = sym->ctype.ts_cap;
		sym = sym->ctype.base_type;
	}
	if (degenerate && sym->type == SYM_ARRAY) {
		combine_address_space(sym->pos, &ptr->ctype.as, sym->ctype.as);
		ptr->ctype.modifiers |= sym->ctype.modifiers & MOD_PTRINHERIT;
		if (sym->ctype.ts_cap)
			ptr->ctype.ts_cap = sym->ctype.ts_cap;
		sym = sym->ctype.base_type;
	}
	ptr->ctype.base_type = sym;

	return node;
}

/* Arrays degenerate into pointers on pointer arithmetic */
static struct symbol *degenerate(struct expression *expr)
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
		{
			struct expression *orig = NULL;
			bool was_resolved = expr->ov_resolved;
			unsigned int was_tu_local = expr->ts_tu_local;
			if (ts_track_provenance()) {
				orig = __alloc_expression(0);
				orig->ts_tu_local = was_tu_local;
				expr_copy_from(orig, expr);
			}
			*expr = *expr->unop;
			clear_ts_provenance(expr);
			expr->ts_tu_local = was_tu_local;
			expr->ov_resolved = was_resolved || expr->ov_resolved;
			ctype = create_pointer(expr, ctype, 1);
			expr->ctype = ctype;
			expr->ts_is_array_decay = (base->type == SYM_ARRAY);
			expr->ts_is_fn_decay = (base->type == SYM_FN);
			if (orig)
				expr_ts_prov_alloc(expr)->orig_base = orig;
		}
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
	{
		bool was_resolved = op->ov_resolved;
		*expr = *op->unop;
		clear_ts_provenance(expr);
		expr->ov_resolved = was_resolved || expr->ov_resolved;
	}
	expr->ts_is_addrof = 1;
	if (ts_track_provenance())
		expr_ts_prov_alloc(expr)->orig_base = op;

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

	/* Simplify: *&(expr) => (expr) */
	if (op->type == EXPR_PREOP && op->op == '&') {
		expr_copy_from(expr, op->unop);
		expr->flags = CEF_NONE;
		return expr->ctype;
	}

	examine_symbol_type(ctype);

	/* Dereferencing a node drops all the node information. */
	if (ctype->type == SYM_NODE)
		ctype = ctype->ctype.base_type;

	target = ctype->ctype.base_type;

	switch (ctype->type) {
	default:
		expression_error(expr, "cannot dereference this type");
		return NULL;
	case SYM_FN:
		if (!check_unresolved_fn_expr(op, false))
			return NULL;
		expr_copy_from(expr, op);
		expr->ov_resolved = 1;
		return expr->ctype;
	case SYM_PTR:
		if (!check_unresolved_fn_expr(op, false))
			return NULL;
		if (op->ctype != ctype) {
			ctype = op->ctype;
			if (ctype->type == SYM_NODE)
				ctype = ctype->ctype.base_type;
			target = ctype->ctype.base_type;
		}
		examine_symbol_type(target);
		node = alloc_symbol(expr->pos, SYM_NODE);
		node->ctype.modifiers = target->ctype.modifiers & MOD_SPECIFIER;
		merge_type(node, ctype);
		break;

	case SYM_ARRAY:
		if (!lvalue_expression(op)) {
			expression_error(op, "non-lvalue array??");
			return NULL;
		}

		/* Do the implied "addressof" on the array */
		{
			struct expression *orig = NULL;
			unsigned int was_tu_local = op->ts_tu_local;
			if (ts_track_provenance()) {
				orig = __alloc_expression(0);
				orig->ts_tu_local = was_tu_local;
				expr_copy_from(orig, op);
			}
			*op = *op->unop;
			clear_ts_provenance(op);
			op->ts_tu_local = was_tu_local;
			op->ts_is_array_decay = 1;
			if (orig)
				expr_ts_prov_alloc(op)->orig_base = orig;
		}

		/*
		 * When an array is dereferenced, we need to pick
		 * up the attributes of the original node too..
		 */
		node = alloc_symbol(expr->pos, SYM_NODE);
		merge_type(node, op->ctype);
		merge_type(node, ctype);
		break;
	}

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
		if (!is_function(target))
			multiply = bits_to_bytes(target->bit_size);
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
		expr_copy_from(expr, expr->unop);
		expr->flags = flags;
		expr->ctype = ctype;
		expr->ts_is_unary_plus = 1;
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
Restr:
	if (restricted_unop(expr->op, &ctype))
		unrestrict(expr, class, &ctype);
	goto Normal;
}

static struct symbol *evaluate_preop(struct expression *expr)
{
	struct symbol *ctype = expr->unop->ctype;

	switch (expr->op) {
	case '(':
		expr_copy_from(expr, expr->unop);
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

	case '!': {
		enum fn_resolve_status st;
		ctype = degenerate(expr->unop);
		st = resolve_unresolved_fn_expr(expr->unop, false);
		if (st == FN_RESOLVE_ERROR) {
			expr->ctype = &bad_ctype;
			return NULL;
		}
		if (st == FN_RESOLVE_UPDATED)
			ctype = expr->unop->ctype;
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
			expr->right->fvalue = 0;
		} else if (is_fouled_type(ctype)) {
			warning(expr->pos, "%s degrades to integer",
				show_typename(ctype->ctype.base_type));
		}
		/* the result is int [6.5.3.3(5)]*/
		ctype = &int_ctype;
		break;
	}

	default:
		break;
	}
	expr->ctype = ctype;
	return ctype;
}

static struct symbol *find_identifier(struct ident *ident, struct symbol_list *_list, int *offset)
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
				struct symbol *sub;
				if (!ctype)
					continue;
				if (ctype->type != SYM_UNION && ctype->type != SYM_STRUCT)
					continue;
				sub = find_identifier(ident, ctype->symbol_list, offset);
				if (!sub)
					continue;
				*offset += sym->offset;
				return sub;
			}	
		}
	} while ((list = list->next) != head);
	return NULL;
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
	unsigned int mod;

	if (!evaluate_expression(deref))
		return NULL;
	if (!ident) {
		expression_error(expr, "bad member name");
		return NULL;
	}

	ctype = deref->ctype;
	examine_symbol_type(ctype);
	address_space = ctype->ctype.as;
	mod = ctype->ctype.modifiers;
	if (ctype->type == SYM_NODE) {
		ctype = ctype->ctype.base_type;
		combine_address_space(deref->pos, &address_space, ctype->ctype.as);
		mod |= ctype->ctype.modifiers;
	}
	if (!ctype || (ctype->type != SYM_STRUCT && ctype->type != SYM_UNION)) {
		expression_error(expr, "expected structure or union");
		return NULL;
	}
	offset = 0;
	member = find_identifier(ident, ctype->symbol_list, &offset);
	if (!member) {
		const char *type = ctype->type == SYM_STRUCT ? "struct" : "union";
		const char *name = "<unnamed>";
		int namelen = 9;
		if (ctype->ident) {
			name = ctype->ident->name;
			namelen = ctype->ident->len;
		}
		if (ctype->symbol_list)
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
	struct symbol *orig_member = member;
	struct symbol *parent_record = ctype;
	struct expression *orig_deref = deref;
	unsigned int was_arrow = !orig_deref->ts_is_member_deref && orig_deref->ts_is_arrow;

	member = convert_to_as_mod(member, address_space,
				    mod & (MOD_PTRINHERIT | MOD_CONSTEXPR));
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
		expr->ts_is_member_deref = 1;
		expr->ts_is_arrow = was_arrow;
		if (ts_track_provenance()) {
			struct ts_expr_prov *p = expr_ts_prov_alloc(expr);
			p->member_sym = orig_member;
			p->member_parent = parent_record;
			p->orig_base = was_arrow ? orig_deref->unop : orig_deref;
		}
		return member;
	}

	deref = deref->unop;
	expr->deref = deref;

	add = evaluate_offset(deref, offset);
	expr->type = EXPR_PREOP;
	expr->op = '*';
	expr->unop = add;
	expr->ts_is_member_deref = 1;
	expr->ts_is_arrow = was_arrow;
	if (ts_track_provenance()) {
		struct ts_expr_prov *p = expr_ts_prov_alloc(expr);
		p->member_sym = orig_member;
		p->member_parent = parent_record;
		p->orig_base = was_arrow ? orig_deref->unop : orig_deref;
	}
	if (mod & MOD_CONSTEXPR) {
		if (is_float_type(ctype))
			expr->flags = CEF_SET_FLOAT;
		else if (is_int_type(ctype))
			expr->flags = CEF_SET_ICE;
		else
			expr->flags = CEF_ADDR;
	}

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
		sym = evaluate_expression(expr->cast_expression);
		if (!sym)
			return NULL;
		if (!check_unresolved_fn_expr(expr->cast_expression, true))
			return NULL;
		sym = expr->cast_expression->ctype;
		/*
		 * Expressions of restricted types will possibly get
		 * promoted - check that here
		 */
		if (is_restricted_type(sym)) {
			if (sym->bit_size < bits_in_int && is_promoted(expr->cast_expression))
				sym = &int_ctype;
		} else if (is_fouled_type(sym)) {
			sym = &int_ctype;
		}
	}
	examine_symbol_type(sym);
	if (is_bitfield_type(sym)) {
		expression_error(expr, "trying to examine bitfield type");
		return NULL;
	}
	return sym;
}

static struct symbol *evaluate_sizeof(struct expression *expr)
{
	struct symbol *type;
	int size;

	type = evaluate_type_information(expr);
	if (!type)
		return NULL;

	size = type->bit_size;

	if (size < 0 && is_void_type(type)) {
		if (Wpointer_arith)
			warning(expr->pos, "expression using sizeof(void)");
		size = bits_in_char;
	}

	if (is_bool_type(type)) {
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

		if (type->type == SYM_NODE)
			type = type->ctype.base_type;	// strip the SYM_NODE
		base_type = get_base_type(type);
		if (!base_type)
			goto error;
		if (base_type->bit_size <= 0) {
			base = alloc_expression(expr->pos, EXPR_SIZEOF);
			base->cast_type = base_type;
			if (!evaluate_sizeof(base))
				goto error;
		} else {
			base = alloc_expression(expr->pos, EXPR_VALUE);
			base->value = bits_to_bytes(base_type->bit_size);
			base->ctype = size_t_ctype;
		}
		size = alloc_expression(expr->pos, EXPR_CAST);
		size->cast_type = size_t_ctype;
		size->cast_expression = type->array_size;
		if (!evaluate_expression(size))
			goto error;
		size->ts_sizeof_vla = 1;
		expr->left = size;
		expr->right = base;
		expr->type = EXPR_BINOP;
		expr->op = '*';
		expr->ts_sizeof_vla = 1;
		return expr->ctype = size_t_ctype;
	}

error:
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

static int evaluate_arguments_inner(struct symbol_list *argtypes,
				    struct expression_list *head,
				    bool already_evaluated)
{
	struct expression *expr;
	struct symbol *argtype;
	int i = 1;

	PREPARE_PTR_LIST(argtypes, argtype);
	FOR_EACH_PTR (head, expr) {
		struct expression **p = THIS_ADDRESS(expr);
		struct symbol *ctype, *target;
		ctype = already_evaluated ? expr->ctype : evaluate_expression(expr);

		if (!ctype)
			return 0;

		target = argtype;
		if (!target) {
			struct symbol *type;
			int class = classify_type(ctype, &type);
			if (is_int(class)) {
				*p = cast_to(expr, integer_promotion(type));
			} else if (class & TYPE_FLOAT) {
				if (type->rank < 0)
					*p = cast_to(expr, &double_ctype);
			} else if (class & TYPE_PTR) {
				if (expr->ctype == &null_ctype)
					*p = cast_to(expr, &ptr_ctype);
				else {
					degenerate(expr);
					check_unresolved_fn_addr(expr);
				}
			} else if (type == &nullptr_ctype) {
				degenerate(expr);
			}
		} else if (!target->forced_arg) {
			static char where[30];
			examine_symbol_type(target);
			sprintf(where, "argument %d", i);
			compatible_argument_type(expr, target, p, where);
		} else {
			struct symbol *t;
			examine_symbol_type(target);
			if (is_func_type(ctype) || unwrap_fn_addr_expr(expr)) {
				degenerate(expr);
				if (classify_type(target, &t) == TYPE_PTR) {
					if (resolve_overload_for_target(t, p) == FN_RESOLVE_NONE)
						check_unresolved_fn_addr(*p);
				} else {
					check_unresolved_fn_addr(*p);
				}
			}
		}

		i++;
		NEXT_PTR_LIST(argtype);
	} END_FOR_EACH_PTR(expr);
	FINISH_PTR_LIST(argtype);
	return 1;
}

int evaluate_arguments(struct symbol_list *argtypes, struct expression_list *head)
{
	return evaluate_arguments_inner(argtypes, head, false);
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
}

static void convert_ident(struct expression *e)
{
	struct expression *child = e->ident_expression;
	int offset = e->offset;

	e->type = EXPR_POS;
	e->init_offset = offset;
	e->init_nr = 1;
	e->init_expr = child;
}

static void convert_designators(struct expression *e)
{
	while (e) {
		if (e->type == EXPR_INDEX)
			convert_index(e);
		else if (e->type == EXPR_IDENTIFIER)
			convert_ident(e);
		else
			break;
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
					  struct expression **v)
{
	struct expression *e = *v, *new;

	if (ctype->type == SYM_NODE)
		ctype = ctype->ctype.base_type;

	if (class & TYPE_PTR) { /* array */
		if (!ctype->bit_size)
			return NULL;
		new = alloc_expression(e->pos, EXPR_INDEX);
		new->idx_expression = e;
		new->ctype = ctype->ctype.base_type;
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
					    struct symbol *ctype)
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
			if (ctype->bit_size >= 0 && type->bit_size >= 0) {
				unsigned offset = array_element_offset(type->bit_size, e->idx_to);
				if (offset >= ctype->bit_size) {
					err = "index out of bounds in";
					break;
				}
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
static struct expression *next_designators(struct expression *old,
			     struct symbol *ctype,
			     struct expression *e, struct expression **v)
{
	struct expression *new = NULL;

	if (!old)
		return NULL;
	if (old->type == EXPR_INDEX) {
		struct expression *copy;
		unsigned n;

		copy = next_designators(old->idx_expression,
					old->ctype, e, v);
		if (!copy) {
			n = old->idx_to + 1;
			if (array_element_offset(old->ctype->bit_size, n) == ctype->bit_size) {
				convert_index(old);
				return NULL;
			}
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

		copy = next_designators(old->ident_expression,
					old->ctype, e, v);
		if (!copy) {
			field = old->field->next_subobject;
			if (!field) {
				convert_ident(old);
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
		convert_ident(old);
	}
	return new;
}

static int handle_initializer(struct expression **ep, int nested,
		int class, struct symbol *ctype, unsigned long mods);

/*
 * deal with traversing subobjects [6.7.8(17,18,20)]
 */
static void handle_list_initializer(struct expression *expr,
		int class, struct symbol *ctype, unsigned long mods)
{
	struct expression *e, *last = NULL, *top = NULL, *next;
	int jumped = 0;	// has the last designator multiple levels?

	if (expr->zero_init)
		free_ptr_list(&expr->expr_list);

	FOR_EACH_PTR(expr->expr_list, e) {
		struct expression **v;
		struct symbol *type;
		int lclass;

		if (e->type != EXPR_INDEX && e->type != EXPR_IDENTIFIER) {
			struct symbol *struct_sym;
			if (!top) {
				top = e;
				last = first_subobject(ctype, class, &top);
			} else {
				last = next_designators(last, ctype, e, &top);
			}
			if (!last) {
				excess(e, class & TYPE_PTR ? "array" :
							"struct or union");
				DELETE_CURRENT_PTR(e);
				continue;
			}
			struct_sym = ctype->type == SYM_NODE ? ctype->ctype.base_type : ctype;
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
			next = check_designators(e, ctype);
			if (!next) {
				DELETE_CURRENT_PTR(e);
				continue;
			}
			top = next;
			/* deeper than one designator? */
			jumped = top != e;
			convert_designators(last);
			last = e;
		}

found:
		lclass = classify_type(top->ctype, &type);
		if (top->type == EXPR_INDEX)
			v = &top->idx_expression;
		else
			v = &top->ident_expression;

		mods |= ctype->ctype.modifiers & (MOD_STORAGE | MOD_TLS | MOD_CONSTEXPR);
		if (handle_initializer(v, 1, lclass, top->ctype, mods))
			continue;

		if (!(lclass & TYPE_COMPOUND)) {
			warning(e->pos, "bogus scalar initializer");
			DELETE_CURRENT_PTR(e);
			continue;
		}

		next = first_subobject(type, lclass, v);
		if (next) {
			warning(e->pos, "missing braces around initializer");
			top = next;
			goto found;
		}

		DELETE_CURRENT_PTR(e);
		excess(e, lclass & TYPE_PTR ? "array" : "struct or union");

	} END_FOR_EACH_PTR(e);

	convert_designators(last);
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
		tmp.ts_has_prov = 0;
		if (!is_null_pointer_constant(&tmp) &&
		    !(((sclass & TYPE_PTR) || is_nullptr_type(stype)) &&
		      is_zero_constant(&tmp)))
			sparse_error(orig->pos,
				     "constexpr pointer initializer is not null");
		expr_ts_prov_remove(&tmp);
		return;
	}

	if (is_int(tclass)) {
		int sw, tw;
		bool s_unsigned, t_unsigned, s_neg;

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
		tmp.ts_has_prov = 0;
		expand_constexpr_initializer(&tmp);
		expr_ts_prov_remove(&tmp);
		if (tmp.type != EXPR_VALUE) {
			sparse_error(orig->pos,
				     "non-constant initializer for constexpr object");
			return;
		}
		sw = effective_int_width(stype);
		s_unsigned = (stype->ctype.modifiers & MOD_UNSIGNED) != 0;
		s_neg = !s_unsigned &&
			(sw > 64 ? tmp.value_neg :
				   (sw > 0 && (tmp.value & sign_bit(sw)) != 0));
		if (is_bool_type(ttype)) {
			if (s_neg || tmp.value_hi != 0 ||
			    (tmp.value != 0 && tmp.value != 1))
				sparse_error(
					orig->pos,
					"constexpr initializer not representable in target type");
			return;
		}
		tw = effective_int_width(ttype);
		t_unsigned = (ttype->ctype.modifiers & MOD_UNSIGNED) != 0;
#ifdef __SIZEOF_INT128__
		if (s_neg) {
			__int128 sval =
				sw > 64 ?
					(__int128)(((unsigned __int128)tmp.value_hi << 64) |
						   tmp.value) :
					(__int128)bits_extend(tmp.value, sw, 1);
			if (t_unsigned ||
			    (tw < 128 && sval < -((__int128)1 << (tw - 1))))
				sparse_error(
					orig->pos,
					"constexpr initializer not representable in target type");
		} else {
			unsigned __int128 uval =
				sw > 64 ?
					(((unsigned __int128)tmp.value_hi << 64) |
					 tmp.value) :
					(unsigned __int128)(unsigned long long)zero_extend(
						tmp.value, sw);
			int max_bits = t_unsigned ? tw : (tw - 1);
			if ((max_bits <= 0 && uval != 0) ||
			    (max_bits > 0 && max_bits < 128 &&
			     (uval >> max_bits) != 0))
				sparse_error(
					orig->pos,
					"constexpr initializer not representable in target type");
		}
#else
		if (s_neg) {
			long long sval = sw > 64 ? (long long)tmp.value :
						   bits_extend(tmp.value, sw, 1);
			if (t_unsigned ||
			    (tw < 64 && sval < -(1LL << (tw - 1))))
				sparse_error(
					orig->pos,
					"constexpr initializer not representable in target type");
		} else {
			unsigned long long uval =
				sw > 64 ? tmp.value :
					  (unsigned long long)zero_extend(tmp.value, sw);
			int max_bits = t_unsigned ? tw : (tw - 1);
			if ((max_bits <= 0 && uval != 0) ||
			    (max_bits > 0 && max_bits < 64 &&
			     (uval >> max_bits) != 0))
				sparse_error(
					orig->pos,
					"constexpr initializer not representable in target type");
		}
#endif
		return;
	}

	if (tclass & TYPE_FLOAT) {
		if (!(orig->flags & CEF_ACE) || !(sclass & TYPE_NUM)) {
			sparse_error(orig->pos,
				     "non-constant initializer for constexpr object");
			return;
		}
		tmp = *orig;
		tmp.ts_has_prov = 0;
		expand_constexpr_initializer(&tmp);
		expr_ts_prov_remove(&tmp);
		if (sclass & TYPE_FLOAT) {
			long double fv;
			if (tmp.type != EXPR_FVALUE) {
				sparse_error(
					orig->pos,
					"non-constant initializer for constexpr object");
				return;
			}
			fv = tmp.fvalue;
			if (stype->rank > ttype->rank && fv == fv) {
				bool ok = ttype->rank < 0 ?
						  ((long double)(float)fv == fv) :
						  (ttype->rank == 0 ?
							   ((long double)(double)fv == fv) :
							   true);
				if (!ok)
					sparse_error(
						orig->pos,
						"constexpr initializer not representable in target type");
			}
		} else if (is_int(sclass)) {
			int sw = effective_int_width(stype);
			bool s_unsigned = (stype->ctype.modifiers & MOD_UNSIGNED) != 0;
			bool s_neg = !s_unsigned &&
				     (sw > 64 ? tmp.value_neg :
						(sw > 0 && (tmp.value & sign_bit(sw)) != 0));
			if (tmp.type != EXPR_VALUE) {
				sparse_error(
					orig->pos,
					"non-constant initializer for constexpr object");
				return;
			}
			if (s_neg) {
				long long sval = sw > 64 ? (long long)tmp.value :
							   bits_extend(tmp.value, sw, 1);
				long double ld = ttype->rank < 0 ?
							 (long double)(float)sval :
							 (ttype->rank == 0 ?
								  (long double)(double)sval :
								  (long double)sval);
				if (sval != LLONG_MIN &&
				    (ld <= (long double)LLONG_MIN ||
				     (long long)ld != sval))
					sparse_error(
						orig->pos,
						"constexpr initializer not representable in target type");
			} else {
				unsigned long long uval =
					sw > 64 ? tmp.value :
						  (unsigned long long)zero_extend(tmp.value, sw);
				long double ld = ttype->rank < 0 ?
							 (long double)(float)uval :
							 (ttype->rank == 0 ?
								  (long double)(double)uval :
								  (long double)uval);
				if (ld >= 18446744073709551616.0L ||
				    (unsigned long long)ld != uval)
					sparse_error(
						orig->pos,
						"constexpr initializer not representable in target type");
			}
		}
	}
}

static int handle_initializer(struct expression **ep, int nested,
		int class, struct symbol *ctype, unsigned long mods)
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
		struct expression *first = first_expression(e->expr_list);

		while (first && first->type == EXPR_PREOP && first->op == '(')
			first = first->unop;
		if (is_string_type(ctype, first)) {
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
		handle_list_initializer(e, class, ctype, mods);
		return 1;
	}

	/* string */
	if (is_string_literal(&e)) {
		/* either we are doing array of char, or we'll have to dig in */
		if (is_string_type(ctype, e)) {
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
	expr_copy_from(p, e);
	type = evaluate_expression(p);
	if (ctype->bit_size != -1) {
		struct symbol *char_type = e->wide ? wide_string_char_type(e->wide) : &char_ctype;
		unsigned int size_with_null = (unsigned int)ctype->bit_size +
					      (unsigned int)char_type->bit_size;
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

static void evaluate_initializer(struct symbol *ctype, struct expression **ep)
{
	struct symbol *type;
	int class = classify_type(ctype, &type);
	if ((type->type == SYM_STRUCT || type->type == SYM_UNION) &&
	    (type->bit_size < 0 || !type->endpos.line)) {
		expression_error(*ep, "initializer for incomplete type");
		return;
	}
	if (!handle_initializer(ep, 0, class, ctype, 0))
		expression_error(*ep, "invalid initializer");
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
		expr->ts_is_bool_cast = 1;
		return expr->ctype;
	}
	if (oclass & TYPE_PTR)
		zero->ctype = otype;
	expr->op = SPECIAL_NOTEQUAL;
	ctype = usual_conversions(expr->op, old, zero,
			oclass, TYPE_NUM, otype, zero->ctype);
	expr->type = EXPR_COMPARE;
	expr->left = cast_to(old, ctype);
	expr->right = cast_to(zero, ctype);
	expr->ts_is_bool_cast = 1;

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

	sym->initializer = source;
	evaluate_symbol(sym);

	addr->ctype = &lazy_ptr_ctype;	/* Lazy eval */
	addr->symbol = sym;
	if (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC | MOD_TLS))
		addr->flags |= CEF_ADDR;

	expr->type = EXPR_PREOP;
	expr->op = '*';
	expr->deref = addr;
	expr->ctype = sym;
	expr->ts_is_lval_deref = 1;
	if (sym->ctype.modifiers & MOD_CONSTEXPR) {
		struct symbol *base_type = get_base_type(sym);
		if (is_float_type(base_type))
			expr->flags = CEF_SET_FLOAT;
		else if (is_int_type(base_type))
			expr->flags = CEF_SET_ICE;
		else
			expr->flags = CEF_ADDR;
	}
	return sym;
}

static struct symbol *evaluate_cast(struct expression *expr)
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

	ctype = examine_symbol_type(expr->cast_type);
	ctype = unqualify_type(ctype);
	expr->ctype = ctype;
	expr->cast_type = ctype;

	evaluate_expression(source);
	degenerate(source);

	tclass = classify_type(ctype, &ttype);
	if (tclass == TYPE_PTR) {
		enum fn_resolve_status st = resolve_overload_for_target(ttype, &expr->cast_expression);
		if (st == FN_RESOLVE_NONE)
			st = resolve_unresolved_fn_expr(expr->cast_expression, false);
		if (st == FN_RESOLVE_ERROR) {
			expr->ctype = &bad_ctype;
			return NULL;
		}
		source = expr->cast_expression;
	} else {
		if (resolve_unresolved_fn_expr(source, false) == FN_RESOLVE_ERROR) {
			expr->ctype = &bad_ctype;
			return NULL;
		}
	}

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
		if (!is_bool_type(ttype) && tclass != TYPE_PTR)
			expression_error(expr, "conversion from 'nullptr_t' to '%s'",
					 show_typename(ctype));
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

	if (ttype != stype) {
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
	}

	if ((ttype == &ulong_ctype || ttype == uintptr_ctype) && !Wcast_from_as)
		tas = &bad_address_space;
	else if (tclass == TYPE_PTR) {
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
		struct symbol *csym = expr->cast_type;
		bool has_ts_cap = false;

		while (csym) {
			if (csym->ctype.ts_cap) {
				has_ts_cap = true;
				break;
			}
			if (csym->type != SYM_NODE)
				break;
			csym = csym->ctype.base_type;
		}
		/*
		 * A zero cast to a capability-annotated 'void *' keeps its
		 * type only while that type matters to the thread-safety
		 * code; otherwise it is an ordinary null pointer constant.
		 */
		if ((!has_ts_cap || !ts_track_provenance()) &&
		    ttype->ctype.base_type == &void_ctype) {
			if (is_zero_constant(source)) {
				/* NULL */
				if (ts_track_provenance() &&
				    (source->type != EXPR_VALUE || source->ts_has_prov))
					expr_ts_prov_alloc(expr)->orig_base = source;
				expr_set_value(expr, 0);
				expr->ctype = &null_ctype;
				return expr->ctype;
			}
		}
	}

	if (is_bool_type(ttype))
		cast_to_bool(expr);

	// checks pointers to restricted
	while (Wbitwise_pointer && tclass == TYPE_PTR && sclass == TYPE_PTR) {
		tclass = classify_type(ttype->ctype.base_type, &ttype);
		sclass = classify_type(stype->ctype.base_type, &stype);
		if (ttype == stype)
			break;
		if (!ttype || !stype)
			break;
		if (ttype == &void_ctype || stype == &void_ctype)
			break;
		if (tclass & TYPE_RESTRICT) {
			warning(expr->pos, "cast to %s", show_typename(ctype));
			break;
		}
		if (sclass & TYPE_RESTRICT) {
			warning(expr->pos, "cast from %s", show_typename(source->ctype));
			break;
		}
	}
out:
	return ctype;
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

static struct expression *find_overload_fn_expr(struct expression *fn,
						bool *had_addrof)
{
	bool addrof = false;

	while (fn) {
		if (fn->type == EXPR_PREOP &&
		    (fn->op == '(' || fn->op == '&')) {
			if (fn->op == '&')
				addrof = true;
			fn = fn->unop;
			continue;
		}
		if (fn->type == EXPR_SYMBOL && fn->symbol &&
		    is_fn_sym(fn->symbol) &&
		    (sym_has_overloads(fn->symbol) ||
		     (addrof && ov_has_pass_obj_size(fn->symbol)))) {
			if (had_addrof)
				*had_addrof = addrof;
			return fn;
		}
		break;
	}
	return NULL;
}

static bool sym_own_pass_obj_size(struct symbol *cand)
{
	struct symbol *fn = ov_unwrap_type(cand, NULL, NULL);
	struct symbol *param;

	if (!fn || fn->type != SYM_FN)
		return false;
	if (fn->fn_args_examined)
		return fn->has_pass_obj_size != 0;
	FOR_EACH_PTR(fn->arguments, param) {
		if (param->pass_obj_size > 0)
			return true;
	} END_FOR_EACH_PTR(param);
	return false;
}

static bool ov_has_pass_obj_size(struct symbol *cand)
{
	struct symbol *s;

	if (!cand)
		return false;
	if (sym_own_pass_obj_size(cand))
		return true;
	if (cand->type != SYM_NODE || cand->namespace != NS_SYMBOL ||
	    (cand->ts_parent && (cand->ts_parent->type == SYM_STRUCT ||
				 cand->ts_parent->type == SYM_UNION)))
		return false;
	for (s = cand->same_symbol; s; s = s->same_symbol) {
		if (s->namespace != NS_SYMBOL ||
		    (s->ts_parent && (s->ts_parent->type == SYM_STRUCT ||
				      s->ts_parent->type == SYM_UNION)))
			break;
		if (!same_tu_pos(cand->pos, s->pos))
			continue;
		if (sym_own_pass_obj_size(s))
			return true;
	}
	return false;
}

static struct expression *unwrap_fn_addr_expr(struct expression *e)
{
	while (e && e->type == EXPR_PREOP && e->op == '(')
		e = e->unop;
	if (!e || e->type != EXPR_SYMBOL || !e->symbol)
		return NULL;
	if (!(e->ts_is_fn_decay || e->ts_is_addrof))
		return NULL;
	if (!is_fn_sym(e->symbol))
		return NULL;
	return e;
}

static void rewrite_fn_addr_symbol(struct expression *e, struct symbol *match)
{
	struct expression *orig_base;

	if (match == e->symbol)
		return;
	examine_symbol_type(match);
	e->symbol = match;
	e->ctype = create_pointer(e, match, 1);
	mark_addressable(e);
	orig_base = expr_ts_orig_base(e);
	if (orig_base) {
		if (orig_base->type == EXPR_SYMBOL) {
			orig_base->symbol = match;
			orig_base->ctype = match;
		} else if (orig_base->type == EXPR_PREOP &&
			   orig_base->op == '*' &&
			   orig_base->unop &&
			   orig_base->unop->type == EXPR_SYMBOL) {
			orig_base->ctype = match;
			orig_base->unop->symbol = match;
			if (orig_base->unop->ctype &&
			    orig_base->unop->ctype != &lazy_ptr_ctype)
				orig_base->unop->ctype = create_pointer(orig_base->unop, match, 1);
		}
	}
}

static enum fn_resolve_status resolve_unresolved_fn_expr(struct expression *e,
							 bool allow_bare_pos)
{
	struct expression *orig = e, *w;
	struct symbol **cands = NULL;
	struct symbol *sym, *unique_plain = NULL;
	unsigned int nr, i, nr_plain = 0, nr_pos = 0;
	bool is_bare = false;

	while (e && e->type == EXPR_PREOP && e->op == '(')
		e = e->unop;
	if (!e || e->ov_resolved)
		return FN_RESOLVE_NONE;
	if (e->type == EXPR_SYMBOL && e->symbol &&
	    (e->ts_is_fn_decay || e->ts_is_addrof) &&
	    is_fn_sym(e->symbol)) {
		sym = e->symbol;
	} else if (e->type == EXPR_PREOP && e->op == '*' &&
		   e->ts_is_lval_deref && e->unop &&
		   e->unop->type == EXPR_SYMBOL && e->unop->symbol &&
		   is_fn_sym(e->unop->symbol)) {
		sym = e->unop->symbol;
		is_bare = true;
	} else {
		return FN_RESOLVE_NONE;
	}

	if (!sym_has_overloads(sym)) {
		if (!(allow_bare_pos && is_bare) && ov_has_pass_obj_size(sym)) {
			sparse_error(e->pos,
				     "cannot take address of function '%s' with pass_object_size attribute",
				     show_ident(sym->ident));
			return FN_RESOLVE_ERROR;
		}
		return FN_RESOLVE_NONE;
	}

	nr = collect_overload_candidates(sym, &cands);
	if (allow_bare_pos && is_bare && nr <= 1) {
		if (nr == 1 && cands[0] != sym) {
			struct symbol *match = cands[0];
			free(cands);
			examine_symbol_type(match);
			e->unop->symbol = match;
			e->unop->ctype = create_pointer(e->unop, match, 1);
			e->ctype = match;
			for (w = orig; w != e; w = w->unop)
				w->ctype = e->ctype;
			return FN_RESOLVE_UPDATED;
		}
		free(cands);
		return FN_RESOLVE_NONE;
	}
	for (i = 0; i < nr; i++) {
		if (ov_has_pass_obj_size(cands[i])) {
			nr_pos++;
		} else {
			nr_plain++;
			unique_plain = cands[i];
		}
	}
	if (nr_plain == 1) {
		free(cands);
		e->ov_resolved = 1;
		if (unique_plain != sym) {
			if (is_bare) {
				examine_symbol_type(unique_plain);
				e->unop->symbol = unique_plain;
				e->unop->ctype = create_pointer(e->unop, unique_plain, 1);
				e->ctype = unique_plain;
			} else {
				rewrite_fn_addr_symbol(e, unique_plain);
			}
			for (w = orig; w != e; w = w->unop)
				w->ctype = e->ctype;
			return FN_RESOLVE_UPDATED;
		}
		return FN_RESOLVE_NONE;
	}
	if (nr_plain == 0 && nr_pos > 0 && !(allow_bare_pos && is_bare)) {
		sparse_error(e->pos,
			     "cannot take address of function '%s' with pass_object_size attribute",
			     show_ident(sym->ident));
	} else {
		sparse_error(e->pos,
			     "address of overloaded function '%s' is ambiguous",
			     show_ident(sym->ident));
		for (i = 0; i < nr; i++) {
			if ((allow_bare_pos && is_bare && nr_plain == 0) ||
			    !ov_has_pass_obj_size(cands[i]))
				info(cands[i]->pos, "candidate function");
		}
	}
	free(cands);
	return FN_RESOLVE_ERROR;
}

bool check_unresolved_fn_expr(struct expression *e, bool allow_bare_pos)
{
	return resolve_unresolved_fn_expr(e, allow_bare_pos) != FN_RESOLVE_ERROR;
}

static bool check_unresolved_fn_addr(struct expression *e)
{
	return resolve_unresolved_fn_expr(e, false) == FN_RESOLVE_UPDATED;
}

static enum fn_resolve_status resolve_overload_for_target(struct symbol *target_ptr,
							  struct expression **rp)
{
	struct expression *e = rp ? *rp : NULL;
	struct symbol *target_fn;
	struct symbol **cands = NULL;
	unsigned int nr, i, nr_plain = 0, nr_pos = 0;
	struct symbol *match = NULL;
	bool matched_pos = false;

	if (!e || !target_ptr || target_ptr->type != SYM_PTR || target_ptr->ctype.as)
		return FN_RESOLVE_NONE;
	target_fn = examine_pointer_target(target_ptr);
	target_fn = ov_unwrap_type(target_fn, NULL, NULL);
	if (!target_fn || target_fn->type != SYM_FN)
		return FN_RESOLVE_NONE;

	e = unwrap_fn_addr_expr(e);
	if (!e || e->ov_resolved)
		return FN_RESOLVE_NONE;
	if (!sym_has_overloads(e->symbol)) {
		if (ov_has_pass_obj_size(e->symbol)) {
			sparse_error(e->pos,
				     "cannot take address of function '%s' with pass_object_size attribute",
				     show_ident(e->symbol->ident));
			return FN_RESOLVE_ERROR;
		}
		return FN_RESOLVE_NONE;
	}

	nr = collect_overload_candidates(e->symbol, &cands);
	for (i = 0; i < nr; i++) {
		struct symbol *cfn = ov_unwrap_type(cands[i], NULL, NULL);
		bool is_pos = ov_has_pass_obj_size(cands[i]);
		if (is_pos)
			nr_pos++;
		else
			nr_plain++;
		if (cfn && cfn->type == SYM_FN &&
		    ov_fn_types_same(cfn, target_fn, is_pos)) {
			if (is_pos) {
				matched_pos = true;
				continue;
			}
			if (match) {
				match = NULL;
				break;
			}
			match = cands[i];
		}
	}
	free(cands);
	if (!match) {
		if (matched_pos || (nr_plain == 0 && nr_pos > 0)) {
			sparse_error(e->pos,
				     "cannot take address of function '%s' with pass_object_size attribute",
				     show_ident(e->symbol->ident));
			return FN_RESOLVE_ERROR;
		}
		return FN_RESOLVE_NONE;
	}
	rewrite_fn_addr_symbol(e, match);
	e->ov_resolved = 1;
	return FN_RESOLVE_UPDATED;
}

static bool ov_cand_is_better(const struct ov_ics *a, const struct ov_ics *b,
			      unsigned int nargs)
{
	bool any_better = false;
	unsigned int i;

	for (i = 0; i < nargs; i++) {
		enum ov_ics_ord c = ov_ics_cmp(a[i], b[i]);
		if (c == OV_ORD_WORSE)
			return false;
		if (c == OV_ORD_BETTER)
			any_better = true;
	}
	return any_better;
}

static bool ov_cand_is_better_full(const struct ov_ics *a, struct symbol *ca,
				   const struct ov_ics *b, struct symbol *cb,
				   unsigned int nargs)
{
	unsigned int i;

	if (ov_cand_is_better(a, b, nargs))
		return true;
	if (ov_cand_is_better(b, a, nargs))
		return false;
	for (i = 0; i < nargs; i++) {
		if (ov_ics_cmp(a[i], b[i]) != OV_ORD_EQUAL)
			return false;
	}
	/* Indistinguishable ICS on every arg: Clang prefers pass_object_size / pass_dynamic_object_size overloads */
	return ov_has_pass_obj_size(ca) && !ov_has_pass_obj_size(cb);
}

static bool ov_forced_arg_viable(struct symbol *decayed_arg, struct symbol *param)
{
	struct symbol *p = ov_unwrap_type(param, NULL, NULL);

	if (!decayed_arg || !p)
		return false;
	if (p->type == SYM_PTR && decayed_arg->type == SYM_PTR)
		return true;
	if ((p->type == SYM_RESTRICT || ov_is_int_type(p)) &&
	    (decayed_arg->type == SYM_RESTRICT || decayed_arg->type == SYM_FOULED ||
	     ov_is_int_type(decayed_arg)))
		return true;
	return false;
}

static struct symbol *resolve_overload_call(struct expression *expr,
					    struct symbol *sym,
					    struct expression_list *arglist,
					    bool exclude_pos,
					    bool *args_evaluated)
{
	struct symbol **cands = NULL;
	unsigned int orig_nr_cands = collect_overload_candidates(sym, &cands);
	unsigned int nr_cands = orig_nr_cands;
	unsigned int nargs = expression_list_size(arglist);
	struct expression **arg_exprs = NULL;
	struct symbol **arg_types = NULL;
	struct symbol **arg_decayed = NULL;
	int *arg_null = NULL;
	struct ov_ics *ics_table = NULL;
	bool *viable = NULL;
	struct expression *arg;
	unsigned int i, j, idx = 0, nr_viable = 0;
	int best_idx = -1;
	struct symbol *result = NULL;

	if (exclude_pos) {
		unsigned int nr_plain = 0;
		for (i = 0; i < nr_cands; i++) {
			if (!ov_has_pass_obj_size(cands[i]))
				cands[nr_plain++] = cands[i];
		}
		if (nr_plain == 0 && nr_cands > 0) {
			sparse_error(expr->fn->pos,
				     "cannot take address of function '%s' with pass_object_size attribute",
				     show_ident(sym->ident));
			expr->ctype = &bad_ctype;
			free(cands);
			return NULL;
		}
		nr_cands = nr_plain;
	}

	if (orig_nr_cands <= 1) {
		result = nr_cands ? cands[0] : sym;
		free(cands);
		return result;
	}

	if (nargs) {
		arg_exprs = calloc(nargs, sizeof(*arg_exprs));
		arg_types = calloc(nargs, sizeof(*arg_types));
		arg_decayed = calloc(nargs, sizeof(*arg_decayed));
		arg_null = calloc(nargs, sizeof(*arg_null));
		if (!arg_exprs || !arg_types || !arg_decayed || !arg_null)
			die("out of memory");
	}

	FOR_EACH_PTR(arglist, arg) {
		struct symbol *at = evaluate_expression(arg);
		if (!at)
			goto out;
		arg_exprs[idx] = arg;
		arg_types[idx] = at;
		arg_decayed[idx] = ov_decay_arg_type(at);
		arg_null[idx] = is_null_pointer_constant(arg);
		idx++;
	} END_FOR_EACH_PTR(arg);
	*args_evaluated = true;

	viable = calloc(nr_cands, sizeof(*viable));
	if (nargs)
		ics_table = calloc((size_t)nr_cands * nargs, sizeof(*ics_table));
	if (!viable || (nargs && !ics_table))
		die("out of memory");

	for (i = 0; i < nr_cands; i++) {
		struct symbol *fn = ov_unwrap_type(cands[i], NULL, NULL);
		struct symbol *param;
		unsigned int fnargs;
		bool ok = true;

		if (!fn || fn->type != SYM_FN)
			continue;
		examine_fn_arguments(fn);
		fnargs = symbol_list_size(fn->arguments);
		if (nargs < fnargs || (nargs > fnargs && !fn->variadic))
			continue;

		j = 0;
		PREPARE_PTR_LIST(fn->arguments, param);
		for (; j < nargs; j++) {
			struct ov_ics r;
			if (j < fnargs) {
				r = rank_overload_arg(arg_exprs[j], arg_types[j],
						      arg_decayed[j],
						      arg_null[j], param);
				if (r.rank == OV_ICS_INVALID && param->forced_arg &&
				    ov_forced_arg_viable(arg_decayed[j], param))
					r = (struct ov_ics){ OV_ICS_INCOMPAT_PTR, 1, 0 };
				NEXT_PTR_LIST(param);
			} else {
				r = (struct ov_ics){ OV_ICS_ELLIPSIS, 0, 0 };
			}
			if (r.rank == OV_ICS_INVALID) {
				ok = false;
				break;
			}
			ics_table[(size_t)i * nargs + j] = r;
		}
		FINISH_PTR_LIST(param);

		if (ok) {
			viable[i] = true;
			nr_viable++;
		}
	}

	if (nr_viable == 0) {
		expression_error(expr, "no matching function for call to '%s'",
				 show_ident(sym->ident));
		for (i = 0; i < nr_cands; i++)
			info(cands[i]->pos, "candidate function");
		goto out;
	}

	if (nr_viable == 1) {
		for (i = 0; i < nr_cands; i++) {
			if (viable[i]) {
				best_idx = (int)i;
				break;
			}
		}
	} else {
		/* First pass: find a candidate not beaten by any later candidate */
		for (i = 0; i < nr_cands; i++) {
			if (!viable[i])
				continue;
			if (best_idx < 0 ||
			    ov_cand_is_better_full(ics_table ? &ics_table[(size_t)i * nargs] : NULL,
						   cands[i],
						   ics_table ? &ics_table[(size_t)best_idx * nargs] : NULL,
						   cands[best_idx],
						   nargs))
				best_idx = (int)i;
		}
		/* Second pass: verify best_idx strictly beats every other viable candidate */
		for (i = 0; i < nr_cands; i++) {
			if (!viable[i] || (int)i == best_idx)
				continue;
			if (!ov_cand_is_better_full(ics_table ? &ics_table[(size_t)best_idx * nargs] : NULL,
						    cands[best_idx],
						    ics_table ? &ics_table[(size_t)i * nargs] : NULL,
						    cands[i],
						    nargs)) {
				best_idx = -1;
				break;
			}
		}
		if (best_idx < 0) {
			expression_error(expr, "call to '%s' is ambiguous",
					 show_ident(sym->ident));
			for (i = 0; i < nr_cands; i++) {
				if (viable[i])
					info(cands[i]->pos, "candidate function");
			}
			goto out;
		}
	}

	result = cands[best_idx];

out:
	free(viable);
	free(ics_table);
	free(arg_null);
	free(arg_decayed);
	free(arg_types);
	free(arg_exprs);
	free(cands);
	return result;
}

static struct symbol *evaluate_call(struct expression *expr)
{
	int args, fnargs;
	struct symbol *ctype, *sym;
	struct expression *fn = expr->fn;
	struct expression_list *arglist = expr->args;
	bool had_addrof = false;
	struct expression *ov_sym_expr = find_overload_fn_expr(fn, &had_addrof);
	bool args_evaluated = false;

	if (ov_sym_expr) {
		if (!sym_has_overloads(ov_sym_expr->symbol)) {
			sparse_error(ov_sym_expr->pos,
				     "cannot take address of function '%s' with pass_object_size attribute",
				     show_ident(ov_sym_expr->symbol->ident));
			expr->ctype = &bad_ctype;
			return NULL;
		}
		struct symbol *best = resolve_overload_call(expr, ov_sym_expr->symbol,
							    arglist, had_addrof,
							    &args_evaluated);
		if (!best) {
			expr->ctype = &bad_ctype;
			return NULL;
		}
		ov_sym_expr->symbol = best;
	}

	if (!evaluate_expression(fn))
		return NULL;
	if (!ov_sym_expr) {
		struct expression *e = fn;
		struct symbol *ov_sym = NULL;
		bool post_addrof = false;

		while (e && e->type == EXPR_PREOP && e->op == '(')
			e = e->unop;
		if (e && !e->ov_resolved && e->type == EXPR_PREOP && e->op == '*' &&
		    e->ts_is_lval_deref && e->unop &&
		    e->unop->type == EXPR_SYMBOL && e->unop->symbol &&
		    is_fn_sym(e->unop->symbol)) {
			ov_sym = e->unop->symbol;
		} else if (e && !e->ov_resolved && e->type == EXPR_SYMBOL && e->symbol &&
			   (e->ts_is_addrof || e->ts_is_fn_decay) &&
			   is_fn_sym(e->symbol)) {
			ov_sym = e->symbol;
			post_addrof = true;
		}
		if (ov_sym && (sym_has_overloads(ov_sym) ||
			       (post_addrof && ov_has_pass_obj_size(ov_sym)))) {
			if (!sym_has_overloads(ov_sym)) {
				sparse_error(e->pos,
					     "cannot take address of function '%s' with pass_object_size attribute",
					     show_ident(ov_sym->ident));
				expr->ctype = &bad_ctype;
				return NULL;
			}
			struct symbol *best = resolve_overload_call(expr, ov_sym,
								    arglist, post_addrof,
								    &args_evaluated);
			if (!best) {
				expr->ctype = &bad_ctype;
				return NULL;
			}
			if (e->type == EXPR_PREOP) {
				examine_symbol_type(best);
				e->unop->symbol = best;
				e->unop->ctype = create_pointer(e->unop, best, 1);
				e->ctype = best;
			} else {
				rewrite_fn_addr_symbol(e, best);
			}
			for (struct expression *w = fn; w != e; w = w->unop)
				w->ctype = e->ctype;
		}
	}
	sym = ctype = fn->ctype;
	if (ctype->type == SYM_NODE)
		ctype = ctype->ctype.base_type;
	if (ctype->type == SYM_PTR)
		ctype = get_base_type(ctype);

	if (ctype->type != SYM_FN) {
		struct expression *arg;

		if (fn->ctype == &bad_ctype)
			return NULL;

		expression_error(expr, "not a function %s",
			     show_ident(sym->ident));
		/* do typechecking in arguments */
		if (!args_evaluated) {
			FOR_EACH_PTR (arglist, arg) {
				evaluate_expression(arg);
			} END_FOR_EACH_PTR(arg);
		}
		return NULL;
	}

	examine_fn_arguments(ctype);
        if (sym->type == SYM_NODE && fn->type == EXPR_PREOP &&
	    sym->op && sym->op->args) {
		if (!sym->op->args(expr))
			return NULL;
	} else {
		if (!evaluate_arguments_inner(ctype->arguments, arglist, args_evaluated))
			return NULL;
		args = expression_list_size(expr->args);
		fnargs = symbol_list_size(ctype->arguments);
		if (args < fnargs) {
			expression_error(expr,
				     "not enough arguments for function %s",
				     show_ident(sym->ident));
			return NULL;
		}
		if (args > fnargs && !ctype->variadic)
			expression_error(expr,
				     "too many arguments for function %s",
				     show_ident(sym->ident));
	}
	expr->ctype = ctype->ctype.base_type;
	if (ctype->ctype.ts_cap && expr->ctype && expr->ctype != &void_ctype) {
		struct symbol *node = alloc_symbol(expr->pos, SYM_NODE);
		node->ctype.base_type = expr->ctype;
		node->ctype.ts_cap = ctype->ctype.ts_cap;
		examine_symbol_type(node);
		expr->ctype = node;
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
		examine_symbol_type(ctype);
		class = classify_type(ctype, &ctype);
		if (class != TYPE_COMPOUND) {
			expression_error(expr, "expected structure or union");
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
		examine_symbol_type(ctype);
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
		copy->ts_tu_local = expr->ts_tu_local;
		expr_copy_from(copy, expr);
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

static struct symbol *evaluate_generic_selection(struct expression *expr)
{
	struct type_expression *map;
	struct expression *res;
	struct symbol source;
	struct symbol *ctrl;

	if (!evaluate_expression(expr->control)) {
		expr->ctype = &bad_ctype;
		return NULL;
	}
	if (!(ctrl = degenerate(expr->control))) {
		expr->ctype = &bad_ctype;
		return NULL;
	}
	{
		enum fn_resolve_status st = resolve_unresolved_fn_expr(expr->control, false);
		if (st == FN_RESOLVE_ERROR) {
			expr->ctype = &bad_ctype;
			return NULL;
		}
		if (st == FN_RESOLVE_UPDATED)
			ctrl = expr->control->ctype;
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

		if (!evaluate_symbol(stype))
			continue;

		base = stype->ctype.base_type;
		if (base && base->type == SYM_ARRAY) {
			bool is_vla = false;
			struct symbol *arr = base;
			while (arr && arr->type == SYM_ARRAY) {
				if (arr->array_size) {
					get_expression_value_silent(arr->array_size);
					if (arr->array_size->type != EXPR_VALUE) {
						is_vla = true;
						break;
					}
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
	expr_copy_from(expr, res);
	return evaluate_expression(expr);
}

struct symbol *evaluate_expression(struct expression *expr)
{
	if (!expr)
		return NULL;
	if (expr->ctype)
		return expr->ctype;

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
		evaluate_symbol(expr->symbol);
		/* .. but the type of the _expression_ is a "type" */
		expr->ctype = &type_ctype;
		return &type_ctype;

	case EXPR_OFFSETOF:
		return evaluate_offsetof(expr);

	case EXPR_GENERIC:
		return evaluate_generic_selection(expr);

	case EXPR_HAS_ATTRIBUTE:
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
		if (expr->has_attr_sym)
			examine_symbol_type(expr->has_attr_sym);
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
		const char *typediff;

		if (same_tu_only && in_earlier_translation_unit(next))
			continue;
		evaluate_symbol(next);
		if (initialized && next->initializer) {
			sparse_error(sym->pos, "symbol '%s' has multiple initializers (originally initialized at %s:%d)",
				show_ident(sym->ident),
				stream_name(next->pos.stream), next->pos.line);
			/* Only warn once */
			initialized = 0;
		}
		/* A declaration at block scope is not a prior declaration. */
		if (next->namespace != NS_BLOCK_EXTERN)
			declared++;
		/*
		 * Function attributes like pure, const and noreturn may be
		 * added by any declaration of a function. Since a declaration
		 * inherits these attributes from earlier declarations, only a
		 * later declaration can have more of them. Do not report that.
		 */
		typediff = type_difference(&sym->ctype, &next->ctype,
					   MOD_FUN_ATTR, MOD_FUN_ATTR);
		if (typediff) {
			sparse_error(sym->pos, "symbol '%s' redeclared with different type (%s):",
				show_ident(sym->ident), typediff);
			info(sym->pos, "   %s", show_typename(sym));
			info(next->pos, "note: previously declared as:");
			info(next->pos, "   %s", show_typename(next));
			return;
		}
	}
	/* Only definitions must have been declared before. */
	if (!declared && !same_tu_only) {
		unsigned long mod = sym->ctype.modifiers;
		if (mod & (MOD_STATIC | MOD_REGISTER | MOD_EXT_VISIBLE))
			return;
		if (sym->explicit_extern &&
		    sym->ctype.base_type && sym->ctype.base_type->type == SYM_FN &&
		    (mod & (MOD_GNU_INLINE | MOD_INLINE)) == (MOD_GNU_INLINE | MOD_INLINE))
			return;
		if (!(mod & MOD_TOPLEVEL))
			return;
		if (sym->ident == &main_ident)
			return;
		{
			enum diag_action act = diag_resolve(sym->pos, DIAG_DECL, Wdecl);
			if (act != DIAG_IGNORED)
				diag_emit(sym->pos, act, "symbol '%s' was not declared. Should it be static?", show_ident(sym->ident));
		}
	}
}

void check_duplicates(struct symbol *sym)
{
	__check_duplicates(sym, false);
}

static void evaluate_cleanup(struct symbol *sym)
{
	struct expression *var_expr, *addr_expr, *fn_expr, *call;

	if (!sym->cleanup || sym->cleanup->type != EXPR_SYMBOL)
		return;

	if (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC | MOD_EXTERN)) {
		sparse_error(sym->pos, "cleanup attribute may only be applied to local variables");
		sym->cleanup = NULL;
		return;
	}

	if (sym->cleanup->symbol && sym_has_overloads(sym->cleanup->symbol)) {
		struct symbol **cands = NULL;
		unsigned int nr = collect_overload_candidates(sym->cleanup->symbol, &cands);
		free(cands);
		if (nr > 1) {
			sparse_error(sym->cleanup->pos,
				     "'cleanup' argument '%s' is not a single function",
				     show_ident(sym->cleanup->symbol->ident));
			sym->cleanup = NULL;
			return;
		}
	}

	var_expr = alloc_expression(sym->pos, EXPR_SYMBOL);
	var_expr->symbol = sym;
	var_expr->symbol_name = sym->ident;
	evaluate_expression(var_expr);

	addr_expr = alloc_expression(sym->pos, EXPR_PREOP);
	addr_expr->op = '&';
	addr_expr->unop = var_expr;
	evaluate_expression(addr_expr);

	fn_expr = alloc_expression(sym->cleanup->pos, EXPR_SYMBOL);
	fn_expr->symbol = sym->cleanup->symbol;
	fn_expr->symbol_name = sym->cleanup->symbol_name;

	call = alloc_expression(sym->pos, EXPR_CALL);
	call->fn = fn_expr;
	add_expression(&call->args, addr_expr);
	evaluate_call(call);

	sym->cleanup = call;
}

static bool check_constexpr_vm_type(struct symbol *type)
{
	while (type) {
		examine_symbol_type(type);
		switch (type->type) {
		case SYM_NODE:
		case SYM_PTR:
			type = type->ctype.base_type;
			continue;
		case SYM_ARRAY:
			if (type->array_size &&
			    type->array_size->type != EXPR_VALUE)
				return true;
			type = type->ctype.base_type;
			continue;
		default:
			return false;
		}
	}
	return false;
}

static bool has_invalid_constexpr_qualifiers(struct symbol *type)
{
	while (type) {
		if (type->ctype.modifiers &
		    (MOD_VOLATILE | MOD_ATOMIC | MOD_RESTRICT))
			return true;
		switch (type->type) {
		case SYM_NODE:
		case SYM_ARRAY:
			type = type->ctype.base_type;
			continue;
		case SYM_STRUCT:
		case SYM_UNION: {
			struct symbol *m;
			FOR_EACH_PTR(type->symbol_list, m) {
				if (has_invalid_constexpr_qualifiers(m))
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

struct symbol *evaluate_symbol(struct symbol *sym)
{
	struct symbol *base_type;

	if (!sym)
		return sym;
	if (sym->evaluated)
		return sym;
	sym->evaluated = 1;

	sym = examine_symbol_type(sym);
	base_type = get_base_type(sym);
	if (!base_type)
		return NULL;

	if ((sym->ctype.modifiers & MOD_CONSTEXPR) &&
	    base_type->type != SYM_FN && !(sym->ctype.modifiers & MOD_USERTYPE)) {
		if (check_constexpr_vm_type(sym))
			sparse_error(
				sym->pos,
				"constexpr variable '%s' cannot have variably modified type",
				show_ident(sym->ident));
		if (has_invalid_constexpr_qualifiers(sym))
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
		sym->expanding = saved_expanding;
		sym->init_expanded = 0;
		if (mark_underspec)
			sym->underspecified = 0;
	}

	if (sym->cleanup)
		evaluate_cleanup(sym);

	/* And finally, evaluate the body of the symbol too */
	if (base_type->type == SYM_FN) {
		struct symbol *curr = current_fn;

		if (sym->definition && sym->definition != sym) {
			if (in_earlier_translation_unit(sym->definition))
				return base_type;
			return evaluate_symbol(sym->definition);
		}

		current_fn = sym;

		examine_fn_arguments(base_type);
		if (!base_type->stmt && base_type->inline_stmt && sym->definition)
			uninline(sym);
		if (base_type->stmt)
			evaluate_statement(base_type->stmt);

		current_fn = curr;
	}

	return base_type;
}

static struct symbol_list *deferred_duplicate_checks;

/*
 * Check @sym against earlier declarations of the same symbol once parsing
 * has finished. Used for declarations that are not added to the symbol
 * list of the translation unit, e.g. 'extern int x;'.
 */
void defer_check_duplicates(struct symbol *sym)
{
	add_symbol(&deferred_duplicate_checks, sym);
}

void clear_deferred_duplicate_checks(void)
{
	free_ptr_list(&deferred_duplicate_checks);
}

/*
 * Called after the symbol list of a translation unit has been evaluated
 * such that the evaluation order of definitions does not change.
 */
void run_deferred_duplicate_checks(void)
{
	struct symbol_list *list = deferred_duplicate_checks;
	int saved_has_error = has_error;
	struct symbol *sym;

	deferred_duplicate_checks = NULL;
	FOR_EACH_PTR(list, sym) {
		has_error &= ~ERROR_CURR_PHASE;
		evaluate_symbol(sym);
		/*
		 * Symbols with external linkage are shared between the
		 * translation units that are processed by a single sparse
		 * invocation while types like bitwise types are not. Hence,
		 * only compare with the declarations from the current
		 * translation unit and from the preamble.
		 */
		__check_duplicates(sym, true);
	} END_FOR_EACH_PTR(sym);
	free_ptr_list(&list);
	/*
	 * Whether or not warnings are reported while expanding and
	 * linearizing must not depend on the deferred checks.
	 */
	has_error = saved_has_error;
}

void evaluate_symbol_list(struct symbol_list *list)
{
	struct symbol *sym;

	FOR_EACH_PTR(list, sym) {
		has_error &= ~ERROR_CURR_PHASE;
		evaluate_symbol(sym);
		check_duplicates(sym);
	} END_FOR_EACH_PTR(sym);
}

static struct symbol *evaluate_return_expression(struct statement *stmt)
{
	struct expression *expr = stmt->expression;
	struct symbol *fntype, *rettype;

	evaluate_expression(expr);
	fntype = current_fn->ctype.base_type;
	rettype = fntype->ctype.base_type;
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

static void evaluate_if_statement(struct statement *stmt)
{
	if (!stmt->if_conditional)
		return;

	evaluate_conditional(stmt->if_conditional, 0);
	evaluate_statement(stmt->if_true);
	evaluate_statement(stmt->if_false);
}

static void evaluate_iterator(struct statement *stmt)
{
	evaluate_symbol_list(stmt->iterator_syms);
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
		check_unresolved_fn_addr(op->expr);
	} else {
		evaluate_expression(op->expr);
		degenerate(op->expr);
		check_unresolved_fn_addr(op->expr);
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
			    struct expression **enumcase)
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

	if (!restricted_binop_type(SPECIAL_EQUAL, case_expr, switch_expr,
				   cclass, sclass, case_type, switch_type)) {
		unrestrict(case_expr, cclass, &case_type);
		unrestrict(switch_expr, sclass, &switch_type);
	}
	return;

Bad:
	expression_error(case_expr, "incompatible types for 'case' statement");
}

static void evaluate_switch_statement(struct statement *stmt)
{
	struct symbol *sym;
	struct expression *enumcase = NULL;
	struct expression **enumcase_holder = &enumcase;
	struct expression *sel = stmt->switch_expression;

	evaluate_expression(sel);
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
		check_case_type(sel, case_stmt->case_expression, enumcase_holder);
		check_case_type(sel, case_stmt->case_to, enumcase_holder);
	} END_FOR_EACH_PTR(sym);
}

static void evaluate_goto_statement(struct statement *stmt)
{
	struct symbol *label = stmt->goto_label;

	if (!label) {
		// no label associated, may be a computed goto
		if (evaluate_expression(stmt->goto_expression)) {
			degenerate(stmt->goto_expression);
			check_unresolved_fn_addr(stmt->goto_expression);
		}
		return;
	}

	check_label_declaration(stmt->pos, label);
}

struct symbol *evaluate_statement(struct statement *stmt)
{
	if (!stmt)
		return NULL;

	switch (stmt->type) {
	case STMT_DECLARATION: {
		struct symbol *s;
		FOR_EACH_PTR(stmt->declaration, s) {
			evaluate_symbol(s);
		} END_FOR_EACH_PTR(s);
		if (ts_analysis_enabled()) {
			FOR_EACH_PTR(stmt->typedefs, s) {
				examine_symbol_type(s);
			} END_FOR_EACH_PTR(s);
		}
		return NULL;
	}

	case STMT_RETURN:
		return evaluate_return_expression(stmt);

	case STMT_EXPRESSION: {
		struct symbol *ctype;
		enum fn_resolve_status st;
		if (!evaluate_expression(stmt->expression))
			return NULL;
		if (stmt->expression->ctype == &null_ctype)
			stmt->expression = cast_to(stmt->expression, &ptr_ctype);
		ctype = degenerate(stmt->expression);
		st = resolve_unresolved_fn_expr(stmt->expression, false);
		if (st == FN_RESOLVE_ERROR) {
			stmt->expression->ctype = &bad_ctype;
			return &bad_ctype;
		}
		if (st == FN_RESOLVE_UPDATED)
			ctype = stmt->expression->ctype;
		return unqualify_type(ctype);
	}

	case STMT_COMPOUND: {
		struct statement *s;
		struct symbol *type = NULL;

		/* Evaluate the return symbol in the compound statement */
		evaluate_symbol(stmt->ret);

		/*
		 * Then, evaluate each statement, making the type of the
		 * compound statement be the type of the last statement
		 */
		type = evaluate_statement(stmt->args);
		FOR_EACH_PTR(stmt->stmts, s) {
			type = evaluate_statement(s);
		} END_FOR_EACH_PTR(s);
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
