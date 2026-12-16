/*
 * sparse/expand.c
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
 * expand constant expressions.
 */
#include <stdlib.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>

#include "lib.h"
#include "allocate.h"
#include "bits.h"
#include "ieee754.h"
#include "parse.h"
#include "token.h"
#include "symbol.h"
#include "target.h"
#include "expression.h"
#include "evaluate.h"
#include "expand.h"
#include "simplify.h"
#include "utils.h"


static int expand_expression(struct expression *);
static int expand_statement(struct statement *);

// If set, don't issue a warning on divide-by-0, invalid shift, ...
// and don't mark the expression as erroneous but leave it as-is.
// This allows testing some characteristics of the expression
// without creating any side-effects (e.g.: is_zero_constant()).
static int conservative;
static int conservative_const_only;
static bool conservative_const_blocked;
static unsigned int no_inline_const_collapse;
static int silent_override;
static int fold_wide_neg_cast;
static int saw_wide_neg_cast;

static int expand_symbol_initializer(struct symbol *sym)
{
	unsigned int want = conservative ? 1 : 2;
	bool suppress_shared = suppress_warnings > 0 &&
		(sym->ctype.modifiers & (MOD_STATIC | MOD_TLS));

	if (!sym->initializer)
		return 0;
	if (sym->expanding)
		return UNSAFE;
	if (sym->init_expanded < want) {
		const int saved_fold = fold_wide_neg_cast;
		const int saved_saw = saw_wide_neg_cast;
		struct expression *init = sym->initializer;
		int cost;

		if (suppress_shared) {
			struct expression *cloned =
				clone_probe_expr_readonly(init);

			if (!cloned)
				return UNSAFE;
			init = cloned;
		}
		fold_wide_neg_cast = 0;
		saw_wide_neg_cast = 0;
		sym->expanding = 1;
		cost = expand_expression(init);
		sym->expanding = 0;
		if (!suppress_shared) {
			if (saw_wide_neg_cast)
				sym->init_has_wide_cast = 1;
			if (sym->init_expanded < want) {
				sym->init_expanded = want;
				sym->init_cost = cost;
			}
		}
		saw_wide_neg_cast = saved_saw | saw_wide_neg_cast;
		fold_wide_neg_cast = saved_fold;
		if (suppress_shared)
			return cost;
	}
	return sym->init_cost;
}

static int expand_symbol_expression(struct expression *expr)
{
	struct symbol *sym = expr->symbol;

	if (sym == &zero_int) {
		if (Wundef)
			warning(expr->pos, "undefined preprocessor identifier '%s'", show_ident(expr->symbol_name));
		expr_set_value(expr, 0);
		return 0;
	}

	// expand compound literals (C99 & C11 6.5.2.5)
	// FIXME: is this the correct way to identify them?
	//	All compound literals are anonymous but is
	//	the reverse true?
	if (sym->initializer && !expr->symbol_name) {
		if (conservative_const_only == 1 && sym->init_expanded < 2)
			return SIDE_EFFECTS;
		if (conservative_const_only == 3 && sym->init_expanded < 2) {
			struct expression *init;
			int cost;

			if (sym->expanding)
				return SIDE_EFFECTS;
			init = clone_probe_expr_readonly(sym->initializer);
			if (!init)
				return SIDE_EFFECTS;
			sym->expanding = 1;
			cost = expand_expression(init);
			sym->expanding = 0;
			return cost;
		}
		return expand_symbol_initializer(sym);
	}

	/* The cost of a symbol expression is lower for on-stack symbols */
	return (sym->ctype.modifiers & (MOD_STATIC | MOD_EXTERN)) ? 2 : 1;
}

static inline int clamp_mask_bits(int bits)
{
	if (bits <= 0)
		return 0;
	if (bits > 64)
		return 64;
	return bits;
}

static bool expr_is_neg_int(const struct expression *e)
{
	int w = effective_int_width(e->ctype);

	if (!e->ctype || !is_signed_type(e->ctype))
		return false;
	if (w > 64)
		return e->value_neg;
	return w > 0 && (e->value & sign_bit(w)) != 0;
}

#ifdef __SIZEOF_INT128__
static unsigned __int128 get_uint128(const struct expression *e)
{
	int w = effective_int_width(e->ctype);

	if (w <= 0)
		return 0;
	if (w > 64) {
		if (e->value_neg && !e->value_hi)
			return (unsigned __int128)(__int128)(long long)e->value;
		return ((unsigned __int128)e->value_hi << 64) | e->value;
	}
	if (!is_signed_type(e->ctype))
		return (unsigned __int128)(unsigned long long)zero_extend(e->value, w);
	return (unsigned __int128)(__int128)bits_extend(e->value, w, 1);
}

static void normalize_int128(struct symbol *ctype, unsigned __int128 uval,
			     unsigned long long *lo, unsigned long long *hi,
			     int *neg)
{
	int w = effective_int_width(ctype);
	int is_signed = is_signed_type(ctype);
	unsigned __int128 mask = w >= 128 ? ~(unsigned __int128)0 :
					    (((unsigned __int128)1 << w) - 1);

	uval &= mask;
	if (is_signed && (uval & ((unsigned __int128)1 << (w - 1)))) {
		uval |= ~mask;
		*neg = 1;
	} else {
		*neg = 0;
	}
	*lo = (unsigned long long)uval;
	*hi = (unsigned long long)(uval >> 64);
}

static void set_int128_value(struct expression *expr, struct symbol *ctype,
			   unsigned __int128 uval)
{
	unsigned long long lo, hi;
	int neg;

	normalize_int128(ctype, uval, &lo, &hi, &neg);
	expr->value = lo;
	expr->value_hi = hi;
	expr->value_neg = neg;
}

static bool store_int128(struct expression *expr, struct symbol *ctype,
			 unsigned __int128 uval)
{
	unsigned long long lo, hi;
	int neg;

	normalize_int128(ctype, uval, &lo, &hi, &neg);
	if (!fold_wide_neg_cast && !is_bitint_type(ctype) &&
	    (hi != (neg ? ~0ULL : 0ULL) || (neg && !(lo & (1ULL << 63))))) {
		saw_wide_neg_cast = 1;
		return false;
	}
	expr->value = lo;
	expr->value_hi = hi;
	expr->value_neg = neg;
	return true;
}
#endif

static long long get_longlong(struct expression *expr)
{
	int w = effective_int_width(expr->ctype);
	int is_signed = is_signed_type(expr->ctype);

	if (w <= 0 || w > 64)
		return (long long)expr->value;
	return bits_extend(expr->value, w, is_signed);
}

static bool is_unfouling_cast(struct symbol *oldtype, struct symbol *newtype)
{
	while (oldtype && oldtype->type == SYM_NODE)
		oldtype = oldtype->ctype.base_type;
	while (newtype && newtype->type == SYM_NODE)
		newtype = newtype->ctype.base_type;
	return oldtype && oldtype->type == SYM_FOULED &&
	       oldtype->ctype.base_type == newtype;
}

static void check_cast_truncate(const struct expression *old,
				struct symbol *newtype, int old_size,
				int new_size, unsigned long long new_hi,
				unsigned long long new_lo, long long old_val)
{
	unsigned long long old_hi, old_lo, old_mhi, old_mlo;
	unsigned long long new_mhi, new_mlo, drop_hi, drop_lo;
	unsigned long long dropped_hi, dropped_lo;
	bool old_sign, new_sign;

	if (!Wcast_truncate || conservative || old_size <= 0 || new_size <= 0 ||
	    old_size > 128 || new_size > 128)
		return;
	if (old->type != EXPR_VALUE) {
		old_hi = 0;
		old_lo = (unsigned long long)old_val;
		old_size = 64;
	} else if (old_size > 64) {
		old_lo = old->value;
		old_hi = (old->value_neg && !old->value_hi) ?
			 ~0ULL : old->value_hi;
		if (old_size < 128)
			old_hi &= bits_mask(old_size - 64);
	} else {
		old_hi = 0;
		old_lo = (unsigned long long)old_val & bits_mask(old_size);
	}
	if (old_size <= new_size)
		return;
	old_mhi = bits_mask_hi(old_size);
	old_mlo = bits_mask_lo(old_size);
	new_mhi = bits_mask_hi(new_size);
	new_mlo = bits_mask_lo(new_size);
	new_hi &= new_mhi;
	drop_hi = old_mhi & ~new_mhi;
	drop_lo = old_mlo & ~new_mlo;
	dropped_hi = old_hi & drop_hi;
	dropped_lo = old_lo & drop_lo;
	if (!dropped_hi && !dropped_lo)
		return;
	old_sign = old_size > 64 ?
		   (old_hi & sign_bit_hi(old_size)) != 0 :
		   (old_lo & sign_bit(old_size)) != 0;
	new_sign = new_size > 64 ?
		   (new_hi & sign_bit_hi(new_size)) != 0 :
		   (new_lo & sign_bit(new_size)) != 0;
	if (old_sign && dropped_hi == drop_hi && dropped_lo == drop_lo &&
	    (new_sign || is_unfouling_cast(old->ctype, newtype)))
		return;
	if (old_hi && new_hi)
		warning(old->pos,
			"cast truncates bits from constant value (%llx%016llx becomes %llx%016llx)",
			old_hi, old_lo, new_hi, new_lo);
	else if (old_hi)
		warning(old->pos,
			"cast truncates bits from constant value (%llx%016llx becomes %llx)",
			old_hi, old_lo, new_lo);
	else
		warning(old->pos,
			"cast truncates bits from constant value (%llx becomes %llx)",
			old_lo, new_lo);
}

static inline bool is_bool_value_type(struct symbol *type)
{
	return is_bool_underlying_type(type);
}

void cast_value(struct expression *expr, struct symbol *newtype, struct expression *old)
{
	struct symbol *oldtype = old->ctype;
	int old_size = effective_int_width(oldtype);
	int new_size = effective_int_width(newtype);
	long long value;
	unsigned long long mask;

	if (is_float_type(newtype) || is_float_type(oldtype))
		goto Float;

	if (!is_bool_value_type(newtype) && new_size > 64) {
#ifdef __SIZEOF_INT128__
		struct expression tmp = *expr;
		if (!store_int128(&tmp, newtype, get_uint128(old)))
			return;
		expr->type = EXPR_VALUE;
		expr->taint = old->taint;
		expr->ctype = newtype;
		expr->value = tmp.value;
		expr->value_hi = tmp.value_hi;
		expr->value_neg = tmp.value_neg;
		expr->fvalue_b128 = 0;
		expr->fvalue_dd = 0;
		check_cast_truncate(old, newtype, old_size, new_size,
				    tmp.value_hi, tmp.value, 0);
#endif
		return;
	}

	// For pointers and integers, we can just move the value around
	expr->type = EXPR_VALUE;
	expr->taint = old->taint;
	expr->fvalue_b128 = 0;
	expr->fvalue_dd = 0;
	if (old_size == new_size && old_size > 0 && old_size <= 64 &&
	    !is_bool_value_type(newtype)) {
		expr->value = old->value & bits_mask(new_size);
		expr->value_hi = 0;
		expr->value_neg = 0;
		expr->ctype = newtype;
		return;
	}

	if (is_bool_value_type(newtype)) {
		bool non_zero = old->value != 0 || old->value_hi != 0;
		bool is_one = old->value == 1 && old->value_hi == 0 &&
			      !expr_is_neg_int(old);
		unsigned long long old_hi = 0;
		unsigned long long oval = old->value;

		if (old_size > 64) {
			old_hi = (old->value_neg && !old->value_hi) ?
				 ~0ULL : old->value_hi;
			if (old_size < 128)
				old_hi &= bits_mask(old_size - 64);
		}
		expr->ctype = newtype;
		expr->value = non_zero;
		expr->value_hi = 0;
		expr->value_neg = 0;
		if (!conservative && non_zero && !is_one) {
			if (old_hi)
				warning(old->pos,
					"odd constant _Bool cast (%llx%016llx becomes 1)",
					old_hi, oval);
			else
				warning(old->pos,
					"odd constant _Bool cast (%llx becomes 1)",
					oval);
		}
		return;
	}

	// expand it to the full "long long" value
	value = get_longlong(old);
	expr->ctype = newtype;

Int:
	expr->value_hi = 0;
	expr->value_neg = 0;
	if (new_size <= 0) {
		expr->value = 0;
		return;
	}

	// Truncate it to the new size
	mask = bits_mask(new_size);
	expr->value = value & mask;
	check_cast_truncate(old, newtype, old_size, new_size, 0,
			    expr->value, value);
	return;

Float:
	{
	unsigned taint = old->taint;

	if (!is_float_type(newtype)) {
		long double fval = old->fvalue;

		if (is_bool_value_type(newtype)) {
			expr_set_value(expr, !fvalue_is_zero(old));
			expr->taint = taint;
			expr->ctype = newtype;
			return;
		}
		if (new_size <= 0 || new_size > 128)
			return;
		if (new_size > 64) {
#ifdef __SIZEOF_INT128__
			bool uns = !is_signed_type(newtype);
			unsigned __int128 uval;

			if (old->fvalue_b128) {
				unsigned long long rhi, rlo;

				if (!binary128_to_int128(old->fvalue_b128_hi,
							 old->fvalue_b128_lo,
							 new_size, uns,
							 &rhi, &rlo))
					return;
				uval = ((unsigned __int128)rhi << 64) | rlo;
			} else if (old->fvalue_dd) {
				unsigned long long rhi, rlo;

				if (!ibm_dd_to_int128(old->fvalue_b128_hi,
						      old->fvalue_b128_lo,
						      new_size, uns,
						      &rhi, &rlo))
					return;
				uval = ((unsigned __int128)rhi << 64) | rlo;
			} else if (!__builtin_isfinite(fval)) {
				return;
			} else {
				unsigned long long fhi, flo, rhi, rlo;

				encode_binary128(fval, &fhi, &flo);
				if (!binary128_to_int128(fhi, flo, new_size,
							 uns, &rhi, &rlo))
					return;
				uval = ((unsigned __int128)rhi << 64) | rlo;
			}
			expr_set_value(expr, 0);
			set_int128_value(expr, newtype, uval);
			expr->taint = taint;
			expr->ctype = newtype;
#endif
			return;
		}
		if (old->fvalue_b128) {
			bool uns = !is_signed_type(newtype);

			if (!binary128_to_int64(old->fvalue_b128_hi,
						old->fvalue_b128_lo,
						new_size, uns, &value))
				return;
		} else if (old->fvalue_dd) {
			bool uns = !is_signed_type(newtype);

			if (!ibm_dd_to_int64(old->fvalue_b128_hi,
					     old->fvalue_b128_lo,
					     new_size, uns, &value))
				return;
		} else if (!__builtin_isfinite(fval)) {
			return;
		} else if (!is_signed_type(newtype)) {
			unsigned long long uval;
			if (!(fval > -1.0L && fval < 0x1p64L))
				return;
			uval = (fval <= 0.0L) ? 0ULL : (unsigned long long)fval;
			if (new_size < 64 && uval >= (1ULL << new_size))
				return;
			value = (long long)uval;
		} else {
			unsigned long long lim = 1ULL << (new_size - 1);
			unsigned long long umag;
			if (fval >= 0.0L) {
				if (!(fval < 0x1p63L))
					return;
				umag = (unsigned long long)fval;
				if (umag >= lim)
					return;
				value = (long long)umag;
			} else {
				long double mag = -fval;
				if (!(mag < 0x1p64L))
					return;
				umag = (unsigned long long)mag;
				if (umag > lim)
					return;
				value = (long long)(0ULL - umag);
			}
		}
		expr_set_value(expr, 0);
		expr->taint = taint;
		expr->ctype = newtype;
		goto Int;
	}

	if (!is_float_type(oldtype)) {
		unsigned long long ihi, fhi, flo;
		long long ilo;
		bool is_signed = is_signed_type(oldtype);

		if (old_size > 64) {
			ilo = (long long)old->value;
			ihi = (old->value_neg && !old->value_hi) ?
			      ~0ULL : old->value_hi;
			if (old_size < 128)
				ihi = (unsigned long long)bits_extend(
					(long long)ihi, old_size - 64,
					is_signed);
		} else {
			ilo = old_size > 0 ?
			      bits_extend(old->value, old_size, is_signed) : 0;
			ihi = (is_signed && ilo < 0) ? ~0ULL : 0ULL;
		}
		if (is_ibm_double_double_type(newtype)) {
			int128_to_ibm_dd(ilo, ihi, is_signed, &fhi, &flo);
			expr_set_fvalue_dd(expr, fhi, flo,
					   decode_ibm_dd_ld(fhi, flo));
		} else {
			int128_to_binary128(ilo, ihi, is_signed, newtype,
					    &fhi, &flo);
			if (is_binary128_float_type(newtype))
				expr_set_fvalue_b128(expr, fhi, flo,
						     decode_binary128_ld(fhi,
									  flo));
			else
				expr_set_fvalue(expr,
						decode_binary128_ld(fhi, flo));
		}
		expr->taint = taint;
		expr->ctype = newtype;
		return;
	}

	if (old->fvalue_b128) {
		unsigned long long fhi = old->fvalue_b128_hi;
		unsigned long long flo = old->fvalue_b128_lo;

		if (is_ibm_double_double_type(newtype)) {
			unsigned long long dhi, dlo;

			binary128_to_ibm_dd(fhi, flo, &dhi, &dlo);
			expr_set_fvalue_dd(expr, dhi, dlo,
					   decode_ibm_dd_ld(dhi, dlo));
		} else {
			round_binary128(&fhi, &flo, newtype);
			if (is_binary128_float_type(newtype))
				expr_set_fvalue_b128(expr, fhi, flo,
						     decode_binary128_ld(fhi,
									  flo));
			else
				expr_set_fvalue(expr,
						decode_binary128_ld(fhi, flo));
		}
		expr->taint = taint;
		expr->ctype = newtype;
		return;
	}

	if (old->fvalue_dd) {
		unsigned long long dhi = old->fvalue_b128_hi;
		unsigned long long dlo = old->fvalue_b128_lo;

		if (is_ibm_double_double_type(newtype)) {
			expr_set_fvalue_dd(expr, dhi, dlo,
					   decode_ibm_dd_ld(dhi, dlo));
		} else {
			unsigned long long fhi, flo;

			ibm_dd_to_float_b128(dhi, dlo, newtype, &fhi, &flo);
			if (is_binary128_float_type(newtype))
				expr_set_fvalue_b128(expr, fhi, flo,
						     decode_binary128_ld(fhi,
									  flo));
			else
				expr_set_fvalue(expr,
						decode_binary128_ld(fhi, flo));
		}
		expr->taint = taint;
		expr->ctype = newtype;
		return;
	}

	{
		long double fval = old->fvalue;

		if (is_binary128_float_type(newtype)) {
			unsigned long long fhi, flo;

			encode_binary128(fval, &fhi, &flo);
			round_binary128(&fhi, &flo, newtype);
			expr_set_fvalue_b128(expr, fhi, flo,
					     decode_binary128_ld(fhi, flo));
			expr->taint = taint;
			expr->ctype = newtype;
			return;
		}

		if (is_ibm_double_double_type(newtype)) {
			unsigned long long fhi, flo, dhi, dlo;

			encode_binary128(fval, &fhi, &flo);
			binary128_to_ibm_dd(fhi, flo, &dhi, &dlo);
			expr_set_fvalue_dd(expr, dhi, dlo,
					   decode_ibm_dd_ld(dhi, dlo));
			expr->taint = taint;
			expr->ctype = newtype;
			return;
		}

		/* Round by format: _Float32x has the rank of float. */
		if (newtype->bit_size == 32)
			fval = (float)fval;
		else if (newtype->bit_size == 64)
			fval = (double)fval;
		expr_set_fvalue(expr, fval);
		expr->taint = taint;
		expr->ctype = newtype;
	}
	}
}

void cast_value_silent(struct expression *expr, struct symbol *newtype, struct expression *old)
{
	const int saved = conservative;

	conservative = 1;
	cast_value(expr, newtype, old);
	conservative = saved;
}

void cast_value_const(struct expression *expr, struct symbol *newtype, struct expression *old)
{
	const int saved_fold = fold_wide_neg_cast;

	fold_wide_neg_cast = 1;
	cast_value(expr, newtype, old);
	fold_wide_neg_cast = saved_fold;
}

/* Return true if constant shift size is valid */
static bool check_shift_count(struct expression *expr, struct expression *right)
{
	struct symbol *ctype = expr->ctype;
	int width = effective_int_width(ctype);

	if (expr_is_neg_int(right) || right->value_hi != 0)
		return false;
	if (right->value < (unsigned long long)width && right->value < 128)
		return width > 64 || right->value < 64;
	return false;
}

/*
 * CAREFUL! We need to get the size and sign of the
 * result right!
 */
#define CONVERT(op,s)	(((op)<<1)+(s))
#define SIGNED(op)	CONVERT(op, 1)
#define UNSIGNED(op)	CONVERT(op, 0)
static int simplify_int_binop(struct expression *expr, struct symbol *ctype)
{
	struct expression *left = expr->left, *right = expr->right;
	unsigned long long v, l, r, mask;
	signed long long sl, sr;
	int is_signed, bits, raw_bits;

	if (right->type != EXPR_VALUE)
		return 0;
	r = right->value;
	if (expr->op == SPECIAL_LEFTSHIFT || expr->op == SPECIAL_RIGHTSHIFT) {
		if (!check_shift_count(expr, right))
			return 0;
	}
	if (left->type != EXPR_VALUE)
		return 0;
	raw_bits = effective_int_width(ctype);
	if (raw_bits <= 0)
		return 0;
	is_signed = is_signed_type(ctype);
	if (raw_bits > 64) {
#ifdef __SIZEOF_INT128__
		unsigned __int128 ul = get_uint128(left);
		unsigned __int128 ur = get_uint128(right);
		__int128 sl128 = (__int128)ul, sr128 = (__int128)ur;
		unsigned __int128 sbit128 = (unsigned __int128)1 << (raw_bits - 1);
		unsigned __int128 ures;

		switch (CONVERT(expr->op, is_signed)) {
		case SIGNED('+'):
		case UNSIGNED('+'):
			ures = ul + ur;
			break;
		case SIGNED('-'):
		case UNSIGNED('-'):
			ures = ul - ur;
			break;
		case SIGNED('&'):
		case UNSIGNED('&'):
			ures = ul & ur;
			break;
		case SIGNED('|'):
		case UNSIGNED('|'):
			ures = ul | ur;
			break;
		case SIGNED('^'):
		case UNSIGNED('^'):
			ures = ul ^ ur;
			break;
		case SIGNED('*'):
		case UNSIGNED('*'):
			ures = ul * ur;
			break;
		case SIGNED('/'):
			if (!ur)
				goto Div;
			if ((ul & ((sbit128 << 1) - 1)) == sbit128 && sr128 == -1)
				goto Overflow;
			ures = (unsigned __int128)(sl128 / sr128);
			break;
		case UNSIGNED('/'):
			if (!ur)
				goto Div;
			ures = ul / ur;
			break;
		case SIGNED('%'):
			if (!ur)
				goto Div;
			if ((ul & ((sbit128 << 1) - 1)) == sbit128 && sr128 == -1)
				goto Overflow;
			ures = (unsigned __int128)(sl128 % sr128);
			break;
		case UNSIGNED('%'):
			if (!ur)
				goto Div;
			ures = ul % ur;
			break;
		case SIGNED(SPECIAL_LEFTSHIFT):
		case UNSIGNED(SPECIAL_LEFTSHIFT):
			ures = r < 128 ? (ul << r) : 0;
			break;
		case SIGNED(SPECIAL_RIGHTSHIFT):
			ures = (unsigned __int128)(sl128 >> (r < 127 ? r : 127));
			break;
		case UNSIGNED(SPECIAL_RIGHTSHIFT):
			ures = r < 128 ? (ul >> r) : 0;
			break;
		default:
			return 0;
		}
		if (!store_int128(expr, ctype, ures))
			return 0;
		expr->type = EXPR_VALUE;
		expr->taint = left->taint | right->taint;
		return 1;
#else
		return 0;
#endif
	}
	bits = clamp_mask_bits(raw_bits);
	l = left->value; r = right->value;
	mask = sign_bit(bits);
	sl = l; sr = r;
	if (is_signed && (sl & mask))
		sl |= ~(mask-1);
	if (is_signed && (sr & mask))
		sr |= ~(mask-1);
	
	switch (CONVERT(expr->op,is_signed)) {
	case SIGNED('+'):
	case UNSIGNED('+'):
		v = l + r;
		break;

	case SIGNED('-'):
	case UNSIGNED('-'):
		v = l - r;
		break;

	case SIGNED('&'):
	case UNSIGNED('&'):
		v = l & r;
		break;

	case SIGNED('|'):
	case UNSIGNED('|'):
		v = l | r;
		break;

	case SIGNED('^'):
	case UNSIGNED('^'):
		v = l ^ r;
		break;

	case SIGNED('*'):
	case UNSIGNED('*'):
		v = l * r;
		break;

	case SIGNED('/'):
		if (!r)
			goto Div;
		if (l == mask && sr == -1)
			goto Overflow;
		v = sl / sr;
		break;

	case UNSIGNED('/'):
		if (!r) goto Div;
		v = l / r; 
		break;

	case SIGNED('%'):
		if (!r)
			goto Div;
		if (l == mask && sr == -1)
			goto Overflow;
		v = sl % sr;
		break;

	case UNSIGNED('%'):
		if (!r) goto Div;
		v = l % r;
		break;

	case SIGNED(SPECIAL_LEFTSHIFT):
	case UNSIGNED(SPECIAL_LEFTSHIFT):
		v = r < 64 ? l << r : 0;
		break; 

	case SIGNED(SPECIAL_RIGHTSHIFT):
		v = sl >> (r < 63 ? r : 63);
		break;

	case UNSIGNED(SPECIAL_RIGHTSHIFT):
		v = r < 64 ? l >> r : 0;
		break;

	default:
		return 0;
	}
	mask = bits_mask(bits);
	expr->value = v & mask;
	expr->value_hi = 0;
	expr->value_neg = 0;
	expr->type = EXPR_VALUE;
	expr->taint = left->taint | right->taint;
	return 1;
Div:
	if (!conservative)
		warning(expr->pos, "division by zero");
	return 0;
Overflow:
	if (!conservative)
		warning(expr->pos, "constant integer operation overflow");
	return 0;
}

static int simplify_cmp_binop(struct expression *expr, struct symbol *ctype)
{
	struct expression *left = expr->left, *right = expr->right;
	unsigned long long l, r, mask;
	signed long long sl, sr;
	int bits, raw_bits;

	if (left->type != EXPR_VALUE || right->type != EXPR_VALUE)
		return 0;
	raw_bits = effective_int_width(ctype);
	if (raw_bits <= 0)
		return 0;
	if (raw_bits > 64) {
#ifdef __SIZEOF_INT128__
		unsigned __int128 ul = get_uint128(left);
		unsigned __int128 ur = get_uint128(right);
		__int128 sl128 = (__int128)ul, sr128 = (__int128)ur;

		switch (expr->op) {
		case '<':		expr->value = sl128 < sr128; break;
		case '>':		expr->value = sl128 > sr128; break;
		case SPECIAL_LTE:	expr->value = sl128 <= sr128; break;
		case SPECIAL_GTE:	expr->value = sl128 >= sr128; break;
		case SPECIAL_EQUAL:	expr->value = ul == ur; break;
		case SPECIAL_NOTEQUAL:	expr->value = ul != ur; break;
		case SPECIAL_UNSIGNED_LT:expr->value = ul < ur; break;
		case SPECIAL_UNSIGNED_GT:expr->value = ul > ur; break;
		case SPECIAL_UNSIGNED_LTE:expr->value = ul <= ur; break;
		case SPECIAL_UNSIGNED_GTE:expr->value = ul >= ur; break;
		}
		expr->value_hi = 0;
		expr->value_neg = 0;
		expr->type = EXPR_VALUE;
		expr->taint = left->taint | right->taint;
		return 1;
#else
		return 0;
#endif
	}
	bits = clamp_mask_bits(raw_bits);
	l = left->value; r = right->value;
	mask = sign_bit(bits);
	sl = l; sr = r;
	if (sl & mask)
		sl |= ~(mask-1);
	if (sr & mask)
		sr |= ~(mask-1);
	switch (expr->op) {
	case '<':		expr->value = sl < sr; break;
	case '>':		expr->value = sl > sr; break;
	case SPECIAL_LTE:	expr->value = sl <= sr; break;
	case SPECIAL_GTE:	expr->value = sl >= sr; break;
	case SPECIAL_EQUAL:	expr->value = l == r; break;
	case SPECIAL_NOTEQUAL:	expr->value = l != r; break;
	case SPECIAL_UNSIGNED_LT:expr->value = l < r; break;
	case SPECIAL_UNSIGNED_GT:expr->value = l > r; break;
	case SPECIAL_UNSIGNED_LTE:expr->value = l <= r; break;
	case SPECIAL_UNSIGNED_GTE:expr->value = l >= r; break;
	}
	expr->value_hi = 0;
	expr->value_neg = 0;
	expr->type = EXPR_VALUE;
	expr->taint = left->taint | right->taint;
	return 1;
}

static void expr_fvalue_b128(const struct expression *expr,
			     unsigned long long *hi, unsigned long long *lo)
{
	if (expr->fvalue_b128) {
		*hi = expr->fvalue_b128_hi;
		*lo = expr->fvalue_b128_lo;
	} else if (expr->fvalue_dd) {
		ibm_dd_to_binary128(expr->fvalue_b128_hi,
				    expr->fvalue_b128_lo, hi, lo);
	} else {
		encode_binary128(expr->fvalue, hi, lo);
	}
}

static void expr_fvalue_dd(const struct expression *expr,
			   unsigned long long *hi, unsigned long long *lo)
{
	if (expr->fvalue_dd) {
		*hi = expr->fvalue_b128_hi;
		*lo = expr->fvalue_b128_lo;
	} else if (expr->fvalue_b128) {
		binary128_to_ibm_dd(expr->fvalue_b128_hi,
				    expr->fvalue_b128_lo, hi, lo);
	} else {
		unsigned long long bhi, blo;

		encode_binary128(expr->fvalue, &bhi, &blo);
		binary128_to_ibm_dd(bhi, blo, hi, lo);
	}
}

/*
 * Fold a binary128 floating-point operation exactly instead of through the
 * host long double, which may have less precision than binary128.
 */
static int simplify_binary128_binop(struct expression *expr)
{
	unsigned long long hi1, lo1, hi2, lo2, hi, lo;

	expr_fvalue_b128(expr->left, &hi1, &lo1);
	expr_fvalue_b128(expr->right, &hi2, &lo2);
	if (!binary128_arith(expr->op, hi1, lo1, hi2, lo2, &hi, &lo))
		return 0;
	if (expr->op == '/' && fvalue_is_zero(expr->right) && !conservative)
		warning(expr->pos, "division by zero");
	if (is_ibm_double_double_type(expr->ctype)) {
		unsigned long long dhi, dlo;

		binary128_to_ibm_dd(hi, lo, &dhi, &dlo);
		expr_set_fvalue_dd(expr, dhi, dlo,
				   decode_ibm_dd_ld(dhi, dlo));
	} else {
		round_binary128(&hi, &lo, expr->ctype);
		if (is_binary128_float_type(expr->ctype))
			expr_set_fvalue_b128(expr, hi, lo,
					     decode_binary128_ld(hi, lo));
		else
			expr_set_fvalue(expr, decode_binary128_ld(hi, lo));
	}
	return 1;
}

/*
 * Fold an IBM double-double floating-point operation with full double-double
 * precision instead of through the host long double.
 */
static int simplify_ibm_dd_binop(struct expression *expr)
{
	unsigned long long hi1, lo1, hi2, lo2, hi, lo;

	expr_fvalue_dd(expr->left, &hi1, &lo1);
	expr_fvalue_dd(expr->right, &hi2, &lo2);
	if (!ibm_dd_arith(expr->op, hi1, lo1, hi2, lo2, &hi, &lo))
		return 0;
	if (expr->op == '/' && fvalue_is_zero(expr->right) && !conservative)
		warning(expr->pos, "division by zero");
	if (is_ibm_double_double_type(expr->ctype)) {
		expr_set_fvalue_dd(expr, hi, lo, decode_ibm_dd_ld(hi, lo));
	} else {
		unsigned long long fhi, flo;

		ibm_dd_to_float_b128(hi, lo, expr->ctype, &fhi, &flo);
		expr_set_fvalue(expr, decode_binary128_ld(fhi, flo));
	}
	return 1;
}

static int simplify_float_binop(struct expression *expr)
{
	struct expression *left = expr->left, *right = expr->right;
	/* Dispatch on the format: _Float32x has the rank of float. */
	int size = expr->ctype->bit_size;
	long double l, r, res;

	if (left->type != EXPR_FVALUE || right->type != EXPR_FVALUE)
		return 0;

	if (is_binary128_float_type(expr->ctype) || left->fvalue_b128 ||
	    right->fvalue_b128) {
		if (!simplify_binary128_binop(expr))
			return 0;
		expr->taint = left->taint | right->taint;
		return 1;
	}
	if (is_ibm_double_double_type(expr->ctype) || left->fvalue_dd ||
	    right->fvalue_dd) {
		if (!simplify_ibm_dd_binop(expr))
			return 0;
		expr->taint = left->taint | right->taint;
		return 1;
	}

	l = left->fvalue;
	r = right->fvalue;

	if (size != 32 && size != 64) {
		switch (expr->op) {
		case '+':	res = l + r; break;
		case '-':	res = l - r; break;
		case '*':	res = l * r; break;
		case '/':	if (fvalue_is_zero(right)) goto Div;
				res = l / r; break;
		default: return 0;
		}
	} else if (size == 64) {
		switch (expr->op) {
		case '+':	res = (double) l + (double) r; break;
		case '-':	res = (double) l - (double) r; break;
		case '*':	res = (double) l * (double) r; break;
		case '/':	if (fvalue_is_zero(right)) goto Div;
				res = (double) l / (double) r; break;
		default: return 0;
		}
	} else {
		switch (expr->op) {
		case '+':	res = (float)l + (float)r; break;
		case '-':	res = (float)l - (float)r; break;
		case '*':	res = (float)l * (float)r; break;
		case '/':	if (fvalue_is_zero(right)) goto Div;
				res = (float)l / (float)r; break;
		default: return 0;
		}
	}
Done:
	expr_set_fvalue(expr, res);
	expr->taint = left->taint | right->taint;
	return 1;
Div:
	if (!conservative)
		warning(expr->pos, "division by zero");
	/*
	 * IEEE 754 division by zero: x / 0 is an infinity with the sign of
	 * x XOR the sign of the zero, 0 / 0 is a NaN and a NaN propagates.
	 * Use the positive quiet NaN like GCC and Clang do instead of the
	 * host's default NaN, which has its sign bit set on x86.
	 */
	if (isnan(l))
		res = l;
	else if (l == 0)
		res = NAN;
	else if (!signbit(l) != !signbit(r))
		res = -INFINITY;
	else
		res = INFINITY;
	goto Done;
}

static int simplify_float_cmp(struct expression *expr, struct symbol *ctype)
{
	struct expression *left = expr->left, *right = expr->right;
	unsigned long long val = 0;

	if (left->type != EXPR_FVALUE || right->type != EXPR_FVALUE)
		return 0;

	if (left->fvalue_b128 || right->fvalue_b128) {
		unsigned long long hi1, lo1, hi2, lo2;
		bool unordered;
		int cmp;

		expr_fvalue_b128(left, &hi1, &lo1);
		expr_fvalue_b128(right, &hi2, &lo2);
		cmp = compare_binary128(hi1, lo1, hi2, lo2, &unordered);
		switch (expr->op) {
		case '<':		val = !unordered && cmp < 0; break;
		case '>':		val = !unordered && cmp > 0; break;
		case SPECIAL_LTE:	val = !unordered && cmp <= 0; break;
		case SPECIAL_GTE:	val = !unordered && cmp >= 0; break;
		case SPECIAL_EQUAL:	val = !unordered && cmp == 0; break;
		case SPECIAL_NOTEQUAL:	val = unordered || cmp != 0; break;
		default:		return 0;
		}
	} else if (left->fvalue_dd || right->fvalue_dd) {
		unsigned long long hi1, lo1, hi2, lo2;
		bool unordered;
		int cmp;

		expr_fvalue_dd(left, &hi1, &lo1);
		expr_fvalue_dd(right, &hi2, &lo2);
		cmp = compare_ibm_dd(hi1, lo1, hi2, lo2, &unordered);
		switch (expr->op) {
		case '<':		val = !unordered && cmp < 0; break;
		case '>':		val = !unordered && cmp > 0; break;
		case SPECIAL_LTE:	val = !unordered && cmp <= 0; break;
		case SPECIAL_GTE:	val = !unordered && cmp >= 0; break;
		case SPECIAL_EQUAL:	val = !unordered && cmp == 0; break;
		case SPECIAL_NOTEQUAL:	val = unordered || cmp != 0; break;
		default:		return 0;
		}
	} else {
		long double l = left->fvalue;
		long double r = right->fvalue;

		switch (expr->op) {
		case '<':		val = l < r; break;
		case '>':		val = l > r; break;
		case SPECIAL_LTE:	val = l <= r; break;
		case SPECIAL_GTE:	val = l >= r; break;
		case SPECIAL_EQUAL:	val = l == r; break;
		case SPECIAL_NOTEQUAL:	val = l != r; break;
		default:		return 0;
		}
	}
	expr_set_value(expr, val);
	expr->taint = left->taint | right->taint;
	return 1;
}

static int expand_binop(struct expression *expr)
{
	int cost;

	cost = expand_expression(expr->left);
	cost += expand_expression(expr->right);
	if (simplify_int_binop(expr, expr->ctype))
		return 0;
	if (simplify_float_binop(expr))
		return 0;
	return cost + 1;
}

/*
 * An expression folded from an operand @op that is a floating-point constant
 * or that is not an integer constant expression is not an integer constant
 * expression either [6.6(6)].
 */
static void propagate_non_ice(struct expression *expr,
			      const struct expression *op)
{
	if (op->type == EXPR_FVALUE || !(op->flags & CEF_ICE))
		expr->flags &= ~CEF_CLR_ICE;
}

static int expand_logical(struct expression *expr)
{
	struct expression *left = expr->left;
	struct expression *right;
	int cost, rcost;
	bool left_const = false;
	bool left_true = false;

	/* Do immediate short-circuiting ... */
	cost = expand_expression(left);
	if (left->type == EXPR_VALUE) {
		left_const = true;
		left_true = (left->value || left->value_hi);
	} else if (left->type == EXPR_FVALUE) {
		left_const = true;
		left_true = !fvalue_is_zero(left);
	}
	if (left_const) {
		unsigned int taint = left->taint;

		if (expr->op == SPECIAL_LOGICAL_AND) {
			if (!left_true) {
				expr_set_value(expr, 0);
				expr->taint = taint;
				propagate_non_ice(expr, left);
				return 0;
			}
		} else {
			if (left_true) {
				expr_set_value(expr, 1);
				expr->taint = taint;
				propagate_non_ice(expr, left);
				return 0;
			}
		}
	}

	right = expr->right;
	rcost = expand_expression(right);
	if (left_const &&
	    (right->type == EXPR_VALUE || right->type == EXPR_FVALUE)) {
		bool right_true = (right->type == EXPR_VALUE)
			? (right->value != 0 || right->value_hi != 0)
			: !fvalue_is_zero(right);
		unsigned int taint = left->taint | right->taint;

		/*
		 * We know the left value doesn't matter, since
		 * otherwise we would have short-circuited it..
		 */
		expr_set_value(expr, right_true);
		expr->taint = taint;
		propagate_non_ice(expr, left);
		propagate_non_ice(expr, right);
		return 0;
	}

	/*
	 * If the right side is safe and cheaper than a branch,
	 * just avoid the branch and turn it into a regular binop
	 * style SAFELOGICAL.
	 */
	if (rcost < BRANCH_COST) {
		expr->type = EXPR_BINOP;
		rcost -= BRANCH_COST - 1;
	}

	return cost + BRANCH_COST + rcost;
}

static int expand_comma(struct expression *expr)
{
	int cost;

	cost = expand_expression(expr->left);
	cost += expand_expression(expr->right);
	if (expr->left->type == EXPR_VALUE || expr->left->type == EXPR_FVALUE) {
		unsigned flags = expr->flags;
		unsigned taint;
		taint = expr->left->taint;
		*expr = *expr->right;
		expr->flags = flags;
		if (expr->type == EXPR_VALUE || expr->type == EXPR_FVALUE)
			expr->taint |= Taint_comma | taint;
	}
	return cost;
}

#define MOD_IGN (MOD_QUALIFIER)

static int compare_types(int op, struct symbol *left, struct symbol *right)
{
	struct ctype c1 = left->type == SYM_NODE ? left->ctype : (struct ctype){.base_type = left};
	struct ctype c2 = right->type == SYM_NODE ? right->ctype : (struct ctype){.base_type = right};

	if (!c1.base_type || c1.base_type->type != SYM_ARRAY)
		c1.as = NULL;
	if (!c2.base_type || c2.base_type->type != SYM_ARRAY)
		c2.as = NULL;
	switch (op) {
	case SPECIAL_EQUAL:
		return !type_difference(&c1, &c2, MOD_IGN, MOD_IGN);
	case SPECIAL_NOTEQUAL:
		return type_difference(&c1, &c2, MOD_IGN, MOD_IGN) != NULL;
	case '<':
		return left->bit_size < right->bit_size;
	case '>':
		return left->bit_size > right->bit_size;
	case SPECIAL_LTE:
		return left->bit_size <= right->bit_size;
	case SPECIAL_GTE:
		return left->bit_size >= right->bit_size;
	}
	return 0;
}

static int expand_compare(struct expression *expr)
{
	struct expression *left = expr->left, *right = expr->right;
	int cost;

	cost = expand_expression(left);
	cost += expand_expression(right);

	if (left && right) {
		/* Type comparison? */
		if (left->type == EXPR_TYPE && right->type == EXPR_TYPE) {
			int op = expr->op;
			expr->type = EXPR_VALUE;
			expr->value = compare_types(op, left->symbol, right->symbol);
			expr->value_hi = 0;
			expr->value_neg = 0;
			expr->taint = 0;
			return 0;
		}
		if (simplify_cmp_binop(expr, left->ctype))
			return 0;
		if (simplify_float_cmp(expr, left->ctype))
			return 0;
	}
	return cost + 1;
}

static int expand_conditional(struct expression *expr)
{
	struct expression *cond = expr->conditional;
	struct expression *valt = expr->cond_true;
	struct expression *valf = expr->cond_false;
	int cost, cond_cost;

	cond_cost = expand_expression(cond);
	if (cond->type == EXPR_VALUE || cond->type == EXPR_FVALUE) {
		struct symbol *ctype = expr->ctype;
		unsigned flags = expr->flags;
		bool cond_false = (cond->type == EXPR_VALUE)
			? (!cond->value && !cond->value_hi)
			: fvalue_is_zero(cond);
		if (cond_false)
			valt = valf;
		if (!valt)
			valt = cond;
		cost = expand_expression(valt);
		*expr = *valt;
		expr->flags = flags;
		propagate_non_ice(expr, cond);
		if (expr->type == EXPR_VALUE && cond->type == EXPR_VALUE)
			expr->taint |= cond->taint;
		if (ctype == &void_ctype && expr->ctype != &void_ctype) {
			if (expr->type == EXPR_VALUE || expr->type == EXPR_FVALUE) {
				expr_set_value(expr, 0);
				expr->ctype = &void_ctype;
			} else {
				struct expression *sub = alloc_expression(expr->pos, expr->type);
				*sub = *expr;
				expr->type = EXPR_CAST;
				expr->ctype = &void_ctype;
				expr->cast_type = &void_ctype;
				expr->cast_expression = sub;
			}
		}
		return cost;
	}

	cost = expand_expression(valt);
	cost += expand_expression(valf);

	if (expr->ctype != &void_ctype && cost < SELECT_COST) {
		expr->type = EXPR_SELECT;
		cost -= BRANCH_COST - 1;
	}

	return cost + cond_cost + BRANCH_COST;
}

static void check_assignment(struct expression *expr)
{
	struct expression *right;

	switch (expr->op) {
	case SPECIAL_SHL_ASSIGN:
	case SPECIAL_SHR_ASSIGN:
		right = expr->right;
		if (right->type != EXPR_VALUE)
			break;
		check_shift_count(expr, right);
		break;
	}
	return;
}

static int expand_assignment(struct expression *expr)
{
	expand_expression(expr->left);
	expand_expression(expr->right);

	if (!conservative)
		check_assignment(expr);
	return SIDE_EFFECTS;
}

static int expand_addressof(struct expression *expr)
{
	return expand_expression(expr->unop);
}

static bool is_default_type_match(struct symbol *ent, struct symbol *target)
{
	if (!ent || !target || ent->bit_size != target->bit_size ||
	    effective_int_width(ent) != effective_int_width(target))
		return false;
	if (is_bitfield_type(ent) || is_bitfield_type(target))
		return false;
	return (is_integral_type(ent) && is_integral_type(target)) ||
	       same_float_format(ent, target);
}

struct active_union_set;

static struct symbol *find_default_type(struct symbol *sym, int offset,
					struct symbol *target,
					const struct active_union_set *au,
					unsigned int base_offset);

static struct expression *default_initializer(struct symbol *sym, int offset,
					      struct symbol *target,
					      const struct active_union_set *au)
{
	static struct expression value;
	struct symbol *type;

	type = find_default_type(sym, offset, target, au, 0);
	if (!type)
		return NULL;

	if (is_integral_type(type))
		value.type = EXPR_VALUE;
	else if (is_float_type(type))
		value.type = EXPR_FVALUE;
	else
		return NULL;

	value.ctype = type;
	return &value;
}

static struct init_union_step *clone_union_steps(const struct init_union_step *steps,
						 unsigned int delta)
{
	struct init_union_step *head = NULL, **tail = &head;

	for (; steps; steps = steps->next) {
		struct init_union_step *copy = __alloc_init_union_step(0);

		copy->offset = steps->offset + delta;
		copy->union_type = steps->union_type;
		copy->member = steps->member;
		copy->next = NULL;
		*tail = copy;
		tail = &copy->next;
	}
	return head;
}

static struct init_union_step *concat_union_steps(const struct init_union_step *a,
						  struct init_union_step *b)
{
	struct init_union_step *head, *p;

	if (!a)
		return b;
	head = clone_union_steps(a, 0);
	if (!b)
		return head;
	p = head;
	while (p->next)
		p = p->next;
	p->next = b;
	return head;
}

static void shift_init_entry_offsets(struct expression *entry, unsigned int delta)
{
	if (!entry || !delta)
		return;
	if (entry->type == EXPR_POS) {
		entry->init_offset += delta;
		if (entry->pos_union_steps)
			entry->pos_union_steps = clone_union_steps(entry->pos_union_steps, delta);
	} else if (entry->type == EXPR_INITIALIZER) {
		struct expression *sub;

		entry->init_base_offset += delta;
		if (entry->init_union_steps)
			entry->init_union_steps = clone_union_steps(entry->init_union_steps, delta);
		FOR_EACH_PTR(entry->expr_list, sub) {
			shift_init_entry_offsets(sub, delta);
		} END_FOR_EACH_PTR(sub);
	}
}

struct active_union {
	unsigned int offset;
	struct symbol *union_type;
	struct symbol *member;
};

struct active_union_set {
	struct active_union *items;
	unsigned int nr;
	unsigned int cap;
	struct active_union inline_buf[8];
};

static bool is_named_union_member(struct symbol *ent)
{
	struct symbol *base = ent;

	while (base && base->type == SYM_NODE)
		base = base->ctype.base_type;
	if (ent->ident)
		return true;
	if (!base || is_bitfield_type(base))
		return false;
	if (base->type == SYM_STRUCT || base->type == SYM_UNION) {
		struct symbol *m;

		FOR_EACH_PTR(base->symbol_list, m) {
			if (is_named_union_member(m))
				return true;
		} END_FOR_EACH_PTR(m);
	}
	return false;
}

///
// lookup a member or element type matching @target at @offset inside @sym
static struct symbol *find_default_type(struct symbol *sym, int offset,
					struct symbol *target,
					const struct active_union_set *au,
					unsigned int base_offset)
{
	while (sym && sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	if (!sym || !target || offset < 0 || sym->bit_size <= 0 ||
	    target->bit_size <= 0)
		return NULL;
	if ((unsigned long long)offset * bits_in_char + target->bit_size >
	    (unsigned long long)sym->bit_size)
		return NULL;

	switch (sym->type) {
	case SYM_STRUCT: {
		struct symbol *ent;

		FOR_EACH_PTR(sym->symbol_list, ent) {
			int curr = ent->offset;

			if (curr > offset)
				return NULL;
			if (ent->bit_size <= 0)
				continue;
			if (curr == offset && is_default_type_match(ent, target))
				return ent;
			if (curr <= offset &&
			    (unsigned long long)(offset - curr) * bits_in_char +
			    target->bit_size <= (unsigned long long)ent->bit_size) {
				struct symbol *sub = find_default_type(
					ent, offset - curr, target, au,
					base_offset + curr);
				if (sub)
					return sub;
			}
		} END_FOR_EACH_PTR(ent);
		return NULL;
	}
	case SYM_UNION: {
		struct symbol *ent;
		struct symbol *active = NULL;
		unsigned int i;

		if (au) {
			for (i = 0; i < au->nr; i++) {
				struct symbol *ut = au->items[i].union_type;

				while (ut && ut->type == SYM_NODE)
					ut = ut->ctype.base_type;
				if (au->items[i].offset == base_offset &&
				    ut == sym) {
					active = au->items[i].member;
					break;
				}
			}
		}
		if (!active) {
			FOR_EACH_PTR(sym->symbol_list, ent) {
				if (is_named_union_member(ent)) {
					active = ent;
					break;
				}
			} END_FOR_EACH_PTR(ent);
		}
		if (!active || active->bit_size <= 0 ||
		    (unsigned long long)offset * bits_in_char +
		    target->bit_size > (unsigned long long)active->bit_size)
			return NULL;
		if (offset == 0 && is_default_type_match(active, target))
			return active;
		return find_default_type(active, offset, target, au, base_offset);
	}
	case SYM_ARRAY: {
		struct symbol *elem = sym->ctype.base_type;
		int elem_bytes;

		if (!elem || elem->bit_size <= 0)
			return NULL;
		elem_bytes = bits_to_bytes(elem->bit_size);
		if (elem_bytes <= 0)
			return NULL;
		if (offset % elem_bytes == 0 &&
		    is_default_type_match(elem, target))
			return elem;
		return find_default_type(elem, offset % elem_bytes, target, au,
					 base_offset +
					 (unsigned int)(offset / elem_bytes) *
					 elem_bytes);
	}
	default:
		if (offset == 0 && is_default_type_match(sym, target))
			return sym;
		return NULL;
	}
}

static void active_union_set_init(struct active_union_set *set)
{
	set->items = set->inline_buf;
	set->nr = 0;
	set->cap = ARRAY_SIZE(set->inline_buf);
}

static void active_union_set_free(struct active_union_set *set)
{
	if (set->items != set->inline_buf)
		free(set->items);
}

static void active_union_set_push(struct active_union_set *set,
				  unsigned int offset,
				  struct symbol *union_type,
				  struct symbol *member)
{
	if (set->nr == set->cap) {
		unsigned int new_cap = set->cap * 2;
		struct active_union *buf = xcalloc(new_cap, sizeof(*buf));

		memcpy(buf, set->items, set->nr * sizeof(*buf));
		if (set->items != set->inline_buf)
			free(set->items);
		set->items = buf;
		set->cap = new_cap;
	}
	set->items[set->nr].offset = offset;
	set->items[set->nr].union_type = union_type;
	set->items[set->nr].member = member;
	set->nr++;
}

static void active_union_set_drop_within(struct active_union_set *set,
					 unsigned int start_idx,
					 unsigned long long span_start,
					 unsigned long long span_end)
{
	unsigned int i = start_idx, out = start_idx;

	for (; i < set->nr; i++) {
		unsigned long long u_start = bytes_to_bits((unsigned long long)set->items[i].offset);
		unsigned long long u_end = u_start + (unsigned long long)set->items[i].union_type->bit_size;

		if (u_start >= span_start && u_end <= span_end)
			continue;
		if (out != i)
			set->items[out] = set->items[i];
		out++;
	}
	set->nr = out;
}

static void apply_union_steps(struct active_union_set *set,
			      const struct init_union_step *steps,
			      unsigned int delta,
			      unsigned long long target_start,
			      unsigned long long target_end,
			      struct expression **found,
			      bool *inactive_union)
{
	for (; steps; steps = steps->next) {
		unsigned int u_off = steps->offset + delta;
		unsigned long long u_start, u_end;
		unsigned int i;

		if (!steps->union_type || steps->union_type->bit_size <= 0)
			continue;
		u_start = bytes_to_bits((unsigned long long)u_off);
		u_end = u_start + (unsigned long long)steps->union_type->bit_size;
		if (target_start < u_start || target_end > u_end)
			continue;
		for (i = 0; i < set->nr; i++) {
			if (set->items[i].offset == u_off &&
			    set->items[i].union_type == steps->union_type) {
				if (set->items[i].member != steps->member) {
					*found = NULL;
					*inactive_union = false;
					set->items[i].member = steps->member;
					active_union_set_drop_within(set, i + 1, u_start, u_end);
				}
				goto next_step;
			}
		}
		active_union_set_push(set, u_off, steps->union_type, steps->member);
next_step:
		;
	}
}

static bool entry_has_union_steps(const struct expression *entry)
{
	while (entry) {
		if (entry->type == EXPR_INITIALIZER)
			return entry->init_union_steps != NULL;
		if (entry->type != EXPR_POS)
			break;
		if (entry->pos_union_steps)
			return true;
		entry = entry->init_expr;
	}
	return false;
}

struct init_lookup_ctx {
	struct symbol *target;
	unsigned int bit_size;
	bool recurse;
	struct active_union_set *au;
	unsigned long long root_target_start;
	unsigned long long root_target_end;
};

static unsigned long bit_offset(const struct expression *expr);
static unsigned long bit_range(const struct expression *expr);
static struct expression *constant_symbol_value(struct symbol *sym, int offset,
						struct symbol *target);
static struct expression *
resolve_constexpr_subobject(struct expression *expr, unsigned int rel_offset,
			    struct symbol *target);

static struct expression *
lookup_initializer_offset_rec(struct expression *value, unsigned int offset,
			      const struct init_lookup_ctx *ctx,
			      bool *inactive_union, unsigned int delta);

static bool lookup_pos_entry(struct expression *entry, unsigned int offset,
			     const struct init_lookup_ctx *ctx,
			     struct expression **found, bool *inactive_union,
			     unsigned int delta)
{
	unsigned long long target_start =
		bytes_to_bits((unsigned long long)offset);
	unsigned long long target_end = target_start + ctx->bit_size;
	unsigned long long elem_bits;

	if (entry->init_nr == 1) {
		unsigned long long e_start, e_end;

		if (entry->pos_union_steps)
			apply_union_steps(ctx->au, entry->pos_union_steps,
					  delta, ctx->root_target_start,
					  ctx->root_target_end, found,
					  inactive_union);
		if (!entry->ctype || entry->ctype->bit_size <= 0)
			return false;
		elem_bits = entry->ctype->bit_size;
		e_start = bytes_to_bits((unsigned long long)entry->init_offset) +
			  entry->ctype->bit_offset;
		e_end = e_start + elem_bits;

		if (e_end <= target_start || e_start >= target_end)
			return false;
		if (entry->init_expr && entry->init_expr->type == EXPR_POS) {
			if (offset < entry->init_offset) {
				unsigned long long b_start = bit_offset(entry);
				unsigned long long b_end = b_start + bit_range(entry);

				if (b_end <= target_start || b_start >= target_end)
					return false;
				*found = entry;
				*inactive_union = false;
				return true;
			}
			return lookup_pos_entry(entry->init_expr,
						offset - entry->init_offset,
						ctx, found, inactive_union,
						delta + entry->init_offset);
		}
		if (entry->init_expr && entry->init_expr->type == EXPR_INITIALIZER) {
			struct expression *init = entry->init_expr;

			if (!ctx->recurse) {
				if (e_start <= target_start && e_end >= target_end) {
					active_union_set_drop_within(
						ctx->au, 0,
						bytes_to_bits((unsigned long long)delta) + e_start,
						bytes_to_bits((unsigned long long)delta) + e_end);
					if (entry->pos_union_steps)
						apply_union_steps(
							ctx->au,
							entry->pos_union_steps,
							delta,
							ctx->root_target_start,
							ctx->root_target_end,
							found, inactive_union);
				}
				*found = init;
				*inactive_union = false;
				return true;
			}
			if (offset >= entry->init_offset) {
				bool sub_inactive = false;
				struct expression *sub;

				if (e_start <= target_start && e_end >= target_end) {
					active_union_set_drop_within(
						ctx->au, 0,
						bytes_to_bits((unsigned long long)delta) + e_start,
						bytes_to_bits((unsigned long long)delta) + e_end);
					if (entry->pos_union_steps)
						apply_union_steps(
							ctx->au,
							entry->pos_union_steps,
							delta,
							ctx->root_target_start,
							ctx->root_target_end,
							found, inactive_union);
				}
				sub = lookup_initializer_offset_rec(
					init, offset - entry->init_offset,
					ctx, &sub_inactive,
					delta + entry->init_offset);
				if (sub) {
					*found = sub;
					*inactive_union = false;
					return true;
				}
				if (sub_inactive) {
					*found = NULL;
					*inactive_union = true;
					return true;
				}
			}
			if (e_start <= target_start && e_end >= target_end) {
				*found = NULL;
				*inactive_union = false;
			} else {
				*found = entry;
				*inactive_union = false;
			}
			return true;
		}
		if (e_start <= target_start && e_end >= target_end &&
		    is_aggregate_type(entry->ctype)) {
			active_union_set_drop_within(
				ctx->au, 0,
				bytes_to_bits((unsigned long long)delta) + e_start,
				bytes_to_bits((unsigned long long)delta) + e_end);
			if (entry->pos_union_steps)
				apply_union_steps(ctx->au,
						  entry->pos_union_steps,
						  delta, ctx->root_target_start,
						  ctx->root_target_end, found,
						  inactive_union);
		}
		if (ctx->recurse && offset >= entry->init_offset &&
		    e_start <= target_start && e_end >= target_end) {
			struct expression *sub = resolve_constexpr_subobject(
				entry->init_expr, offset - entry->init_offset,
				ctx->target);

			if (sub) {
				*found = sub;
				*inactive_union = false;
				return true;
			}
		}
		if (e_start == target_start && e_end == target_end)
			*found = entry->init_expr;
		else
			*found = entry;
		*inactive_union = false;
		return true;
	}

	if (entry->init_nr > 1) {
		int elem_bytes;
		unsigned long long r_start, r_end, sub, sub_bits;
		unsigned int elem_base;

		if (entry->pos_union_steps)
			apply_union_steps(ctx->au, entry->pos_union_steps,
					  delta, ctx->root_target_start,
					  ctx->root_target_end, found,
					  inactive_union);
		if (!entry->ctype || entry->ctype->bit_size <= 0)
			return false;
		elem_bits = entry->ctype->bit_size;
		elem_bytes = bits_to_bytes(entry->ctype->bit_size);
		if (elem_bytes <= 0)
			return false;
		r_start = bytes_to_bits((unsigned long long)entry->init_offset);
		r_end = r_start + (unsigned long long)entry->init_nr *
				  bytes_to_bits((unsigned long long)elem_bytes);
		if (r_end <= target_start || r_start >= target_end)
			return false;
		if (offset < entry->init_offset) {
			*found = entry;
			*inactive_union = false;
			return true;
		}
		sub = (offset - entry->init_offset) % elem_bytes;
		elem_base = entry->init_offset + (offset - entry->init_offset - (unsigned int)sub);
		sub_bits = bytes_to_bits(sub);
		if (sub_bits + ctx->bit_size >
		    bytes_to_bits((unsigned long long)elem_bytes)) {
			*found = entry;
			*inactive_union = false;
			return true;
		}
		if (!entry->init_expr)
			return false;
		if (entry->init_expr->type == EXPR_POS)
			return lookup_pos_entry(entry->init_expr, sub, ctx,
						found, inactive_union,
						delta + elem_base);
		if (entry->init_expr->type == EXPR_INITIALIZER) {
			struct expression *init = entry->init_expr;
			unsigned long long e_bits, e_start, e_end;

			e_bits = (init->ctype && init->ctype->bit_size > 0) ?
				 (unsigned long long)init->ctype->bit_size : 0;
			e_start = bytes_to_bits((unsigned long long)init->init_base_offset);
			e_end = e_start + e_bits;
			if (!e_bits || e_end <= sub_bits ||
			    e_start >= sub_bits + ctx->bit_size) {
				if (init->init_union_steps)
					apply_union_steps(
						ctx->au,
						init->init_union_steps,
						delta + elem_base,
						ctx->root_target_start,
						ctx->root_target_end, found,
						inactive_union);
				return false;
			}
			if (!ctx->recurse) {
				if (e_start <= sub_bits &&
				    e_end >= sub_bits + ctx->bit_size)
					active_union_set_drop_within(
						ctx->au, 0,
						bytes_to_bits((unsigned long long)(delta + elem_base)) + e_start,
						bytes_to_bits((unsigned long long)(delta + elem_base)) + e_end);
				if (init->init_union_steps)
					apply_union_steps(
						ctx->au,
						init->init_union_steps,
						delta + elem_base,
						ctx->root_target_start,
						ctx->root_target_end, found,
						inactive_union);
				*found = init;
				*inactive_union = false;
				return true;
			}
			{
				bool sub_inactive = false;
				struct expression *res;

				if (e_start <= sub_bits &&
				    e_end >= sub_bits + ctx->bit_size)
					active_union_set_drop_within(
						ctx->au, 0,
						bytes_to_bits((unsigned long long)(delta + elem_base)) + e_start,
						bytes_to_bits((unsigned long long)(delta + elem_base)) + e_end);
				if (init->init_union_steps)
					apply_union_steps(
						ctx->au,
						init->init_union_steps,
						delta + elem_base,
						ctx->root_target_start,
						ctx->root_target_end, found,
						inactive_union);
				res = lookup_initializer_offset_rec(
					init, sub, ctx, &sub_inactive,
					delta + elem_base);
				if (res) {
					*found = res;
					*inactive_union = false;
				} else if (sub_inactive) {
					*found = NULL;
					*inactive_union = true;
				} else if (e_start <= sub_bits &&
					   e_end >= sub_bits + ctx->bit_size) {
					*found = NULL;
					*inactive_union = false;
				} else {
					*found = entry;
					*inactive_union = false;
				}
			}
			return true;
		}
		if (elem_bits >= ctx->bit_size &&
		    is_aggregate_type(entry->ctype)) {
			unsigned long long elem_start = bytes_to_bits((unsigned long long)(delta + elem_base));

			active_union_set_drop_within(ctx->au, 0, elem_start,
						     elem_start + elem_bits);
			if (entry->pos_union_steps)
				apply_union_steps(ctx->au,
						  entry->pos_union_steps,
						  delta, ctx->root_target_start,
						  ctx->root_target_end, found,
						  inactive_union);
		}
		if (ctx->recurse) {
			struct expression *res = resolve_constexpr_subobject(
				entry->init_expr, (unsigned int)sub,
				ctx->target);

			if (res) {
				*found = res;
				*inactive_union = false;
				return true;
			}
		}
		if (sub == 0 && entry->ctype->bit_offset == 0 &&
		    elem_bits == ctx->bit_size)
			*found = entry->init_expr;
		else
			*found = entry;
		*inactive_union = false;
		return true;
	}
	return false;
}

/*
 * Look up the initializer entry covering [@offset, @offset + @bit_size / 8).
 * When entries overlap, sort_and_verify_initializer() preserves specification
 * order in expr_list and sets init_unsorted, so returning the last overlapping
 * entry implements C11 6.7.9p19 (the last-specified initializer wins).
 */
static struct expression *
lookup_initializer_offset_rec(struct expression *value, unsigned int offset,
			      const struct init_lookup_ctx *ctx,
			      bool *inactive_union, unsigned int delta)
{
	unsigned long long target_start =
		bytes_to_bits((unsigned long long)offset);
	unsigned long long target_end = target_start + ctx->bit_size;
	struct symbol *vbase = value->ctype && value->ctype->type == SYM_NODE ?
			       value->ctype->ctype.base_type : value->ctype;
	bool is_union = vbase && vbase->type == SYM_UNION;
	struct expression *found = NULL;
	struct expression *entry;

	if (!ctx->bit_size)
		return NULL;

	FOR_EACH_PTR(value->expr_list, entry) {
		if (entry->type == EXPR_INITIALIZER) {
			unsigned long long e_start, e_bits, e_end;

			e_bits = (entry->ctype && entry->ctype->bit_size > 0) ?
				 (unsigned long long)entry->ctype->bit_size : 0;
			if (!e_bits) {
				if (entry->init_union_steps)
					apply_union_steps(
						ctx->au,
						entry->init_union_steps, delta,
						ctx->root_target_start,
						ctx->root_target_end, &found,
						inactive_union);
				continue;
			}
			e_start = bytes_to_bits((unsigned long long)entry->init_base_offset);
			e_end = e_start + e_bits;
			if (e_end <= target_start) {
				if (entry->init_union_steps)
					apply_union_steps(
						ctx->au,
						entry->init_union_steps, delta,
						ctx->root_target_start,
						ctx->root_target_end, &found,
						inactive_union);
				continue;
			}
			if (e_start >= target_end) {
				if (entry->init_union_steps)
					apply_union_steps(
						ctx->au,
						entry->init_union_steps, delta,
						ctx->root_target_start,
						ctx->root_target_end, &found,
						inactive_union);
				if (!is_union && !value->init_unsorted &&
				    !entry_has_union_steps(entry))
					break;
				continue;
			}
			if (ctx->recurse) {
				bool sub_inactive = false;
				struct expression *sub;

				if (e_start <= target_start && e_end >= target_end)
					active_union_set_drop_within(
						ctx->au, 0,
						bytes_to_bits((unsigned long long)delta) + e_start,
						bytes_to_bits((unsigned long long)delta) + e_end);
				if (entry->init_union_steps)
					apply_union_steps(
						ctx->au,
						entry->init_union_steps, delta,
						ctx->root_target_start,
						ctx->root_target_end, &found,
						inactive_union);
				sub = lookup_initializer_offset_rec(
					entry, offset, ctx, &sub_inactive,
					delta);
				if (sub) {
					found = sub;
					*inactive_union = false;
				} else if (sub_inactive) {
					found = NULL;
					*inactive_union = true;
				} else if (e_start <= target_start && e_end >= target_end) {
					found = NULL;
					*inactive_union = false;
				} else {
					found = entry;
					*inactive_union = false;
				}
			} else {
				if (e_start <= target_start && e_end >= target_end)
					active_union_set_drop_within(
						ctx->au, 0,
						bytes_to_bits((unsigned long long)delta) + e_start,
						bytes_to_bits((unsigned long long)delta) + e_end);
				if (entry->init_union_steps)
					apply_union_steps(
						ctx->au,
						entry->init_union_steps, delta,
						ctx->root_target_start,
						ctx->root_target_end, &found,
						inactive_union);
				found = entry;
				*inactive_union = false;
			}
			continue;
		}
		if (entry->type != EXPR_POS) {
			unsigned long long e_bits = (entry->ctype && entry->ctype->bit_size > 0) ?
						    (unsigned long long)entry->ctype->bit_size : 0;
			if (target_start == 0 || target_start < e_bits) {
				if (e_bits >= target_end && is_aggregate_type(entry->ctype))
					active_union_set_drop_within(
						ctx->au, 0,
						bytes_to_bits((unsigned long long)delta),
						bytes_to_bits((unsigned long long)delta) + e_bits);
				if (ctx->recurse && e_bits >= target_end) {
					struct expression *sub =
						resolve_constexpr_subobject(
							entry, offset,
							ctx->target);

					if (sub) {
						found = sub;
						*inactive_union = false;
						continue;
					}
				}
				found = entry;
				*inactive_union = false;
			}
			continue;
		}
		if (!lookup_pos_entry(entry, offset, ctx, &found,
				      inactive_union, delta)) {
			if (!is_union && !value->init_unsorted &&
			    !entry_has_union_steps(entry) &&
			    entry->ctype && entry->ctype->bit_size > 0 &&
			    bytes_to_bits((unsigned long long)entry->init_offset) >= target_end)
				break;
		}
	} END_FOR_EACH_PTR(entry);

	{
		unsigned int i;
		unsigned long long self_start = bytes_to_bits((unsigned long long)(delta + value->init_base_offset));
		unsigned long long self_end = (value->ctype && value->ctype->bit_size > 0) ?
					      self_start + (unsigned long long)value->ctype->bit_size : 0;

		for (i = 0; i < ctx->au->nr; i++) {
			struct symbol *um = ctx->au->items[i].member;
			unsigned long long u_start, u_end;

			if (!um || um->bit_size < 0)
				continue;
			u_start = bytes_to_bits(
				(unsigned long long)ctx->au->items[i].offset);
			if (self_end && (u_start < self_start || u_start >= self_end))
				continue;
			u_end = u_start + (unsigned long long)um->bit_size;
			if (ctx->root_target_start < u_start ||
			    ctx->root_target_end > u_end) {
				*inactive_union = true;
				return NULL;
			}
		}
	}
	return found;
}

static struct expression *lookup_initializer_offset(struct symbol *sym,
						    struct expression *value,
						    unsigned int offset,
						    struct symbol *target,
						    bool recurse)
{
	struct active_union_set au;
	struct init_lookup_ctx ctx;
	struct expression *res;
	unsigned int bit_size = target->bit_size;
	unsigned long long target_start =
		bytes_to_bits((unsigned long long)offset);
	bool inactive_union = false;

	active_union_set_init(&au);
	ctx.target = target;
	ctx.bit_size = bit_size;
	ctx.recurse = recurse;
	ctx.au = &au;
	ctx.root_target_start = target_start;
	ctx.root_target_end = target_start + bit_size;
	res = lookup_initializer_offset_rec(value, offset, &ctx,
					    &inactive_union, 0);
	if (!res && !inactive_union)
		res = default_initializer(sym, offset, target, &au);
	active_union_set_free(&au);
	return res;
}

/*
 * Look up a trustable initializer value at the requested offset.
 *
 * Return NULL if no such value can be found or statically trusted.
 */
static struct expression *probe_symbol_initializer(struct symbol *sym,
						   struct expression *value)
{
	const int saved_override = silent_override;
	const int saved_conservative = conservative;
	struct expression *probe = clone_probe_expr(value);

	if (!probe)
		return NULL;
	sym->expanding = 1;
	conservative = 1;
	silent_override = 1;
	suppress_warnings++;
	expand_expression(probe);
	suppress_warnings--;
	silent_override = saved_override;
	conservative = saved_conservative;
	sym->expanding = 0;
	return probe;
}

static struct expression *constant_symbol_value(struct symbol *sym, int offset,
						struct symbol *target)
{
	struct expression *value;
	unsigned int bit_size = target && target->bit_size > 0 ? target->bit_size : 0;

	if (offset < 0 || !bit_size || sym->expanding)
		return NULL;
	if (sym->ctype.modifiers & (MOD_VOLATILE | MOD_WEAK))
		return NULL;
	if ((sym->ctype.modifiers & MOD_ACCESS) &&
	    !(sym->ctype.modifiers & MOD_CONSTEXPR))
		return NULL;
	if (!(sym->ctype.modifiers & (MOD_CONST | MOD_CONSTEXPR)) &&
	    !sym->string && sym->ident) {
		if (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC))
			return NULL;
		if (conservative_const_only) {
			if (sym->initializer)
				conservative_const_blocked = true;
			return NULL;
		}
	}
	value = sym->initializer;
	if (!value)
		return NULL;
	/* Tag definitions may change the value of cached initializers. */
	if (sym->probe_init_gen != tag_def_gen) {
		sym->probe_initializer = NULL;
		sym->folded_initializer = NULL;
		sym->probe_init_gen = tag_def_gen;
	}
	/*
	 * Expanding the initializer in place from an unevaluated context would
	 * freeze its value, e.g. before a tag definition. Probe a clone of the
	 * initializer instead.
	 */
	if (unevaluated_expr_depth && !conservative && sym->init_expanded < 2) {
		conservative = 1;
		value = constant_symbol_value(sym, offset, target);
		conservative = 0;
		return value;
	}
	if (conservative_const_only) {
		if (sym->init_expanded < 2 ||
		    (fold_wide_neg_cast && sym->init_has_wide_cast)) {
			value = probe_symbol_initializer(sym, value);
			if (!value)
				return NULL;
		}
	} else if (conservative && sym->init_expanded < 2) {
		struct expression **cache = fold_wide_neg_cast ?
			&sym->folded_initializer : &sym->probe_initializer;

		if (!*cache) {
			*cache = probe_symbol_initializer(sym, value);
			if (!*cache)
				return NULL;
		}
		value = *cache;
	} else {
		expand_symbol_initializer(sym);
		if (sym->init_has_wide_cast)
			saw_wide_neg_cast = 1;
		if (fold_wide_neg_cast && sym->init_has_wide_cast) {
			if (!sym->folded_initializer) {
				sym->folded_initializer =
					probe_symbol_initializer(sym, value);
				if (!sym->folded_initializer)
					return NULL;
			}
			value = sym->folded_initializer;
		}
	}
	{
		struct expression *sub;

		sym->expanding = 1;
		sub = resolve_constexpr_subobject(value, (unsigned int)offset,
						  target);
		sym->expanding = 0;
		if (sub)
			return sub;
	}
	if (value->type == EXPR_INITIALIZER) {
		bool recurse = (sym->ctype.modifiers & (MOD_CONST | MOD_CONSTEXPR)) != 0;

		sym->expanding = 1;
		value = lookup_initializer_offset(sym, value, offset, target,
						  recurse);
		sym->expanding = 0;
	} else if (offset != 0 || sym->bit_size < 0 ||
		   bit_size > (unsigned int)sym->bit_size) {
		return NULL;
	}
	return value;
}

static struct symbol *extract_deref_symbol_offset(struct expression *unop,
						  long long *offset_out,
						  bool *bad_offset_out)
{
	long long offset = 0;
	bool bad_offset = false;

	for (;;) {
		struct expression *right;
		long long step = 0;

		while (unop && unop->type == EXPR_PREOP && unop->op == '(')
			unop = unop->unop;
		if (!unop || unop->type != EXPR_BINOP ||
		    (unop->op != '+' && unop->op != '-'))
			break;
		right = unop->right;
		if (right->type != EXPR_VALUE)
			break;
		if (right->ctype && is_signed_type(right->ctype)) {
			int width = effective_int_width(right->ctype);

			if (width > 64) {
				unsigned long long hi =
					(right->value_neg && !right->value_hi) ?
					~0ULL : right->value_hi;
				bool fits;

				if (width < 128)
					hi = (unsigned long long)bits_extend(
						(long long)hi, width - 64, true);
				fits = (!hi &&
					right->value <= (unsigned long long)LLONG_MAX) ||
				       (hi == ~0ULL &&
					right->value >= (unsigned long long)LLONG_MIN);
				if (!fits)
					bad_offset = true;
				else
					step = (long long)right->value;
			} else if (width > 0) {
				step = bits_extend(right->value, width, true);
			}
		} else {
			if (right->value_hi != 0 ||
			    right->value > (unsigned long long)LLONG_MAX)
				bad_offset = true;
			else
				step = (long long)right->value;
		}
		if (!bad_offset && unop->op == '-') {
			if (step == LLONG_MIN)
				bad_offset = true;
			else
				step = -step;
		}
		if (!bad_offset &&
		    ((step > 0 && offset > LLONG_MAX - step) ||
		     (step < 0 && offset < LLONG_MIN - step)))
			bad_offset = true;
		else if (!bad_offset)
			offset += step;
		unop = unop->left;
	}
	if (!unop || unop->type != EXPR_SYMBOL)
		return NULL;
	*offset_out = offset;
	*bad_offset_out = bad_offset;
	return unop->symbol;
}

static struct expression *
resolve_constexpr_subobject(struct expression *expr, unsigned int rel_offset,
			    struct symbol *target)
{
	struct symbol *sym;
	long long base_offset = 0;
	unsigned long long total_offset;
	bool bad_offset = false;

	while (expr && expr->type == EXPR_PREOP && expr->op == '(')
		expr = expr->unop;
	if (!expr || expr->type != EXPR_PREOP || expr->op != '*')
		return NULL;
	sym = extract_deref_symbol_offset(expr->unop, &base_offset,
					  &bad_offset);
	if (!sym || bad_offset || !(sym->ctype.modifiers & MOD_CONSTEXPR) ||
	    sym->expanding || base_offset < 0)
		return NULL;
	total_offset = (unsigned long long)base_offset + rel_offset;
	if (total_offset > (unsigned long long)(INT_MAX / bits_in_char))
		return NULL;
	return constant_symbol_value(sym, (int)total_offset, target);
}

static int expand_dereference(struct expression *expr)
{
	struct expression *unop = expr->unop;
	long long offset = 0;
	bool bad_offset = false;
	struct symbol *sym;

	expand_expression(unop);

	/*
	 * NOTE! We get a bogus warning right now for some special
	 * cases: apparently I've screwed up the optimization of
	 * a zero-offset dereference, and the ctype is wrong.
	 *
	 * Leave the warning in anyway, since this is also a good
	 * test for me to get the type evaluation right..
	 */
	if (expr->ctype->ctype.modifiers & MOD_NODEREF)
		warning(unop->pos, "dereference of noderef expression");
	if (expr->ctype->ctype.modifiers & MOD_VOLATILE)
		return SIDE_EFFECTS;

	/*
	 * Is it "symbol" or "symbol + offset"?
	 */
	sym = extract_deref_symbol_offset(unop, &offset, &bad_offset);
	if (sym) {
		struct symbol *ctype = expr->ctype;
		struct expression *value =
			(!bad_offset && offset >= 0 &&
			 offset <= INT_MAX / bits_in_char &&
			 ctype && ctype->bit_size > 0) ?
			constant_symbol_value(sym, (int)offset, ctype) : NULL;

		/* Const symbol with a constant initializer? */
		if (value && value->ctype) {
			if (ctype->bit_size != value->ctype->bit_size ||
			    effective_int_width(ctype) != effective_int_width(value->ctype))
				return UNSAFE;
			if (value->type == EXPR_VALUE) {
				int w = effective_int_width(ctype);

				if (!is_integral_type(ctype))
					return UNSAFE;
				if (is_bitfield_type(ctype) || is_bitfield_type(value->ctype))
					return UNSAFE;
				if (w <= 0)
					return UNSAFE;
				if (is_bool_value_type(ctype) &&
				    (value->value_hi || value->value > 1))
					return UNSAFE;
				if (w > 64) {
#ifdef __SIZEOF_INT128__
					unsigned __int128 uval = get_uint128(value);
					expr_set_value(expr, 0);
					set_int128_value(expr, ctype, uval);
#else
					return UNSAFE;
#endif
				} else {
					expr_set_value(expr,
						       value->value & bits_mask(w));
				}
				if (sym->ctype.modifiers & MOD_CONSTEXPR)
					expr->flags = is_int_or_restricted_type(ctype) ? CEF_SET_ICE : CEF_ADDR;
				return 0;
			} else if (value->type == EXPR_FVALUE) {
				if (!same_float_format(ctype, value->ctype))
					return UNSAFE;
				if (value->fvalue_b128)
					expr_set_fvalue_b128(expr,
							     value->fvalue_b128_hi,
							     value->fvalue_b128_lo,
							     value->fvalue);
				else if (value->fvalue_dd)
					expr_set_fvalue_dd(
							expr,
							value->fvalue_b128_hi,
							value->fvalue_b128_lo,
							value->fvalue);
				else
					expr_set_fvalue(expr, value->fvalue);
				if (sym->ctype.modifiers & MOD_CONSTEXPR)
					expr->flags = CEF_SET_FLOAT;
				return 0;
			}
		}

		/* Direct symbol dereference? Cheap and safe */
		return (sym->ctype.modifiers & (MOD_STATIC | MOD_EXTERN)) ? 2 : 1;
	}

	return UNSAFE;
}

/*
 * We want to do certain trivial constant simplifications
 * early at the type evaluation stage, because those can
 * depend on specific constants (ie ~0 is ok for restricted
 * types).
 *
 * Return >0 for successful simplification, 0 for none,
 * and <0 for "not simplified due to overflow".
 */
int early_simplify_preop(struct expression *expr)
{
	struct expression *op = expr->unop;
	unsigned long long v, mask;
	int bits, raw_bits;

	if (op->type != EXPR_VALUE)
		return 0;

	raw_bits = effective_int_width(expr->ctype);
	if (raw_bits <= 0)
		return 0;
	if (expr->op == '!') {
		int op_bits = effective_int_width(op->ctype);

		if (op_bits > 64) {
#ifdef __SIZEOF_INT128__
			expr->value = (get_uint128(op) == 0);
#else
			expr->value = (op->value == 0 && op->value_hi == 0);
#endif
		} else {
			expr->value = !op->value;
		}
		expr->value_hi = 0;
		expr->value_neg = 0;
		expr->type = EXPR_VALUE;
		expr->taint = op->taint;
		return 1;
	}
	if (raw_bits > 64) {
#ifdef __SIZEOF_INT128__
		unsigned __int128 u = get_uint128(op);

		switch (expr->op) {
		case '+':
			break;
		case '-':
			if (is_signed_type(expr->ctype)) {
				unsigned __int128 mask =
					raw_bits >= 128 ?
						~(unsigned __int128)0 :
						(((unsigned __int128)1 <<
						  raw_bits) -
						 1);
				unsigned __int128 sign =
					(unsigned __int128)1 << (raw_bits - 1);

				if ((u & mask) == sign)
					return -1;
			}
			u = -u;
			break;
		case '~':
			u = ~u;
			break;
		default:
			return 0;
		}
		if (!store_int128(expr, expr->ctype, u))
			return 0;
		expr->type = EXPR_VALUE;
		expr->taint = op->taint;
		return 1;
#else
		return 0;
#endif
	}
	bits = clamp_mask_bits(raw_bits);
	mask = sign_bit(bits);
	v = op->value;
	switch (expr->op) {
	case '+': break;
	case '-':
		if (v == mask && is_signed_type(expr->ctype))
			return -1;
		v = -v;
		break;
	case '~': v = ~v; break;
	default: return 0;
	}
	mask = bits_mask(bits);
	expr->value = v & mask;
	expr->value_hi = 0;
	expr->value_neg = 0;
	expr->type = EXPR_VALUE;
	expr->taint = op->taint;
	return 1;
}

static int simplify_preop(struct expression *expr)
{
	int simplified = early_simplify_preop(expr);

	if (simplified < 0) {
		if (!conservative)
			warning(expr->pos, "constant integer operation overflow");
		simplified = 0;
	}
	return simplified;
}

static int simplify_float_preop(struct expression *expr)
{
	struct expression *op = expr->unop;
	long double v;

	if (op->type != EXPR_FVALUE)
		return 0;
	v = op->fvalue;
	switch (expr->op) {
	case '+': break;
	case '-': v = -v; break;
	case '!':
		expr_set_value(expr, fvalue_is_zero(op));
		expr->taint = op->taint;
		propagate_non_ice(expr, op);
		return 1;
	default: return 0;
	}
	if (op->fvalue_b128) {
		unsigned long long hi = op->fvalue_b128_hi;
		unsigned long long lo = op->fvalue_b128_lo;

		if (expr->op == '-')
			hi ^= 1ULL << 63;
		expr_set_fvalue_b128(expr, hi, lo, v);
	} else if (op->fvalue_dd) {
		unsigned long long hi = op->fvalue_b128_hi;
		unsigned long long lo = op->fvalue_b128_lo;

		if (expr->op == '-')
			negate_ibm_dd(&hi, &lo);
		expr_set_fvalue_dd(expr, hi, lo, v);
	} else {
		expr_set_fvalue(expr, v);
	}
	expr->taint = op->taint;
	return 1;
}

/*
 * Unary post-ops: x++ and x--
 */
static int expand_postop(struct expression *expr)
{
	expand_expression(expr->unop);
	return SIDE_EFFECTS;
}

static int expand_preop(struct expression *expr)
{
	int cost;

	switch (expr->op) {
	case '*':
		return expand_dereference(expr);

	case '&':
		return expand_addressof(expr);

	case SPECIAL_INCREMENT:
	case SPECIAL_DECREMENT:
		/*
		 * From a type evaluation standpoint the preops are
		 * the same as the postops
		 */
		return expand_postop(expr);

	default:
		break;
	}
	cost = expand_expression(expr->unop);

	if (simplify_preop(expr))
		return 0;
	if (simplify_float_preop(expr))
		return 0;
	return cost + 1;
}

static int expand_arguments(struct expression_list *head)
{
	int cost = 0;
	struct expression *expr;

	FOR_EACH_PTR (head, expr) {
		cost += expand_expression(expr);
	} END_FOR_EACH_PTR(expr);
	return cost;
}

static bool is_inline_arg_expr(const struct expression *expr)
{
	if (!expr)
		return false;
	if (expr->type == EXPR_PREOP && expr->op == '*')
		expr = expr->unop;
	return expr->type == EXPR_SYMBOL && expr->symbol &&
	       expr->symbol->inline_arg;
}

static int expand_cast(struct expression *expr)
{
	int cost;
	int saved_wide = saw_wide_neg_cast;
	int target_wide;
	struct expression *target = expr->cast_expression;
	bool suppress_inline_cast =
		(expr->type == EXPR_CAST || expr->type == EXPR_FORCE_CAST) &&
		is_inline_arg_expr(target);

	saw_wide_neg_cast = 0;
	cost = expand_expression(target);
	target_wide = saw_wide_neg_cast;
	saw_wide_neg_cast |= saved_wide;

	/* Simplify normal integer casts.. */
	if (target->type == EXPR_VALUE || target->type == EXPR_FVALUE) {
		int saved_wct = Wcast_truncate;

		if (!fold_wide_neg_cast && target->type == EXPR_VALUE &&
		    effective_int_width(expr->ctype) > 64 &&
		    !is_signed_type(expr->ctype) &&
		    expr_is_neg_int(target)) {
			if (Wcast_truncate && !conservative &&
			    !suppress_inline_cast) {
				struct expression tmp = *expr;
				fold_wide_neg_cast = 1;
				cast_value(&tmp, expr->ctype, target);
				fold_wide_neg_cast = 0;
			}
			saw_wide_neg_cast = 1;
			return cost + 1;
		}
		if (suppress_inline_cast)
			Wcast_truncate = 0;
		cast_value(expr, expr->ctype, target);
		Wcast_truncate = saved_wct;
		if (expr->type == EXPR_VALUE || expr->type == EXPR_FVALUE)
			return 0;
	} else if (Wcast_truncate && !conservative && !suppress_inline_cast &&
		   !fold_wide_neg_cast && target_wide) {
		struct expression *probe = clone_probe_expr(target);

		if (probe) {
			struct expression tmp = *expr;

			probe->pos = target->pos;
			fold_wide_neg_cast = 1;
			suppress_warnings++;
			expand_expression(probe);
			suppress_warnings--;
			if (probe->type == EXPR_VALUE)
				cast_value(&tmp, expr->ctype, probe);
			fold_wide_neg_cast = 0;
		}
	}
	return cost + 1;
}

/*
 * Whether @sym is a declaration without 'inline' of a static function that
 * has an inline definition, e.g. 'static int f(void);' following
 * 'static inline int f(void) { ... }'. Such a function is an inline function
 * too and calls through @sym may be inlined.
 */
static bool is_static_inline_redecl(struct symbol *sym)
{
	struct symbol *def;

	if (!(sym->ctype.modifiers & MOD_STATIC))
		return false;
	def = current_tu_definition(sym);
	return def && def != sym && !in_earlier_translation_unit(def) &&
	       (def->ctype.modifiers & MOD_INLINE) &&
	       (def->ctype.modifiers & MOD_STATIC);
}

/*
 * expand a call expression with a symbol. This
 * should expand builtins.
 */
static unsigned int dead_arm_depth;

static void mark_mode2_const_inline_args(struct statement *stmt)
{
	struct symbol *a;

	if (!stmt || stmt->type != STMT_COMPOUND ||
	    !stmt->args || stmt->args->type != STMT_DECLARATION)
		return;
	FOR_EACH_PTR(stmt->args->declaration, a) {
		if (a && !(a->ctype.modifiers &
			   (MOD_ACCESS | MOD_VOLATILE | MOD_WEAK)))
			a->ctype.modifiers |= MOD_CONST;
	} END_FOR_EACH_PTR(a);
}

static int expand_symbol_call(struct expression *expr, int cost)
{
	struct expression *fn = expr->fn;
	struct symbol *ctype = fn->ctype;

	expand_expression(fn);

	if (fn->type != EXPR_PREOP)
		return SIDE_EFFECTS;

	if (conservative_const_only != 1 && conservative_const_only != 3 &&
	    (conservative_const_only == 2 || !suppress_errors) &&
	    ((ctype->ctype.modifiers & MOD_INLINE) ||
	     is_static_inline_redecl(ctype))) {
		struct symbol *def;
		bool probe_only = conservative_const_only == 2 ||
				  dead_arm_depth || expand_uneval_depth;

		def = current_tu_definition(ctype);
		if (!def)
			def = ctype;
		if (conservative_const_only == 2) {
			struct symbol *arg;

			if (!def->examined || def->needs_reexam ||
			    (def->ctype.base_type &&
			     (!def->ctype.base_type->examined ||
			      def->ctype.base_type->needs_reexam)))
				return SIDE_EFFECTS;
			if (def->ctype.base_type &&
			    def->ctype.base_type->type == SYM_FN) {
				FOR_EACH_PTR(def->ctype.base_type->arguments, arg) {
					if (!arg->examined || arg->needs_reexam)
						return SIDE_EFFECTS;
				} END_FOR_EACH_PTR(arg);
			}
		}
		if (!in_preamble(def) || probe_only) {
			struct access_frame_state saved;
			int ok;

			if (!probe_only && in_preamble(ctype))
				record_call_frames(ctype);
			isolate_access_frames(&saved);
			if (dead_arm_depth)
				suppress_warnings++;
			if (probe_only)
				expand_uneval_depth++;
			ok = inline_function(expr, def);
			if (ok && conservative_const_only == 2) {
				struct expression *cloned =
					clone_probe_expr_readonly(expr);

				if (cloned)
					expr->statement = cloned->statement;
				else
					ok = 0;
			}
			if (ok) {
				struct symbol *fn = def->ctype.base_type;
				struct symbol *curr = current_fn;
				unsigned int saved_expanding = fn->expanding;
				bool saved_blocked = conservative_const_blocked;

				fn->expanding = 1;
				current_fn = def;
				evaluate_statement(expr->statement);
				current_fn = curr;
				if (conservative_const_only == 2)
					mark_mode2_const_inline_args(expr->statement);

				cost = expand_expression(expr);
				if (conservative_const_only == 2)
					conservative_const_blocked = saved_blocked;
				fn->expanding = saved_expanding;
			}
			if (probe_only)
				expand_uneval_depth--;
			if (dead_arm_depth)
				suppress_warnings--;
			restore_access_frames(&saved);
			if (ok)
				return cost;
		} else if (inline_function(expr, def)) {
			struct access_frame eval_frame, call_frame;
			struct symbol *fn = def->ctype.base_type;
			struct symbol *curr = current_fn;
			unsigned int saved_expanding = fn->expanding;

			push_eval_access_frame(&eval_frame, def);
			push_eval_call_frame(&call_frame, def);
			fn->expanding = 1;
			current_fn = def;
			evaluate_statement(expr->statement);
			current_fn = curr;

			cost = expand_expression(expr);
			fn->expanding = saved_expanding;
			pop_eval_call_frame(&call_frame, def);
			pop_eval_access_frame(&eval_frame, def);
			return cost;
		}
		/*
		 * A recursive call of an inline function is not inlined.
		 * Make sure that an out-of-line copy of the function is
		 * emitted unless we are in an unevaluated expression or the
		 * definition is inline-only.
		 */
		if (!unevaluated_expr_depth && !probe_only &&
		    def->ctype.base_type->expanding &&
		    def->ctype.base_type->inline_stmt &&
		    !is_inline_only_in_current_tu(def))
			access_symbol(def);
	}

	if (ctype->op && ctype->op->expand)
		return ctype->op->expand(expr, cost);

	if (ctype->ctype.modifiers & (MOD_PURE | MOD_FCONST))
		return cost + 1;

	return SIDE_EFFECTS;
}

static int expand_call(struct expression *expr)
{
	int cost;
	struct symbol *sym;
	struct expression *fn = expr->fn;
	bool uneval;
	bool track_blocked;
	const bool saved_blocked = conservative_const_blocked;

	if (expr->raw_args && expr->raw_args_gen != tag_def_gen)
		reexamine_uneval_builtin_args(expr);
	sym = fn->ctype;
	uneval = is_uneval_builtin_call(expr);
	track_blocked = uneval || builtin_no_mode2_collapse(expr) != 0;
	if (uneval)
		unevaluated_expr_depth++;
	if (track_blocked)
		conservative_const_blocked = false;
	{
		int no_collapse = conservative_const_only == 2 ?
				  builtin_no_mode2_collapse(expr) : 0;

		if (no_collapse < 0)
			no_inline_const_collapse++;
		if (is_constant_p_call(expr)) {
			const int saved_fold = fold_wide_neg_cast;

			fold_wide_neg_cast = 1;
			cost = expand_arguments(expr->args);
			fold_wide_neg_cast = saved_fold;
		} else {
			cost = expand_arguments(expr->args);
		}
		if (no_collapse < 0)
			no_inline_const_collapse--;
	}
	if (uneval)
		unevaluated_expr_depth--;
	if (!sym) {
		if (track_blocked)
			conservative_const_blocked = saved_blocked;
		expression_error(expr, "function has no type");
		return SIDE_EFFECTS;
	}
	if (sym->type == SYM_NODE) {
		cost = expand_symbol_call(expr, cost);
		if (track_blocked)
			conservative_const_blocked = saved_blocked ||
				(expr->type == EXPR_CALL &&
				 conservative_const_blocked);
		return cost;
	}
	if (track_blocked)
		conservative_const_blocked = saved_blocked;

	/* e.g. f()(x), s.get()(x) or tbl[i](x) */
	expand_expression(fn);
	return SIDE_EFFECTS;
}

static int expand_expression_list(struct expression_list *list)
{
	int cost = 0;
	struct expression *expr;

	FOR_EACH_PTR(list, expr) {
		cost += expand_expression(expr);
	} END_FOR_EACH_PTR(expr);
	return cost;
}

/* 
 * We can simplify nested position expressions if
 * this is a simple (single) positional expression.
 */
static int expand_pos_expression(struct expression *expr)
{
	struct expression *nested = expr->init_expr;
	unsigned long offset = expr->init_offset;
	struct init_union_step *outer_steps = expr->pos_union_steps;
	int nr = expr->init_nr;

	if (nr == 1) {
		switch (nested->type) {
		case EXPR_POS: {
			struct init_union_step *inner_steps = nested->pos_union_steps;

			offset += nested->init_offset;
			*expr = *nested;
			expr->init_offset = offset;
			expr->pos_union_steps = concat_union_steps(outer_steps,
						clone_union_steps(inner_steps,
								  offset - nested->init_offset));
			nested = expr;
			break;
		}

		case EXPR_INITIALIZER: {
			struct init_union_step *inner_steps = nested->init_union_steps;
			struct expression *reuse = nested, *entry;

			*expr = *nested;
			expr->init_base_offset = offset;
			expr->init_union_steps = concat_union_steps(outer_steps,
						 clone_union_steps(inner_steps, offset));
			FOR_EACH_PTR(expr->expr_list, entry) {
				if (entry->type == EXPR_POS ||
				    entry->type == EXPR_INITIALIZER) {
					shift_init_entry_offsets(entry, offset);
				} else {
					if (!reuse) {
						/*
						 * This happens rarely, but it can happen
						 * with bitfields that are all at offset
						 * zero..
						 */
						reuse = alloc_expression(entry->pos, EXPR_POS);
					}
					reuse->type = EXPR_POS;
					reuse->ctype = entry->ctype;
					reuse->init_offset = offset;
					reuse->init_nr = 1;
					reuse->init_expr = entry;
					reuse->pos_union_steps = NULL;
					REPLACE_CURRENT_PTR(entry, reuse);
					reuse = NULL;
				}
			} END_FOR_EACH_PTR(entry);
			nested = expr;
			break;
		}

		default:
			break;
		}
	}
	return expand_expression(nested);
}

static unsigned long bit_offset(const struct expression *expr)
{
	unsigned long offset = 0;

	/*
	 * A nested initializer that is not wrapped in an EXPR_POS has been
	 * flattened by expand_pos_expression(): its entries carry offsets
	 * relative to the enclosing object, so use the offset of its first
	 * entry, or init_base_offset when the flattened initializer is empty.
	 * A nested initializer below an EXPR_POS starts at the offset of that
	 * EXPR_POS, even if its first member is not initialized.
	 */
	if (expr->type == EXPR_INITIALIZER) {
		struct expression *first = first_ptr_list((struct ptr_list *)expr->expr_list);
		if (first)
			return bit_offset(first);
		return bytes_to_bits(expr->init_base_offset);
	}
	while (expr->type == EXPR_POS) {
		offset += bytes_to_bits(expr->init_offset);
		expr = expr->init_expr;
	}
	if (expr && expr->ctype)
		offset += expr->ctype->bit_offset;
	return offset;
}

static unsigned long bit_range(const struct expression *expr)
{
	unsigned long range = 0;
	unsigned long size = 0;
	while (expr->type == EXPR_POS) {
		unsigned long nr = expr->init_nr;
		size = expr->ctype && expr->ctype->bit_size > 0 ?
		       expr->ctype->bit_size : 0;
		if (nr > 1) {
			size = array_element_offset(size, 1);
			range += (nr - 1) * size;
		}
		expr = expr->init_expr;
	}
	/* A zero-sized leaf (e.g. an empty struct) does not occupy any bits. */
	if (!size)
		return 0;
	range += size;
	return range;
}

struct init_bit_dim {
	unsigned int nr;
	unsigned long long stride;
};

struct init_bit_box {
	unsigned long long base;
	unsigned long long len;
	unsigned int ndims;
	struct init_bit_dim dims[8];
};

struct init_entry {
	struct expression *expr;
	unsigned long start;
	unsigned long end;
	unsigned int idx;
	bool strided;
	struct init_bit_box box;
};

static int compare_init_entries(const void *_a, const void *_b)
{
	const struct init_entry *a = _a;
	const struct init_entry *b = _b;

	if (a->start != b->start)
		return (a->start < b->start) ? -1 : 1;
	return (a->idx < b->idx) ? -1 : (a->idx > b->idx) ? 1 : 0;
}

/*
 * Check the entries of an initializer for overlap and sort them by offset when
 * they are disjoint.
 *
 * Checking overlaps on a sorted copy keeps runtime O(n log n) for out-of-order
 * initializers and O(n) for already-ordered initializers. When any two entries
 * overlap, leave expr_list in specification order and set init_unsorted so
 * that neither constant lookup nor linearization reorders an overriding entry
 * before the entry it overrides (C11 6.7.9p19), and without deleting entries
 * before their nested initializers and subexpressions are expanded.
 */
#define MAX_INIT_UNION_DIMS 8

struct init_union_dim {
	unsigned int nr;
	unsigned int stride;
};

struct init_union_box {
	unsigned long long base;
	unsigned int ndims;
	struct init_union_dim dims[MAX_INIT_UNION_DIMS];
};

struct seen_union_item {
	struct init_union_box box;
	struct symbol *union_type;
	struct symbol *member;
	unsigned int entry_idx;
};

struct seen_union_set {
	struct seen_union_item *items;
	unsigned int nr;
	unsigned int cap;
	struct seen_union_item inline_buf[8];
};

static void seen_union_set_init(struct seen_union_set *set)
{
	set->items = set->inline_buf;
	set->nr = 0;
	set->cap = ARRAY_SIZE(set->inline_buf);
}

static void seen_union_set_free(struct seen_union_set *set)
{
	if (set->items != set->inline_buf)
		free(set->items);
}

static void seen_union_set_push(struct seen_union_set *set,
				const struct init_union_box *box,
				struct symbol *union_type,
				struct symbol *member,
				unsigned int entry_idx)
{
	if (set->nr == set->cap) {
		unsigned int new_cap = set->cap * 2;
		struct seen_union_item *buf = xcalloc(new_cap, sizeof(*buf));

		memcpy(buf, set->items, set->nr * sizeof(*buf));
		if (set->items != set->inline_buf)
			free(set->items);
		set->items = buf;
		set->cap = new_cap;
	}
	set->items[set->nr].box = *box;
	set->items[set->nr].union_type = union_type;
	set->items[set->nr].member = member;
	set->items[set->nr].entry_idx = entry_idx;
	set->nr++;
}

static bool init_union_box_span(const struct init_union_box *b,
				unsigned long long *span_out,
				bool *hierarchical)
{
	unsigned long long span = 0;
	int i;

	*hierarchical = true;
	if (b->ndims > MAX_INIT_UNION_DIMS) {
		*hierarchical = false;
		return false;
	}
	for (i = (int)b->ndims - 1; i >= 0; i--) {
		unsigned int nr = b->dims[i].nr;
		unsigned int stride = b->dims[i].stride;
		unsigned long long step;

		if (nr < 2 || stride == 0) {
			*hierarchical = false;
			return false;
		}
		if (i + 1 < (int)b->ndims && stride <= b->dims[i + 1].stride)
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
	if (b->base > ~0ULL - span) {
		*hierarchical = false;
		return false;
	}
	*span_out = span;
	return true;
}

static bool init_union_boxes_intersect_rec(const struct init_union_box *a,
					   const struct init_union_box *b)
{
	unsigned long long a_span, b_span, r;
	bool a_hier, b_hier;
	unsigned int sA, sB, S, nA, nB;
	struct init_union_box a_sub, b_sub;
	long long q;

	if (!init_union_box_span(a, &a_span, &a_hier) ||
	    !init_union_box_span(b, &b_span, &b_hier))
		return true;
	if (a->base + a_span < b->base || b->base + b_span < a->base)
		return false;
	if (a->ndims == 0 && b->ndims == 0)
		return a->base == b->base;
	if (!a_hier || !b_hier)
		return true;

	sA = a->ndims > 0 ? a->dims[0].stride : 0;
	sB = b->ndims > 0 ? b->dims[0].stride : 0;
	S = sA >= sB ? sA : sB;

	if (sA == S) {
		unsigned int d;
		nA = a->dims[0].nr;
		a_sub.ndims = a->ndims - 1;
		for (d = 0; d < a_sub.ndims; d++)
			a_sub.dims[d] = a->dims[d + 1];
	} else {
		nA = 1;
		a_sub = *a;
	}
	a_sub.base = 0;

	if (sB == S) {
		unsigned int d;
		nB = b->dims[0].nr;
		b_sub.ndims = b->ndims - 1;
		for (d = 0; d < b_sub.ndims; d++)
			b_sub.dims[d] = b->dims[d + 1];
	} else {
		nB = 1;
		b_sub = *b;
	}
	b_sub.base = 0;

	if (!init_union_box_span(&a_sub, &a_span, &a_hier) ||
	    !init_union_box_span(&b_sub, &b_span, &b_hier) ||
	    a_span >= S || b_span >= S)
		return true;

	if (b->base >= a->base) {
		unsigned long long diff = b->base - a->base;
		q = (long long)(diff / S);
		r = diff % S;
	} else {
		unsigned long long diff = a->base - b->base;
		unsigned long long q_abs = (diff + S - 1) / S;
		q = -(long long)q_abs;
		r = q_abs * S - diff;
	}

	{
		unsigned long long i_lo = q > 0 ? (unsigned long long)q : 0;
		long long i_hi_b = (long long)nB + q;
		unsigned long long i_hi = i_hi_b <= 0 ? 0 :
			((unsigned long long)i_hi_b < nA ?
			 (unsigned long long)i_hi_b : nA);

		if (i_lo < i_hi) {
			a_sub.base = 0;
			b_sub.base = r;
			if (init_union_boxes_intersect_rec(&a_sub, &b_sub))
				return true;
		}
	}

	if (r > 0) {
		long long q1 = q + 1;
		unsigned long long i_lo = q1 > 0 ? (unsigned long long)q1 : 0;
		long long i_hi_b = (long long)nB + q1;
		unsigned long long i_hi = i_hi_b <= 0 ? 0 :
			((unsigned long long)i_hi_b < nA ?
			 (unsigned long long)i_hi_b : nA);

		if (i_lo < i_hi) {
			a_sub.base = S - r;
			b_sub.base = 0;
			if (init_union_boxes_intersect_rec(&a_sub, &b_sub))
				return true;
		}
	}

	return false;
}

static bool record_union_step_switch(struct seen_union_set *seen,
				     const struct init_union_step *steps,
				     const struct init_union_box *cur_box,
				     unsigned int entry_idx)
{
	for (; steps; steps = steps->next) {
		struct init_union_box b = *cur_box;
		unsigned int i;

		if (!steps->union_type)
			continue;
		b.base += steps->offset;
		for (i = 0; i < seen->nr; i++) {
			if (seen->items[i].entry_idx == entry_idx)
				continue;
			if (seen->items[i].union_type != steps->union_type)
				continue;
			if (seen->items[i].member == steps->member)
				continue;
			if (init_union_boxes_intersect_rec(&seen->items[i].box, &b))
				return true;
		}
		seen_union_set_push(seen, &b, steps->union_type,
				    steps->member, entry_idx);
	}
	return false;
}

static bool scan_entry_union_switches(struct seen_union_set *seen,
				      struct expression *e,
				      const struct init_union_box *cur_box,
				      unsigned int entry_idx)
{
	if (!e)
		return false;
	if (e->type == EXPR_INITIALIZER) {
		struct expression *sub;

		if (e->init_union_steps &&
		    record_union_step_switch(seen, e->init_union_steps,
					     cur_box, entry_idx))
			return true;
		FOR_EACH_PTR(e->expr_list, sub) {
			if (scan_entry_union_switches(seen, sub, cur_box,
						      entry_idx))
				return true;
		} END_FOR_EACH_PTR(sub);
		return false;
	}
	if (e->type == EXPR_POS) {
		struct init_union_box next_box = *cur_box;

		if (e->pos_union_steps &&
		    record_union_step_switch(seen, e->pos_union_steps,
					     cur_box, entry_idx))
			return true;
		next_box.base += e->init_offset;
		if (e->init_nr > 1 && e->ctype && e->ctype->bit_size > 0) {
			unsigned int stride = bits_to_bytes(e->ctype->bit_size);

			if (stride > 0) {
				if (next_box.ndims >= MAX_INIT_UNION_DIMS)
					return true;
				next_box.dims[next_box.ndims].nr = e->init_nr;
				next_box.dims[next_box.ndims].stride = stride;
				next_box.ndims++;
			}
		}
		if (e->init_expr &&
		    (e->init_expr->type == EXPR_POS ||
		     e->init_expr->type == EXPR_INITIALIZER))
			return scan_entry_union_switches(seen, e->init_expr,
							 &next_box, entry_idx);
	}
	return false;
}

static bool has_nested_union_switch(struct expression *init)
{
	struct seen_union_set seen;
	struct init_union_box root_box = { 0 };
	struct expression *e;
	unsigned int entry_idx = 0;
	bool switched = false;

	seen_union_set_init(&seen);
	FOR_EACH_PTR(init->expr_list, e) {
		if (scan_entry_union_switches(&seen, e, &root_box, entry_idx)) {
			switched = true;
			break;
		}
		entry_idx++;
	} END_FOR_EACH_PTR(e);
	seen_union_set_free(&seen);
	return switched;
}

static void init_entry_bounds(const struct expression *e,
			      unsigned long *start, unsigned long *end)
{
	if (e->type == EXPR_INITIALIZER) {
		unsigned long off = bytes_to_bits(e->init_base_offset);
		unsigned long sz = (e->ctype && e->ctype->bit_size > 0) ?
				   e->ctype->bit_size : 0;

		*start = off;
		*end = off + sz;
		return;
	}
	*start = bit_offset(e);
	*end = *start + bit_range(e);
}

static bool build_init_bit_box(const struct expression *e,
			       unsigned long start, unsigned long end,
			       struct init_bit_box *box)
{
	struct init_bit_dim raw[ARRAY_SIZE(box->dims)];
	unsigned int nraw = 0;
	unsigned long long leaf = 0;
	const struct expression *cur = e;

	box->base = start;
	box->len = end > start ? end - start : 0;
	box->ndims = 0;

	if (e->type != EXPR_POS)
		return false;

	while (cur->type == EXPR_POS) {
		unsigned long nr = cur->init_nr;
		unsigned long size = cur->ctype && cur->ctype->bit_size > 0 ?
				     cur->ctype->bit_size : 0;

		leaf = size;
		if (nr > 1 && size > 0) {
			unsigned long long stride = array_element_offset(size, 1);

			if (nraw >= ARRAY_SIZE(box->dims) || stride == 0)
				return false;
			leaf = stride;
			raw[nraw].nr = nr;
			raw[nraw].stride = stride;
			nraw++;
		}
		cur = cur->init_expr;
	}
	if (!nraw || !leaf)
		return false;

	while (nraw > 0 && leaf == raw[nraw - 1].stride) {
		unsigned long long nr = raw[nraw - 1].nr;

		if (leaf > ~0ULL / nr)
			return false;
		leaf *= nr;
		nraw--;
	}
	if (!nraw)
		return false;

	box->len = leaf;
	box->ndims = nraw;
	memcpy(box->dims, raw, nraw * sizeof(raw[0]));
	return true;
}

static bool init_bit_box_total(const struct init_bit_box *b,
			       unsigned long long *total_out,
			       bool *hierarchical)
{
	unsigned long long span = 0;
	int i;

	*hierarchical = true;
	if (!b->len || b->ndims > ARRAY_SIZE(b->dims)) {
		*hierarchical = false;
		return false;
	}
	for (i = (int)b->ndims - 1; i >= 0; i--) {
		unsigned int nr = b->dims[i].nr;
		unsigned long long stride = b->dims[i].stride;
		unsigned long long step;

		if (nr < 2 || stride == 0) {
			*hierarchical = false;
			return false;
		}
		if (i + 1 < (int)b->ndims && stride <= b->dims[i + 1].stride)
			*hierarchical = false;
		if (b->len > ~0ULL - span || span + b->len > stride)
			*hierarchical = false;
		step = (unsigned long long)(nr - 1) * stride;
		if (step / stride != nr - 1 || step > ~0ULL - span) {
			*hierarchical = false;
			return false;
		}
		span += step;
	}
	if (b->len > ~0ULL - span) {
		*hierarchical = false;
		return false;
	}
	span += b->len;
	if (b->base > ~0ULL - span) {
		*hierarchical = false;
		return false;
	}
	*total_out = span;
	return true;
}

static bool init_bit_boxes_intersect(const struct init_bit_box *a,
				     const struct init_bit_box *b)
{
	unsigned long long a_total, b_total, sA, sB, S, r;
	bool a_hier, b_hier, has0, has1;
	unsigned int nA, nB;
	struct init_bit_box a_sub, b_sub;

	if (!a->len || !b->len)
		return false;
	if (!init_bit_box_total(a, &a_total, &a_hier) ||
	    !init_bit_box_total(b, &b_total, &b_hier))
		return true;
	if (a->base + a_total <= b->base || b->base + b_total <= a->base)
		return false;
	if (a->ndims == 0 && b->ndims == 0)
		return true;
	if (!a_hier || !b_hier)
		return true;

	sA = a->ndims > 0 ? a->dims[0].stride : 0;
	sB = b->ndims > 0 ? b->dims[0].stride : 0;
	S = sA >= sB ? sA : sB;

	if (sA == S) {
		unsigned int d;

		nA = a->dims[0].nr;
		a_sub.ndims = a->ndims - 1;
		for (d = 0; d < a_sub.ndims; d++)
			a_sub.dims[d] = a->dims[d + 1];
	} else {
		nA = 1;
		a_sub = *a;
	}
	a_sub.base = 0;
	a_sub.len = a->len;

	if (sB == S) {
		unsigned int d;

		nB = b->dims[0].nr;
		b_sub.ndims = b->ndims - 1;
		for (d = 0; d < b_sub.ndims; d++)
			b_sub.dims[d] = b->dims[d + 1];
	} else {
		nB = 1;
		b_sub = *b;
	}
	b_sub.base = 0;
	b_sub.len = b->len;

	if (!init_bit_box_total(&a_sub, &a_total, &a_hier) ||
	    !init_bit_box_total(&b_sub, &b_total, &b_hier) ||
	    a_total > S || b_total > S)
		return true;

	if (b->base >= a->base) {
		unsigned long long diff = b->base - a->base;
		unsigned long long q = diff / S;

		r = diff % S;
		has0 = q < nA;
		has1 = r > 0 && q + 1 < nA;
	} else {
		unsigned long long diff = a->base - b->base;
		unsigned long long q_abs = (diff + S - 1) / S;

		r = q_abs * S - diff;
		has0 = q_abs < nB;
		has1 = r > 0 && q_abs <= nB;
	}

	if (has0) {
		a_sub.base = 0;
		b_sub.base = r;
		if (init_bit_boxes_intersect(&a_sub, &b_sub))
			return true;
	}
	if (has1) {
		a_sub.base = S - r;
		b_sub.base = 0;
		if (init_bit_boxes_intersect(&a_sub, &b_sub))
			return true;
	}
	return false;
}

static void sort_and_verify_initializer(struct expression *init)
{
	int n = ptr_list_size((struct ptr_list *)init->expr_list);
	unsigned long whole = init->ctype ? init->ctype->bit_size : 0;
	/*
	 * The entries of an array initializer that has been flattened into
	 * its enclosing object have offsets relative to that object.
	 */
	unsigned long base = init->ctype && is_array_type(init->ctype) ?
			     bytes_to_bits(init->init_base_offset) : 0;
	unsigned long max = 0, max_warn = 0;
	bool already_sorted = init->init_sorted != 0;
	bool ordered = true, has_overlap = false, warned = false;
	bool multi_union_member = false, has_strided = false;
	struct expression *a = NULL, *e;
	struct init_entry *arr;
	int *active = NULL;
	int n_active = 0;
	int i = 0;

	if (n <= 1)
		return;
	if (already_sorted && (silent_override || !Woverride_init))
		return;

	if (!already_sorted)
		multi_union_member = has_nested_union_switch(init);

	FOR_EACH_PTR(init->expr_list, e) {
		unsigned long off, end;

		if (!e->ctype || e->ctype->bit_size <= 0)
			continue;
		init_entry_bounds(e, &off, &end);
		if (off == end)
			continue;
		if (off < max) {
			ordered = false;
			break;
		}
		if (end > max)
			max = end;
	} END_FOR_EACH_PTR(e);
	if (ordered) {
		if (!already_sorted && multi_union_member)
			init->init_unsorted = 1;
		return;
	}

	arr = xcalloc(n, sizeof(*arr));

	FOR_EACH_PTR(init->expr_list, e) {
		unsigned long off, end;

		init_entry_bounds(e, &off, &end);
		arr[i].expr = e;
		arr[i].start = off;
		arr[i].end = end;
		arr[i].idx = i;
		if (e->ctype && e->ctype->bit_size > 0 && off < end) {
			arr[i].strided = build_init_bit_box(e, off, end,
							    &arr[i].box);
			if (arr[i].strided)
				has_strided = true;
		}
		i++;
	} END_FOR_EACH_PTR(e);

	qsort(arr, n, sizeof(*arr), compare_init_entries);

	if (has_strided && !silent_override && Woverride_init) {
		active = malloc((size_t)n * sizeof(*active));
		if (!active)
			die("out of memory");
	}

	max = 0;
	for (i = 0; i < n; i++) {
		unsigned long off, end;

		e = arr[i].expr;
		if (!e->ctype || e->ctype->bit_size <= 0)
			continue;
		off = arr[i].start;
		end = arr[i].end;
		if (off == end)
			continue;
		if (off < max)
			has_overlap = true;
		if (end > max)
			max = end;

		if (silent_override || !Woverride_init ||
		    (warned && !Woverride_init_all))
			continue;
		if (has_strided && active) {
			int k, w = 0;
			bool matched = false;

			for (k = 0; k < n_active; k++) {
				int j = active[k];

				if (arr[j].end <= off)
					continue;
				active[w++] = j;
				if (!matched &&
				    init_bit_boxes_intersect(&arr[j].box,
							     &arr[i].box)) {
					warning(arr[j].expr->pos,
						"Initializer entry defined twice");
					info(e->pos, "  also defined here");
					warned = true;
					matched = true;
				}
			}
			n_active = w;
			if (!a && !Woverride_init_whole_range &&
			    !arr[i].strided && off == base &&
			    end == base + whole) {
				continue;
			}
			active[n_active++] = i;
			a = e;
			continue;
		}
		if (a && off < max_warn) {
			warning(a->pos, "Initializer entry defined twice");
			info(e->pos, "  also defined here");
			warned = true;
			if (!Woverride_init_all)
				continue;
		}
		if (!a && !Woverride_init_whole_range) {
			// If first entry is the whole range, do not let
			// any warning about it (this allow to initialize
			// an array with some default value and then override
			// some specific entries).
			if (off == base && end == base + whole)
				continue;
		}
		if (end > max_warn) {
			max_warn = end;
			a = e;
		}
	}

	if (!already_sorted) {
		if (has_overlap || multi_union_member) {
			init->init_unsorted = 1;
		} else if (!init->init_unsorted) {
			i = 0;
			FOR_EACH_PTR(init->expr_list, e) {
				REPLACE_CURRENT_PTR(e, arr[i++].expr);
			} END_FOR_EACH_PTR(e);
		}
	}

	free(active);
	free(arr);
}

static const char *normalize_attr_name(const char *name)
{
	static char buf[64];
	size_t len;
	if (!name)
		return "";
	len = strlen(name);
	if (len >= 4 && name[0] == '_' && name[1] == '_' &&
	    name[len-1] == '_' && name[len-2] == '_') {
		if (len - 4 < sizeof(buf)) {
			memcpy(buf, name + 2, len - 4);
			buf[len - 4] = '\0';
			return buf;
		}
	}
	return name;
}

static bool is_fun_attr_name(const char *name)
{
	return !strcmp(name, "pure") || !strcmp(name, "reproducible") ||
	       !strcmp(name, "const") || !strcmp(name, "unsequenced") ||
	       !strcmp(name, "noreturn") || !strcmp(name, "_Noreturn") ||
	       !strcmp(name, "gnu_inline");
}

static bool check_symbol_has_attr(struct symbol *sym, const char *name, bool is_decl)
{
	if (!sym || !name)
		return false;

	if (!strcmp(name, "packed"))
		return sym->packed != 0;
	if (!strcmp(name, "aligned"))
		return (sym->ctype.modifiers & MOD_ALIGNED) != 0 ||
		       (sym->type == SYM_ARRAY &&
			(sym->has_aligned || sym->has_alignas));
	if (!strcmp(name, "weak"))
		return (sym->ctype.modifiers & MOD_WEAK) != 0;
	if (!strcmp(name, "pure") || !strcmp(name, "reproducible"))
		return (sym->ctype.modifiers & MOD_PURE) != 0;
	if (!strcmp(name, "unsequenced"))
		return (sym->ctype.modifiers & MOD_FCONST) != 0;
	if (!strcmp(name, "const")) {
		if (sym->ctype.modifiers & MOD_FCONST)
			return true;
		return is_decl && (sym->ctype.modifiers & MOD_CONST) != 0;
	}
	if (!strcmp(name, "noreturn") || !strcmp(name, "_Noreturn"))
		return (sym->ctype.modifiers & MOD_NORETURN) != 0;
	if (!strcmp(name, "noderef"))
		return (sym->ctype.modifiers & MOD_NODEREF) != 0;
	if (!strcmp(name, "unused") || !strcmp(name, "maybe_unused"))
		return (sym->ctype.modifiers & MOD_UNUSED) != 0;
	if (!strcmp(name, "externally_visible"))
		return (sym->ctype.modifiers & MOD_EXT_VISIBLE) != 0;
	if (!strcmp(name, "gnu_inline"))
		return (sym->ctype.modifiers & MOD_GNU_INLINE) != 0;
	if (!strcmp(name, "address_space"))
		return sym->ctype.as != NULL;
	if (!strcmp(name, "bitwise"))
		return (sym->ctype.modifiers & MOD_BITWISE) != 0 ||
		       sym->type == SYM_RESTRICT;
	if (!strcmp(name, "nocast"))
		return (sym->ctype.modifiers & MOD_NOCAST) != 0;
	if (!strcmp(name, "transparent_union"))
		return sym->transparent_union != 0;
	if (!strcmp(name, "designated_init"))
		return sym->designated_init != 0;
	if (!strcmp(name, "nonstring"))
		return (sym->ctype.modifiers & MOD_NONSTRING) != 0;

	return false;
}

static bool symbol_has_attr(struct symbol *sym, const char *attr_name,
			    bool is_decl)
{
	if (!sym)
		return false;
	if (sym->type == SYM_NODE && sym->ctype.base_type) {
		struct symbol *base = sym->ctype.base_type;
		if (check_symbol_has_attr(sym, attr_name, is_decl))
			return true;
		if (base->type != SYM_PTR)
			return check_symbol_has_attr(base, attr_name, false);
		if (base->ctype.base_type && is_fun_attr_name(attr_name)) {
			struct symbol *target = base->ctype.base_type;
			int depth = 0;

			while (target &&
			       (target->type == SYM_NODE ||
				target->type == SYM_TYPEOF ||
				target->type == SYM_TYPEOF_UNQUAL) &&
			       depth++ < 64) {
				if (!target->examined)
					examine_symbol_type(target);
				if (target->type == SYM_NODE)
					target = target->ctype.base_type;
				else
					break;
			}
			if (target && target->type == SYM_FN)
				return check_symbol_has_attr(base, attr_name, false);
		}
		return false;
	}
	return check_symbol_has_attr(sym, attr_name, is_decl);
}

static int expand_has_attribute(struct expression *expr)
{
	struct symbol *sym = expr->has_attr_sym;
	struct expression *sub = expr->has_attr_expr;
	struct ident *attr_id = expr->has_attr_ident;
	const char *attr_name = attr_id ? normalize_attr_name(show_ident(attr_id)) : "";
	bool has_attr = false;

	if (!sym && sub) {
		if (sub->type == EXPR_PREOP && sub->op == '*' &&
		    sub->unop && sub->unop->type == EXPR_SYMBOL &&
		    (sub->ctype == sub->unop->symbol ||
		     !is_array_type(sub->unop->symbol) ||
		     (sub->ctype && sub->ctype->type == SYM_NODE &&
		      sub->ctype->ctype.base_type ==
		      sub->unop->symbol->ctype.base_type)))
			sym = sub->unop->symbol;
		else if (sub->type == EXPR_SYMBOL)
			sym = sub->symbol;
		else if (sub->ctype)
			sym = sub->ctype;
	}

	has_attr = symbol_has_attr(sym, attr_name, expr->has_attr_decl);
	if (!has_attr && expr->has_attr_sym && sub && sub->ctype &&
	    sub->ctype != sym)
		has_attr = symbol_has_attr(sub->ctype, attr_name, false);

	expr_set_value(expr, has_attr ? 1 : 0);
	return 0;
}

static int expand_expression(struct expression *expr)
{
	if (!expr)
		return 0;
	if (!expr->ctype || expr->ctype == &bad_ctype)
		return UNSAFE;

	switch (expr->type) {
	case EXPR_VALUE:
	case EXPR_FVALUE:
	case EXPR_STRING:
		return 0;
	case EXPR_TYPE:
	case EXPR_SYMBOL:
		return expand_symbol_expression(expr);
	case EXPR_BINOP:
		return expand_binop(expr);

	case EXPR_LOGICAL:
		return expand_logical(expr);

	case EXPR_COMMA:
		return expand_comma(expr);

	case EXPR_COMPARE:
		return expand_compare(expr);

	case EXPR_ASSIGNMENT:
		return expand_assignment(expr);

	case EXPR_PREOP:
		return expand_preop(expr);

	case EXPR_POSTOP:
		return expand_postop(expr);

	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		return expand_cast(expr);

	case EXPR_CALL: {
		bool uneval = is_uneval_builtin_call(expr);
		int cost;

		if (uneval)
			expand_uneval_depth++;
		cost = expand_call(expr);
		if (uneval)
			expand_uneval_depth--;
		return cost;
	}

	case EXPR_DEREF:
		warning(expr->pos, "we should not have an EXPR_DEREF left at expansion time");
		return UNSAFE;

	case EXPR_SELECT:
	case EXPR_CONDITIONAL:
		return expand_conditional(expr);

	case EXPR_STATEMENT: {
		struct statement *stmt = expr->statement;
		int cost = expand_statement(stmt);

		if (stmt->type == STMT_EXPRESSION && stmt->expression)
			*expr = *stmt->expression;
		return cost;
	}

	case EXPR_LABEL:
		return 0;

	case EXPR_INITIALIZER:
		if (!expr->init_sorted ||
		    (!silent_override && !suppress_warnings &&
		     !expr->init_override_checked)) {
			sort_and_verify_initializer(expr);
			expr->init_sorted = 1;
			if (!silent_override && !suppress_warnings)
				expr->init_override_checked = 1;
		}
		return expand_expression_list(expr->expr_list);

	case EXPR_IDENTIFIER:
		return UNSAFE;

	case EXPR_INDEX:
		return UNSAFE;

	case EXPR_HAS_ATTRIBUTE:
		return expand_has_attribute(expr);

	case EXPR_SLICE:
		return expand_expression(expr->base) + 1;

	case EXPR_POS:
		return expand_pos_expression(expr);

	case EXPR_GENERIC:
	case EXPR_SIZEOF:
	case EXPR_PTRSIZEOF:
	case EXPR_ALIGNOF:
	case EXPR_OFFSETOF:
		expression_error(expr, "internal front-end error: sizeof in expansion?");
		return UNSAFE;
	}
	return SIDE_EFFECTS;
}

static void expand_const_expression(struct expression *expr, const char *where)
{
	if (expr) {
		const int saved_fold = fold_wide_neg_cast;

		fold_wide_neg_cast = 1;
		expand_expression(expr);
		fold_wide_neg_cast = saved_fold;
		if (expr->type != EXPR_VALUE) {
			expression_error(expr, "Expected constant expression in %s", where);
			expr->ctype = &int_ctype;
			expr_set_value(expr, 0);
		}
	}
}

static unsigned int expand_symbol_depth;

int expand_symbol(struct symbol *sym)
{
	int retval = 0;
	struct symbol *base_type;

	if (!sym)
		return 0;
	base_type = sym->ctype.base_type;
	if (!base_type)
		return 0;

	expand_symbol_depth++;
	if (sym->initializer && !sym->expanding)
		retval = expand_symbol_initializer(sym);
	expand_expression(sym->cleanup);
	/* expand the body of the symbol */
	if (base_type->type == SYM_FN) {
		if (sym->accessed && !base_type->stmt) {
			evaluate_late_inline_symbol(sym);
			base_type = sym->ctype.base_type;
		}
		if (base_type && base_type->type == SYM_FN && base_type->stmt) {
			unsigned int saved_expanding = base_type->expanding;
			if (in_preamble(sym) &&
			    !(sym->ctype.modifiers & MOD_STATIC) &&
			    (sym->extern_def ||
			     is_current_tu_promoted_extern_def(sym)))
				sym->preamble_extern_emitted = 1;
			base_type->expanding = 1;
			expand_statement(base_type->stmt);
			base_type->expanding = saved_expanding;
		}
	}
	expand_symbol_depth--;
	if (!expand_symbol_depth && late_replay_active &&
	    translation_unit_replayed_list)
		evaluate_late_replayed_symbols();
	return retval;
}

static void expand_return_expression(struct statement *stmt)
{
	expand_expression(stmt->expression);
}

static int expand_if_statement(struct statement *stmt)
{
	struct expression *expr = stmt->if_conditional;
	int cond = -1;
	bool dead_true, dead_false;

	if (!expr || !expr->ctype || expr->ctype == &bad_ctype)
		return UNSAFE;

	expand_expression(expr);
	cond = probe_const_truth(expr);
	dead_true = (cond == 0) && is_unreachable_branch_arm(stmt->if_true);
	dead_false = (cond == 1) && is_unreachable_branch_arm(stmt->if_false);

/* This is only valid if nobody jumps into the "dead" side */
#if 0
	/* Simplify constant conditionals without even evaluating the false side */
	if (expr->type == EXPR_VALUE) {
		struct statement *simple;
		simple = expr->value ? stmt->if_true : stmt->if_false;

		/* Nothing? */
		if (!simple) {
			stmt->type = STMT_NONE;
			return 0;
		}
		expand_statement(simple);
		*stmt = *simple;
		return SIDE_EFFECTS;
	}
#endif
	if (dead_true)
		dead_arm_depth++;
	expand_statement(stmt->if_true);
	if (dead_true)
		dead_arm_depth--;
	if (dead_false)
		dead_arm_depth++;
	expand_statement(stmt->if_false);
	if (dead_false)
		dead_arm_depth--;
	return SIDE_EFFECTS;
}

static int expand_asm_statement(struct statement *stmt)
{
	struct asm_operand *op;
	int cost = 0;

	FOR_EACH_PTR(stmt->asm_outputs, op) {
		cost += expand_expression(op->expr);
	} END_FOR_EACH_PTR(op);

	FOR_EACH_PTR(stmt->asm_inputs, op) {
		cost += expand_expression(op->expr);
	} END_FOR_EACH_PTR(op);

	return cost;
}

/*
 * Expanding a compound statement is really just
 * about adding up the costs of each individual
 * statement.
 *
 * We also collapse a simple compound statement:
 * this would trigger for simple inline functions,
 * except we would have to check the "return"
 * symbol usage. Next time.
 */
static int expand_compound(struct statement *stmt)
{
	struct statement *s, *last;
	int cost, statements, body_stmts = 0;

	if (stmt->ret)
		expand_symbol(stmt->ret);

	last = stmt->args;
	cost = expand_statement(last);
	statements = last != NULL;
	FOR_EACH_PTR(stmt->stmts, s) {
		statements++;
		body_stmts++;
		last = s;
		cost += expand_statement(s);
	} END_FOR_EACH_PTR(s);

	if (statements == 1 && !stmt->ret)
		*stmt = *last;
	else if (conservative_const_only == 2 && !no_inline_const_collapse &&
		 stmt->inline_fn &&
		 body_stmts == 1 && last && last->type == STMT_RETURN &&
		 last->ret_value && last->ret_value->type == EXPR_VALUE) {
		bool args_const = true;

		if (stmt->args && stmt->args->type == STMT_DECLARATION) {
			struct symbol *sym;

			FOR_EACH_PTR(stmt->args->declaration, sym) {
				if (sym->initializer &&
				    sym->initializer->type != EXPR_VALUE) {
					args_const = false;
					break;
				}
			} END_FOR_EACH_PTR(sym);
		} else if (stmt->args) {
			args_const = false;
		}
		if (args_const) {
			struct expression *val = alloc_expression(
				last->ret_value->pos, EXPR_VALUE);

			*val = *last->ret_value;
			val->flags &= ~CEF_ICE;
			stmt->type = STMT_EXPRESSION;
			stmt->expression = val;
			return cost;
		}
	}

	return cost;
}

static int expand_statement(struct statement *stmt)
{
	bool dead;
	int ret = SIDE_EFFECTS;

	if (!stmt)
		return 0;

	dead = stmt->dead_const_switch;
	if (dead)
		dead_arm_depth++;

	switch (stmt->type) {
	case STMT_DECLARATION: {
		struct symbol *sym;
		FOR_EACH_PTR(stmt->declaration, sym) {
			expand_symbol(sym);
		} END_FOR_EACH_PTR(sym);
		break;
	}

	case STMT_RETURN:
		expand_return_expression(stmt);
		break;

	case STMT_EXPRESSION:
		ret = expand_expression(stmt->expression);
		break;

	case STMT_COMPOUND:
		ret = expand_compound(stmt);
		break;

	case STMT_IF:
		ret = expand_if_statement(stmt);
		break;

	case STMT_ITERATOR: {
		struct symbol *sym;
		FOR_EACH_PTR(stmt->iterator_syms, sym) {
			expand_symbol(sym);
		} END_FOR_EACH_PTR(sym);
		expand_expression(stmt->iterator_pre_condition);
		expand_expression(stmt->iterator_post_condition);
		expand_statement(stmt->iterator_pre_statement);
		expand_statement(stmt->iterator_statement);
		expand_statement(stmt->iterator_post_statement);
		break;
	}

	case STMT_SWITCH:
		expand_expression(stmt->switch_expression);
		expand_statement(stmt->switch_statement);
		break;

	case STMT_CASE:
		expand_const_expression(stmt->case_expression, "case statement");
		expand_const_expression(stmt->case_to, "case statement");
		expand_statement(stmt->case_statement);
		break;

	case STMT_LABEL:
		expand_statement(stmt->label_statement);
		break;

	case STMT_GOTO:
		expand_expression(stmt->goto_expression);
		break;

	case STMT_NONE:
		break;
	case STMT_ASM:
		expand_asm_statement(stmt);
		break;
	case STMT_CONTEXT:
		expand_expression(stmt->expression);
		break;
	case STMT_RANGE:
		expand_expression(stmt->range_expression);
		expand_expression(stmt->range_low);
		expand_expression(stmt->range_high);
		break;
	}
	if (dead)
		dead_arm_depth--;
	return ret;
}

static inline int bad_integer_constant_expression(struct expression *expr)
{
	if (!(expr->flags & CEF_ICE))
		return 1;
	if (expr->taint & Taint_comma)
		return 1;
	return 0;
}

static long long __get_expression_value(struct expression *expr, int strict)
{
	long long value;
	unsigned long long mask;
	struct symbol *ctype;
	int bits;

	if (!expr)
		return 0;
	ctype = evaluate_expression(expr);
	if (!ctype) {
		expression_error(expr, "bad constant expression type");
		return 0;
	}
	{
		const int saved_fold = fold_wide_neg_cast;

		fold_wide_neg_cast = 1;
		expand_expression(expr);
		fold_wide_neg_cast = saved_fold;
	}
	if (expr->type != EXPR_VALUE) {
		if (strict != 2)
			expression_error(expr, "bad constant expression");
		return 0;
	}
	if ((strict == 1) && bad_integer_constant_expression(expr)) {
		expression_error(expr, "bad integer constant expression");
		return 0;
	}

	value = expr->value;
	if (effective_int_width(ctype) > 64) {
		unsigned long long hi = (expr->value_neg && !expr->value_hi) ?
					~0ULL : expr->value_hi;

		if (!expr->value_neg &&
		    (expr->value_hi || (expr->value & (1ULL << 63))))
			return LLONG_MAX;
		if (expr->value_neg &&
		    (hi != ~0ULL || !(expr->value & (1ULL << 63))))
			return LLONG_MIN;
		return value;
	}
	bits = clamp_mask_bits(effective_int_width(ctype));
	if (!bits)
		return value;
	mask = sign_bit(bits);

	if ((value & mask) && ctype && is_signed_type(ctype))
		value = value | mask | ~(mask - 1);
	return value;
}

long long get_expression_value(struct expression *expr)
{
	return __get_expression_value(expr, 0);
}

long long const_expression_value(struct expression *expr)
{
	return __get_expression_value(expr, 1);
}

long long get_expression_value_silent(struct expression *expr)
{

	return __get_expression_value(expr, 2);
}

/*
 * Like get_expression_value_silent() but expand @expr in conservative mode
 * such that the initializers of the symbols referenced by @expr are not
 * modified.
 */
long long get_expression_value_conservative(struct expression *expr)
{
	const int saved = conservative;
	const int saved_override = silent_override;
	long long value;

	conservative = 1;
	silent_override = 1;
	value = __get_expression_value(expr, 2);
	silent_override = saved_override;
	conservative = saved;
	return value;
}

static int expand_conservative_mode(struct expression *expr, int const_mode)
{
	const int saved = conservative;
	const int saved_const_only = conservative_const_only;
	const bool saved_const_blocked = conservative_const_blocked;
	const unsigned int saved_no_collapse = no_inline_const_collapse;
	const int saved_override = silent_override;
	const int saved_fold = fold_wide_neg_cast;
	int cost;

	conservative = 1;
	conservative_const_only = const_mode;
	conservative_const_blocked = false;
	no_inline_const_collapse = 0;
	silent_override = 1;
	fold_wide_neg_cast = 1;
	cost = expand_expression(expr);
	fold_wide_neg_cast = saved_fold;
	silent_override = saved_override;
	no_inline_const_collapse = saved_no_collapse;
	conservative_const_blocked = saved_const_blocked;
	conservative_const_only = saved_const_only;
	conservative = saved;
	return cost;
}

static int expand_conservative(struct expression *expr)
{
	return expand_conservative_mode(expr, false);
}

int expr_truth_value(struct expression *expr)
{
	struct symbol *ctype;

	if (!expr)
		return 0;

	ctype = evaluate_expression(expr);
	if (!ctype)
		return -1;

	if (expr->type != EXPR_VALUE && expr->type != EXPR_FVALUE) {
		expr = clone_probe_expr_readonly(expr);
		if (!expr)
			return -1;
		expand_conservative(expr);
	}

redo:
	switch (expr->type) {
	case EXPR_COMMA:
		expr = expr->right;
		goto redo;
	case EXPR_VALUE:
		return expr->value != 0 || expr->value_hi != 0;
	case EXPR_FVALUE:
		return !fvalue_is_zero(expr);
	default:
		return -1;
	}
}

int is_zero_constant(struct expression *expr)
{
	if (!expr)
		return 0;
	if (expr->type == EXPR_VALUE)
		return !expr->value && !expr->value_hi;
	expr = clone_probe_expr_readonly(expr);
	if (!expr)
		return 0;
	expand_conservative(expr);
	return expr->type == EXPR_VALUE && !expr->value && !expr->value_hi;
}

void expand_constexpr_initializer(struct expression *expr)
{
	struct expression *probe;

	if (!expr || expr->type == EXPR_VALUE || expr->type == EXPR_FVALUE)
		return;
	probe = clone_probe_expr(expr);
	if (!probe)
		return;
	expand_conservative(probe);
	*expr = *probe;
}

int expand_expression_cost_conservative(struct expression *expr)
{
	return expand_conservative(expr);
}

int expand_expression_const_conservative(struct expression *expr)
{
	return expand_conservative_mode(expr, 1);
}

int expand_expression_const_vla_probe(struct expression *expr)
{
	return expand_conservative_mode(expr, 3);
}

int expand_expression_const_inline_conservative(struct expression *expr)
{
	return expand_conservative_mode(expr, 2);
}

bool expand_conservative_const_only(void)
{
	return conservative_const_only == 1 ||
	       (conservative_const_only == 2 && conservative_const_blocked);
}

bool expand_conservative_const_blocked(void)
{
	return conservative_const_only && conservative_const_blocked;
}

bool expand_conservative_const_mode(void)
{
	return conservative_const_only != 0;
}
