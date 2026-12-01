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
#include <stdint.h>

#include "lib.h"
#include "allocate.h"
#include "bits.h"
#include "parse.h"
#include "token.h"
#include "symbol.h"
#include "target.h"
#include "expression.h"
#include "evaluate.h"
#include "expand.h"
#include "thread-safety.h"
#include "simplify.h"


static int expand_expression(struct expression *);
static int expand_statement(struct statement *);
static struct expression *clone_expr_for_truth(struct expression *expr, int depth);

// If set, don't issue a warning on divide-by-0, invalid shift, ...
// and don't mark the expression as erroneous but leave it as-is.
// This allows testing some characteristics of the expression
// without creating any side-effects (e.g.: is_zero_constant()).
static int conservative;

static inline bool ts_preserve_ast(void)
{
	return Wthread_safety_analysis || ts_in_attr_eval();
}

struct ts_init_memo_entry {
	const struct symbol *sym;
	struct expression *val;
	unsigned int want;
};

static struct ts_init_memo_entry *ts_init_memo_tab;
static size_t ts_init_memo_cap;
static size_t ts_init_memo_cnt;
static int ts_init_memo_depth;

static inline size_t ts_init_memo_hash(const struct symbol *sym)
{
	uint64_t h = (uint64_t)(uintptr_t)sym;
	h ^= h >> 33;
	h *= 0xff51afd7ed558ccdULL;
	h ^= h >> 33;
	return (size_t)h;
}

static struct expression *ts_init_memo_lookup(const struct symbol *sym,
					      unsigned int want)
{
	size_t mask, idx;

	if (!ts_init_memo_tab)
		return NULL;
	mask = ts_init_memo_cap - 1;
	idx = ts_init_memo_hash(sym) & mask;
	while (ts_init_memo_tab[idx].sym) {
		if (ts_init_memo_tab[idx].sym == sym) {
			if (ts_init_memo_tab[idx].want >= want)
				return ts_init_memo_tab[idx].val;
			return NULL;
		}
		idx = (idx + 1) & mask;
	}
	return NULL;
}

static void ts_init_memo_insert(const struct symbol *sym,
				struct expression *val, unsigned int want)
{
	size_t mask, idx;

	if (!ts_init_memo_depth)
		return;
	if ((ts_init_memo_cnt + 1) * 10 >= ts_init_memo_cap * 7) {
		size_t new_cap = ts_init_memo_cap ? ts_init_memo_cap * 2 : 64;
		struct ts_init_memo_entry *new_tab = calloc(new_cap, sizeof(*new_tab));
		size_t i;

		if (!new_tab)
			die("out of memory");
		mask = new_cap - 1;
		for (i = 0; i < ts_init_memo_cap; i++) {
			if (!ts_init_memo_tab[i].sym)
				continue;
			idx = ts_init_memo_hash(ts_init_memo_tab[i].sym) & mask;
			while (new_tab[idx].sym)
				idx = (idx + 1) & mask;
			new_tab[idx] = ts_init_memo_tab[i];
		}
		free(ts_init_memo_tab);
		ts_init_memo_tab = new_tab;
		ts_init_memo_cap = new_cap;
	}
	mask = ts_init_memo_cap - 1;
	idx = ts_init_memo_hash(sym) & mask;
	while (ts_init_memo_tab[idx].sym) {
		if (ts_init_memo_tab[idx].sym == sym) {
			if (want >= ts_init_memo_tab[idx].want) {
				ts_init_memo_tab[idx].val = val;
				ts_init_memo_tab[idx].want = want;
			}
			return;
		}
		idx = (idx + 1) & mask;
	}
	ts_init_memo_tab[idx].sym = sym;
	ts_init_memo_tab[idx].val = val;
	ts_init_memo_tab[idx].want = want;
	ts_init_memo_cnt++;
}

static void expand_speculative_clone(struct expression *expr,
				     bool set_conservative)
{
	const int saved = conservative;

	ts_init_memo_depth++;
	if (set_conservative)
		conservative = 1;
	expand_expression(expr);
	conservative = saved;
	if (--ts_init_memo_depth == 0) {
		free(ts_init_memo_tab);
		ts_init_memo_tab = NULL;
		ts_init_memo_cap = 0;
		ts_init_memo_cnt = 0;
	}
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
		struct expression *init = sym->initializer;
		if ((conservative || ts_init_memo_depth > 0) && ts_preserve_ast())
			init = clone_expr_for_truth(init, 0);
		return expand_expression(init);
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

	if (e->ctype->ctype.modifiers & MOD_UNSIGNED)
		return false;
	if (w > 64)
		return e->value_neg;
	return w > 0 && (e->value & sign_bit(w)) != 0;
}

#ifdef __SIZEOF_INT128__
static unsigned __int128 get_uint128(const struct expression *e)
{
	int w = effective_int_width(e->ctype);

	if (w > 64) {
		if (e->value_neg && !e->value_hi)
			return (unsigned __int128)(__int128)(long long)e->value;
		return ((unsigned __int128)e->value_hi << 64) | e->value;
	}
	if (e->ctype->ctype.modifiers & MOD_UNSIGNED)
		return (unsigned __int128)(unsigned long long)zero_extend(e->value, w);
	return (unsigned __int128)(__int128)bits_extend(e->value, w, 1);
}

static bool store_int128(struct expression *expr, struct symbol *ctype,
			 unsigned __int128 uval)
{
	int w = effective_int_width(ctype);
	int is_signed = !(ctype->ctype.modifiers & MOD_UNSIGNED);
	unsigned __int128 mask = w >= 128 ? ~(unsigned __int128)0 :
					    (((unsigned __int128)1 << w) - 1);
	unsigned long long lo, hi;
	int neg;

	uval &= mask;
	if (is_signed && (uval & ((unsigned __int128)1 << (w - 1)))) {
		uval |= ~mask;
		neg = 1;
	} else {
		neg = 0;
	}
	lo = (unsigned long long)uval;
	hi = (unsigned long long)(uval >> 64);
	if (!is_bitint_type(ctype) &&
	    (hi != (neg ? ~0ULL : 0ULL) || (neg && !(lo & (1ULL << 63)))))
		return false;
	expr->value = lo;
	expr->value_hi = hi;
	expr->value_neg = neg;
	return true;
}
#endif

static long long get_longlong(struct expression *expr)
{
	int w = effective_int_width(expr->ctype);
	int is_signed = !(expr->ctype->ctype.modifiers & MOD_UNSIGNED);

	if (w > 64)
		return (long long)expr->value;
	return bits_extend(expr->value, w, is_signed);
}

void cast_value(struct expression *expr, struct symbol *newtype, struct expression *old)
{
	struct symbol *oldtype = old->ctype;
	int old_size = effective_int_width(oldtype);
	int new_size = effective_int_width(newtype);
	long long value;
	unsigned long long mask, signmask;
	unsigned long long oldmask, oldsignmask, dropped;

	if (is_float_type(newtype) || is_float_type(oldtype))
		goto Float;

	if (!is_bool_type(newtype) && new_size > 64) {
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
#endif
		return;
	}

	// For pointers and integers, we can just move the value around
	expr->type = EXPR_VALUE;
	expr->taint = old->taint;
	if (old_size == new_size && old_size <= 64 && !is_bool_type(newtype)) {
		expr->value = old->value & bits_mask(new_size);
		expr->value_hi = 0;
		expr->value_neg = 0;
		expr->ctype = newtype;
		return;
	}

	if (is_bool_type(newtype)) {
		bool non_zero = old->value != 0 || old->value_hi != 0;
		bool is_one = old->value == 1 && old->value_hi == 0 &&
			      !expr_is_neg_int(old);
		unsigned long long oval = old->value;
		expr->ctype = newtype;
		expr->value = non_zero;
		expr->value_hi = 0;
		expr->value_neg = 0;
		if (!conservative && non_zero && !is_one)
			warning(old->pos, "odd constant _Bool cast (%llx becomes 1)",
				oval);
		return;
	}

	// expand it to the full "long long" value
	value = get_longlong(old);
	expr->ctype = newtype;

Int:
	expr->value_hi = 0;
	expr->value_neg = 0;
	// _Bool requires a zero test rather than truncation.
	if (is_bool_type(newtype)) {
		expr->value = !!value;
		if (!conservative && value != 0 && value != 1)
			warning(old->pos, "odd constant _Bool cast (%llx becomes 1)", value);
		return;
	}

	if (new_size <= 0) {
		expr->value = 0;
		return;
	}

	if (new_size > 64) {
		expr->value = value;
		expr->value_neg = !(newtype->ctype.modifiers & MOD_UNSIGNED) &&
				  value < 0;
		expr->value_hi = expr->value_neg ? ~0ULL : 0ULL;
		return;
	}

	// Truncate it to the new size
	signmask = sign_bit(new_size);
	mask = bits_mask(new_size);
	expr->value = value & mask;

	// Stop here unless checking for truncation
	if (!Wcast_truncate || conservative || old_size <= 0)
		return;
	if (old_size > 64 && !old->value_neg && !old->value_hi && new_size == 64)
		return;
	
	// Check if we dropped any bits..
	oldsignmask = sign_bit(old_size);
	oldmask = bits_mask(old_size);
	dropped = oldmask & ~mask;

	// OK if the bits were (and still are) purely sign bits
	if (value & dropped) {
		if (!(value & oldsignmask) || !(value & signmask) || (value & dropped) != dropped)
			warning(old->pos, "cast truncates bits from constant value (%llx becomes %llx)",
				value & oldmask,
				value & mask);
	}
	return;

Float:
	if (!is_float_type(newtype)) {
		long double fval = old->fvalue;

		if (is_bool_type(newtype)) {
			expr->type = EXPR_VALUE;
			expr->taint = 0;
			expr->ctype = newtype;
			expr->value = (fval != 0);
			expr->value_hi = 0;
			expr->value_neg = 0;
			return;
		}
		if (new_size <= 0 || new_size > 64 || !__builtin_isfinite(fval))
			return;
		if (newtype->ctype.modifiers & MOD_UNSIGNED) {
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
		expr->type = EXPR_VALUE;
		expr->taint = 0;
		expr->ctype = newtype;
		goto Int;
	}

	if (!is_float_type(oldtype)) {
		if (old_size > 64) {
#ifdef __SIZEOF_INT128__
			if (old->value_neg)
				expr->fvalue = (long double)(__int128)get_uint128(old);
			else
				expr->fvalue = (long double)get_uint128(old);
#else
			if (old->value_neg)
				expr->fvalue = (long double)(long long)old->value;
			else
				expr->fvalue = (long double)(unsigned long long)old->value;
#endif
		} else if (oldtype->ctype.modifiers & MOD_UNSIGNED)
			expr->fvalue = (long double)(unsigned long long)get_longlong(old);
		else
			expr->fvalue = (long double)get_longlong(old);
	} else
		expr->fvalue = old->fvalue;

	if (newtype->rank <= 0) {
		if (newtype->rank == 0)
			expr->fvalue = (double)expr->fvalue;
		else
			expr->fvalue = (float)expr->fvalue;
	}
	expr->type = EXPR_FVALUE;
	expr->ctype = newtype;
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
	is_signed = !(ctype->ctype.modifiers & MOD_UNSIGNED);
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

static int simplify_float_binop(struct expression *expr)
{
	struct expression *left = expr->left, *right = expr->right;
	int rank = expr->ctype->rank;
	long double l, r, res;

	if (left->type != EXPR_FVALUE || right->type != EXPR_FVALUE)
		return 0;

	l = left->fvalue;
	r = right->fvalue;

	if (rank > 0) {
		switch (expr->op) {
		case '+':	res = l + r; break;
		case '-':	res = l - r; break;
		case '*':	res = l * r; break;
		case '/':	if (!r) goto Div;
				res = l / r; break;
		default: return 0;
		}
	} else if (rank == 0) {
		switch (expr->op) {
		case '+':	res = (double) l + (double) r; break;
		case '-':	res = (double) l - (double) r; break;
		case '*':	res = (double) l * (double) r; break;
		case '/':	if (!r) goto Div;
				res = (double) l / (double) r; break;
		default: return 0;
		}
	} else {
		switch (expr->op) {
		case '+':	res = (float)l + (float)r; break;
		case '-':	res = (float)l - (float)r; break;
		case '*':	res = (float)l * (float)r; break;
		case '/':	if (!r) goto Div;
				res = (float)l / (float)r; break;
		default: return 0;
		}
	}
	expr->type = EXPR_FVALUE;
	expr->fvalue = res;
	return 1;
Div:
	if (!conservative)
		warning(expr->pos, "division by zero");
	return 0;
}

static int simplify_float_cmp(struct expression *expr, struct symbol *ctype)
{
	struct expression *left = expr->left, *right = expr->right;
	long double l, r;

	if (left->type != EXPR_FVALUE || right->type != EXPR_FVALUE)
		return 0;

	l = left->fvalue;
	r = right->fvalue;
	switch (expr->op) {
	case '<':		expr->value = l < r; break;
	case '>':		expr->value = l > r; break;
	case SPECIAL_LTE:	expr->value = l <= r; break;
	case SPECIAL_GTE:	expr->value = l >= r; break;
	case SPECIAL_EQUAL:	expr->value = l == r; break;
	case SPECIAL_NOTEQUAL:	expr->value = l != r; break;
	}
	expr->value_hi = 0;
	expr->value_neg = 0;
	expr->type = EXPR_VALUE;
	expr->taint = 0;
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

static int expand_logical(struct expression *expr)
{
	struct expression *left = expr->left;
	struct expression *right;
	int cost, rcost;

	/* Do immediate short-circuiting ... */
	cost = expand_expression(left);
	if (left->type == EXPR_VALUE) {
		if (expr->op == SPECIAL_LOGICAL_AND) {
			if (!left->value && !left->value_hi) {
				expr->type = EXPR_VALUE;
				expr->value = 0;
				expr->value_hi = 0;
				expr->value_neg = 0;
				expr->taint = left->taint;
				return 0;
			}
		} else {
			if (left->value || left->value_hi) {
				expr->type = EXPR_VALUE;
				expr->value = 1;
				expr->value_hi = 0;
				expr->value_neg = 0;
				expr->taint = left->taint;
				return 0;
			}
		}
	}

	right = expr->right;
	rcost = expand_expression(right);
	if (left->type == EXPR_VALUE && right->type == EXPR_VALUE) {
		/*
		 * We know the left value doesn't matter, since
		 * otherwise we would have short-circuited it..
		 */
		expr->type = EXPR_VALUE;
		expr->value = (right->value != 0 || right->value_hi != 0);
		expr->value_hi = 0;
		expr->value_neg = 0;
		expr->taint = left->taint | right->taint;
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
		taint = expr->left->type == EXPR_VALUE ? expr->left->taint : 0;
		expr_copy_from(expr, expr->right);
		expr->flags = flags;
		if (expr->type == EXPR_VALUE)
			expr->taint |= Taint_comma | taint;
	}
	return cost;
}

#define MOD_IGN (MOD_QUALIFIER)

int compare_types(int op, struct symbol *left, struct symbol *right)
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
	if (cond->type == EXPR_VALUE) {
		struct symbol *ctype = expr->ctype;
		unsigned flags = expr->flags;
		if (!cond->value && !cond->value_hi)
			valt = valf;
		if (!valt)
			valt = cond;
		cost = expand_expression(valt);
		expr_copy_from(expr, valt);
		expr->flags = flags;
		if (expr->type == EXPR_VALUE)
			expr->taint |= cond->taint;
		if (ctype == &void_ctype && expr->ctype != &void_ctype) {
			if (expr->type == EXPR_VALUE || expr->type == EXPR_FVALUE) {
				expr_set_value(expr, 0);
				expr->ctype = &void_ctype;
			} else {
				struct expression *sub = alloc_expression(expr->pos, expr->type);
				expr_copy_from(sub, expr);
				clear_ts_provenance(expr);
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

///
// lookup the type of a struct's memeber at the requested offset
static struct symbol *find_member(struct symbol *sym, int offset)
{
	struct ptr_list *head, *list;

	head = (struct ptr_list *) sym->symbol_list;
	list = head;
	if (!head)
		return NULL;
	do {
		int nr = list->nr;
		int i;
		for (i = 0; i < nr; i++) {
			struct symbol *ent = (struct symbol *) list->list[i];
			int curr = ent->offset;
			if (curr == offset)
				return ent;
			if (curr > offset)
				return NULL;
		}
	} while ((list = list->next) != head);
	return NULL;
}

///
// lookup a suitable default initializer value at the requested offset
static struct expression *default_initializer(struct symbol *sym, int offset)
{
	static struct expression value;
	struct symbol *type;

redo:
	switch (sym->type) {
	case SYM_NODE:
		sym = sym->ctype.base_type;
		goto redo;
	case SYM_STRUCT:
		type = find_member(sym, offset);
		if (!type)
			return NULL;
		break;
	case SYM_ARRAY:
		type = sym->ctype.base_type;
		break;
	default:
		return NULL;
	}

	if (is_integral_type(type))
		value.type = EXPR_VALUE;
	else if (is_float_type(type))
		value.type = EXPR_FVALUE;
	else
		return NULL;

	value.ctype = type;
	return &value;
}

static struct expression *lookup_initializer_offset(struct expression *value, unsigned int offset, bool recurse)
{
	struct expression *entry;

	FOR_EACH_PTR(value->expr_list, entry) {
		if (entry->type == EXPR_INITIALIZER && recurse) {
			struct expression *sub = lookup_initializer_offset(entry, offset, recurse);
			if (sub)
				return sub;
			continue;
		}
		if (entry->type != EXPR_POS) {
			if (offset)
				continue;
			return entry;
		}
		if (entry->init_nr > 1 && entry->ctype) {
			int elem_bytes = bits_to_bytes(entry->ctype->bit_size);
			if (elem_bytes > 0) {
				unsigned long long end = (unsigned long long)entry->init_offset +
							 (unsigned long long)entry->init_nr * elem_bytes;
				if (offset >= entry->init_offset && offset < end &&
				    ((offset - entry->init_offset) % elem_bytes) == 0)
					return entry->init_expr;
			}
		}
		if (entry->init_offset < offset)
			continue;
		if (entry->init_offset > offset)
			break;
		return entry->init_expr;
	} END_FOR_EACH_PTR(entry);
	return NULL;
}

/*
 * Look up a trustable initializer value at the requested offset.
 *
 * Return NULL if no such value can be found or statically trusted.
 */
static struct expression *constant_symbol_value(struct symbol *sym, int offset)
{
	struct expression *value;

	if (offset < 0 || sym->expanding)
		return NULL;
	if (sym->ctype.modifiers & (MOD_VOLATILE | MOD_WEAK))
		return NULL;
	if ((sym->ctype.modifiers & MOD_ACCESS) &&
	    !(sym->ctype.modifiers & MOD_CONSTEXPR))
		return NULL;
	if ((sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC)) &&
	    !(sym->ctype.modifiers & (MOD_CONST | MOD_CONSTEXPR)) &&
	    !sym->string && sym->ident)
		return NULL;
	value = sym->initializer;
	if (!value)
		return NULL;
	{
		unsigned int want = conservative ? 1 : 2;
		if (sym->init_expanded < want) {
			if ((conservative || ts_init_memo_depth > 0) && ts_preserve_ast()) {
				struct expression *cached = ts_init_memo_lookup(sym, want);
				if (cached) {
					value = cached;
				} else {
					value = clone_expr_for_truth(value, 0);
					sym->expanding = 1;
					expand_expression(value);
					sym->expanding = 0;
					ts_init_memo_insert(sym, value, want);
				}
			} else {
				sym->expanding = 1;
				expand_expression(value);
				sym->expanding = 0;
				if (sym->init_expanded < want)
					sym->init_expanded = want;
			}
		}
	}
	if (value->type == EXPR_PREOP && value->op == '*' &&
	    value->unop && value->unop->type == EXPR_SYMBOL &&
	    (value->unop->symbol->ctype.modifiers & MOD_CONSTEXPR)) {
		sym->expanding = 1;
		value = constant_symbol_value(value->unop->symbol, offset);
		sym->expanding = 0;
		return value;
	}
	if (value->type == EXPR_INITIALIZER) {
		bool recurse = (sym->ctype.modifiers & (MOD_CONST | MOD_CONSTEXPR)) != 0;
		value = lookup_initializer_offset(value, offset, recurse);
		if (!value)
			value = default_initializer(sym, offset);
	}
	return value;
}

static int expand_dereference(struct expression *expr)
{
	struct expression *unop = expr->unop;
	unsigned int offset;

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
	offset = 0;
	while (unop->type == EXPR_BINOP && unop->op == '+') {
		struct expression *right = unop->right;
		if (right->type != EXPR_VALUE)
			break;
		offset += right->value;
		unop = unop->left;
	}

	if (unop->type == EXPR_SYMBOL) {
		struct symbol *sym = unop->symbol;
		struct symbol *ctype = expr->ctype;
		struct expression *value = constant_symbol_value(sym, offset);

		/* Const symbol with a constant initializer? */
		if (value && value->ctype) {
			if (ctype->bit_size != value->ctype->bit_size ||
			    effective_int_width(ctype) != effective_int_width(value->ctype))
				return UNSAFE;
			if (value->type == EXPR_VALUE) {
				if (!is_integral_type(ctype))
					return UNSAFE;
				if (is_bitfield_type(ctype) || is_bitfield_type(value->ctype))
					return UNSAFE;
				clear_ts_provenance(expr);
				expr->type = EXPR_VALUE;
				expr->value = value->value;
				expr->value_hi = value->value_hi;
				expr->value_neg = value->value_neg;
				expr->taint = 0;
				if (sym->ctype.modifiers & MOD_CONSTEXPR)
					expr->flags = is_int_type(ctype) ? CEF_SET_ICE : CEF_ADDR;
				return 0;
			} else if (value->type == EXPR_FVALUE) {
				if (!is_float_type(ctype))
					return UNSAFE;
				clear_ts_provenance(expr);
				expr->type = EXPR_FVALUE;
				expr->fvalue = value->fvalue;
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
	if (raw_bits > 64) {
#ifdef __SIZEOF_INT128__
		unsigned __int128 u = get_uint128(op);

		switch (expr->op) {
		case '+':
			break;
		case '!': {
			unsigned up = expr->ts_is_unary_plus;
			clear_ts_provenance(expr);
			expr->ts_is_unary_plus = up;
			if (op->ts_has_prov)
				expr_ts_prov_copy(expr, op);
			expr->value = (u == 0);
			expr->value_hi = 0;
			expr->value_neg = 0;
			expr->type = EXPR_VALUE;
			expr->taint = op->taint;
			return 1;
		}
		case '-':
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
		{
			unsigned up = expr->ts_is_unary_plus;
			clear_ts_provenance(expr);
			expr->ts_is_unary_plus = up;
			if (op->ts_has_prov)
				expr_ts_prov_copy(expr, op);
		}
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
		if (v == mask && !(expr->ctype->ctype.modifiers & MOD_UNSIGNED))
			return -1;
		v = -v;
		break;
	case '!': v = !v; break;
	case '~': v = ~v; break;
	default: return 0;
	}
	mask = bits_mask(bits);
	{
		unsigned up = expr->ts_is_unary_plus;
		clear_ts_provenance(expr);
		expr->ts_is_unary_plus = up;
		if (op->ts_has_prov)
			expr_ts_prov_copy(expr, op);
	}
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
	default: return 0;
	}
	{
		unsigned up = expr->ts_is_unary_plus;
		clear_ts_provenance(expr);
		expr->ts_is_unary_plus = up;
	}
	expr->fvalue = v;
	expr->type = EXPR_FVALUE;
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

static int expand_cast(struct expression *expr)
{
	int cost;
	struct expression *target = expr->cast_expression;

	cost = expand_expression(target);

	/* Simplify normal integer casts.. */
	if (target->type == EXPR_VALUE || target->type == EXPR_FVALUE) {
		if (target->type == EXPR_VALUE &&
		    effective_int_width(expr->ctype) > 64 &&
		    (expr->ctype->ctype.modifiers & MOD_UNSIGNED) &&
		    expr_is_neg_int(target))
			return cost + 1;
		cast_value(expr, expr->ctype, target);
		if (expr->type == EXPR_VALUE || expr->type == EXPR_FVALUE)
			return 0;
	}
	return cost + 1;
}

/*
 * expand a call expression with a symbol. This
 * should expand builtins.
 */
static int expand_symbol_call(struct expression *expr, int cost)
{
	struct expression *fn = expr->fn;
	struct symbol *ctype = fn->ctype;

	expand_expression(fn);

	if (fn->type != EXPR_PREOP)
		return SIDE_EFFECTS;

	if (ctype->ctype.modifiers & MOD_INLINE) {
		struct symbol *def;

		def = ctype->definition ? ctype->definition : ctype;
		if (inline_function(expr, def)) {
			struct symbol *fn = def->ctype.base_type;
			struct symbol *curr = current_fn;

			current_fn = def;
			evaluate_statement(expr->statement);
			current_fn = curr;

			fn->expanding = 1;
			cost = expand_expression(expr);
			fn->expanding = 0;
			return cost;
		}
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

	cost = expand_arguments(expr->args);
	sym = fn->ctype;
	if (!sym) {
		expression_error(expr, "function has no type");
		return SIDE_EFFECTS;
	}
	if (sym->type == SYM_NODE)
		return expand_symbol_call(expr, cost);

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
	int nr = expr->init_nr;

	if (nr == 1) {
		switch (nested->type) {
		case EXPR_POS:
			offset += nested->init_offset;
			expr_copy_from(expr, nested);
			expr->init_offset = offset;
			nested = expr;
			break;

		case EXPR_INITIALIZER: {
			struct expression *reuse = nested, *entry;

			/*
			 * Keep the EXPR_POS of an empty nested initializer
			 * since there is no entry left to store its offset
			 * in, and since bit_offset() needs that offset if
			 * the enclosing initializer is expanded again.
			 */
			if (!nested->expr_list)
				break;
			expr_copy_from(expr, nested);
			FOR_EACH_PTR(expr->expr_list, entry) {
				if (entry->type == EXPR_POS) {
					entry->init_offset += offset;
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
	 * entry. A nested initializer below an EXPR_POS starts at the offset
	 * of that EXPR_POS, even if its first member is not initialized.
	 */
	if (expr->type == EXPR_INITIALIZER) {
		struct expression *first = first_ptr_list((struct ptr_list *)expr->expr_list);
		if (first)
			return bit_offset(first);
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
		size = expr->ctype->bit_size;
		range += (nr - 1) * size;
		expr = expr->init_expr;
	}
	range += size;
	return range;
}

static int compare_expressions(const void *_a, const void *_b)
{
	const struct expression *a = _a;
	const struct expression *b = _b;
	unsigned long a_pos = bit_offset(a);
	unsigned long b_pos = bit_offset(b);

	return (a_pos < b_pos) ? -1 : (a_pos == b_pos) ? 0 : 1;
}

static void sort_expression_list(struct expression_list **list)
{
	sort_list((struct ptr_list **)list, compare_expressions);
}

static void verify_nonoverlapping(struct expression_list **list, struct expression *expr)
{
	struct expression *a = NULL;
	unsigned long max = 0;
	unsigned long whole = expr->ctype->bit_size;
	struct expression *b;

	if (!Woverride_init)
		return;

	FOR_EACH_PTR(*list, b) {
		unsigned long off, end;
		if (!b->ctype || !b->ctype->bit_size)
			continue;
		off = bit_offset(b);
		if (a && off < max) {
			warning(a->pos, "Initializer entry defined twice");
			info(b->pos, "  also defined here");
			if (!Woverride_init_all)
				return;
		}
		end = off + bit_range(b);
		if (!a && !Woverride_init_whole_range) {
			// If first entry is the whole range, do not let
			// any warning about it (this allow to initialize
			// an array with some default value and then override
			// some specific entries).
			if (off == 0 && end == whole)
				continue;
		}
		if (end > max) {
			max = end;
			a = b;
		}
	} END_FOR_EACH_PTR(b);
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
		return (sym->ctype.modifiers & MOD_ALIGNED) != 0;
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

static int expand_has_attribute(struct expression *expr)
{
	struct symbol *sym = expr->has_attr_sym;
	struct expression *sub = expr->has_attr_expr;
	struct ident *attr_id = expr->has_attr_ident;
	const char *attr_name = attr_id ? normalize_attr_name(show_ident(attr_id)) : "";
	bool has_attr = false;

	if (!sym && sub) {
		if (sub->type == EXPR_PREOP && sub->op == '*' &&
		    sub->unop && sub->unop->type == EXPR_SYMBOL)
			sym = sub->unop->symbol;
		else if (sub->type == EXPR_SYMBOL)
			sym = sub->symbol;
		else if (sub->ctype)
			sym = sub->ctype;
	}

	if (sym) {
		bool is_decl = expr->has_attr_decl;
		if (sym->type == SYM_NODE && sym->ctype.base_type) {
			struct symbol *base = sym->ctype.base_type;
			if (check_symbol_has_attr(sym, attr_name, is_decl))
				has_attr = true;
			else if (base->type != SYM_PTR)
				has_attr = check_symbol_has_attr(base, attr_name, false);
			else if (base->ctype.base_type &&
				 base->ctype.base_type->type == SYM_FN &&
				 is_fun_attr_name(attr_name))
				has_attr = check_symbol_has_attr(base, attr_name, false);
		} else {
			has_attr = check_symbol_has_attr(sym, attr_name, is_decl);
		}
	}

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

	case EXPR_CALL:
		return expand_call(expr);

	case EXPR_DEREF:
		warning(expr->pos, "we should not have an EXPR_DEREF left at expansion time");
		return UNSAFE;

	case EXPR_SELECT:
	case EXPR_CONDITIONAL:
		return expand_conditional(expr);

	case EXPR_STATEMENT: {
		struct statement *stmt = expr->statement;
		int cost;

		/* clone_expr_for_truth() detaches the statement of a clone. */
		if (!stmt)
			return UNSAFE;
		cost = expand_statement(stmt);
		if (stmt->type == STMT_EXPRESSION && stmt->expression)
			expr_copy_from(expr, stmt->expression);
		return cost;
	}

	case EXPR_LABEL:
		return 0;

	case EXPR_INITIALIZER:
		sort_expression_list(&expr->expr_list);
		verify_nonoverlapping(&expr->expr_list, expr);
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
		expand_expression(expr);
		if (expr->type != EXPR_VALUE) {
			expression_error(expr, "Expected constant expression in %s", where);
			expr->ctype = &int_ctype;
			expr_set_value(expr, 0);
		}
	}
}

int expand_symbol(struct symbol *sym)
{
	int retval = 0;
	struct symbol *base_type;

	if (!sym)
		return 0;
	base_type = sym->ctype.base_type;
	if (!base_type)
		return 0;

	if (sym->initializer && !sym->expanding) {
		unsigned int want = conservative ? 1 : 2;
		if (sym->init_expanded < want) {
			if ((conservative || ts_init_memo_depth > 0) && ts_preserve_ast()) {
				struct expression *clone = clone_expr_for_truth(sym->initializer, 0);
				sym->expanding = 1;
				retval = expand_expression(clone);
				sym->expanding = 0;
			} else {
				sym->expanding = 1;
				retval = expand_expression(sym->initializer);
				sym->expanding = 0;
				if (sym->init_expanded < want)
					sym->init_expanded = want;
			}
		}
	}
	expand_expression(sym->cleanup);
	/* expand the body of the symbol */
	if (base_type->type == SYM_FN) {
		if (base_type->stmt) {
			base_type->expanding = 1;
			expand_statement(base_type->stmt);
			base_type->expanding = 0;
		}
	}
	return retval;
}

static void expand_return_expression(struct statement *stmt)
{
	expand_expression(stmt->expression);
}

static int expand_if_statement(struct statement *stmt)
{
	struct expression *expr = stmt->if_conditional;

	if (!expr || !expr->ctype || expr->ctype == &bad_ctype)
		return UNSAFE;

	expand_expression(expr);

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
	expand_statement(stmt->if_true);
	expand_statement(stmt->if_false);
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
	int cost, statements;

	if (stmt->ret)
		expand_symbol(stmt->ret);

	last = stmt->args;
	cost = expand_statement(last);
	statements = last != NULL;
	FOR_EACH_PTR(stmt->stmts, s) {
		statements++;
		last = s;
		cost += expand_statement(s);
	} END_FOR_EACH_PTR(s);

	if (statements == 1 && !stmt->ret)
		*stmt = *last;

	return cost;
}

static int expand_statement(struct statement *stmt)
{
	if (!stmt)
		return 0;

	switch (stmt->type) {
	case STMT_DECLARATION: {
		struct symbol *sym;
		FOR_EACH_PTR(stmt->declaration, sym) {
			expand_symbol(sym);
		} END_FOR_EACH_PTR(sym);
		return SIDE_EFFECTS;
	}

	case STMT_RETURN:
		expand_return_expression(stmt);
		return SIDE_EFFECTS;

	case STMT_EXPRESSION:
		return expand_expression(stmt->expression);

	case STMT_COMPOUND:
		return expand_compound(stmt);

	case STMT_IF:
		return expand_if_statement(stmt);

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
		return SIDE_EFFECTS;
	}

	case STMT_SWITCH:
		expand_expression(stmt->switch_expression);
		expand_statement(stmt->switch_statement);
		return SIDE_EFFECTS;

	case STMT_CASE:
		expand_const_expression(stmt->case_expression, "case statement");
		expand_const_expression(stmt->case_to, "case statement");
		expand_statement(stmt->case_statement);
		return SIDE_EFFECTS;

	case STMT_LABEL:
		expand_statement(stmt->label_statement);
		return SIDE_EFFECTS;

	case STMT_GOTO:
		expand_expression(stmt->goto_expression);
		return SIDE_EFFECTS;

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
	return SIDE_EFFECTS;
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
	struct expression *work;
	int bits;

	if (!expr)
		return 0;
	ctype = evaluate_expression(expr);
	if (!ctype) {
		expression_error(expr, "bad constant expression type");
		return 0;
	}
	work = expr;
	if (strict == 2 && ts_preserve_ast() &&
	    expr->type != EXPR_VALUE && expr->type != EXPR_FVALUE) {
		work = clone_expr_for_truth(expr, 0);
		expand_speculative_clone(work, false);
		if (work->type == EXPR_VALUE) {
			bool keep_orig = bad_integer_constant_expression(expr) ||
					 bad_integer_constant_expression(work);
			struct expression *saved = NULL;
			if (keep_orig) {
				saved = alloc_expression(expr->pos, expr->type);
				saved->ts_tu_local = expr->ts_tu_local;
				expr_copy_from(saved, expr);
			}
			clear_ts_provenance(expr);
			expr_set_value(expr, work->value);
			expr->value_hi = work->value_hi;
			expr->value_neg = work->value_neg;
			expr->taint = work->taint;
			expr->flags = work->flags;
			if (saved)
				expr_ts_prov_alloc(expr)->orig_base = saved;
		}
	} else {
		expand_expression(work);
	}
	if (work->type != EXPR_VALUE) {
		if (strict != 2)
			expression_error(expr, "bad constant expression");
		return 0;
	}
	if ((strict == 1) && bad_integer_constant_expression(work)) {
		expression_error(expr, "bad integer constant expression");
		return 0;
	}

	value = work->value;
	if (effective_int_width(ctype) > 64)
		return value;
	bits = clamp_mask_bits(effective_int_width(ctype));
	if (!bits)
		return value;
	mask = sign_bit(bits);

	if (value & mask) {
		while (ctype->type != SYM_BASETYPE)
			ctype = ctype->ctype.base_type;
		if (!(ctype->ctype.modifiers & MOD_UNSIGNED))
			value = value | mask | ~(mask - 1);
	}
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

static struct statement *clone_simple_stmt_for_truth(struct statement *orig,
						     int depth)
{
	if (!orig || depth > 1024)
		return NULL;
	if (orig->type == STMT_NONE)
		return alloc_statement(orig->pos, STMT_NONE);
	if (orig->type == STMT_EXPRESSION) {
		struct statement *cs = alloc_statement(orig->pos, STMT_EXPRESSION);
		cs->expression = clone_expr_for_truth(orig->expression, depth + 1);
		return cs;
	}
	if (orig->type == STMT_COMPOUND && !orig->args) {
		struct statement *ns = alloc_statement(orig->pos, STMT_COMPOUND);
		struct statement *s;
		FOR_EACH_PTR(orig->stmts, s) {
			struct statement *cs = clone_simple_stmt_for_truth(s, depth + 1);
			if (!cs) {
				free_ptr_list(&ns->stmts);
				return NULL;
			}
			add_statement(&ns->stmts, cs);
		} END_FOR_EACH_PTR(s);
		ns->ret = orig->ret;
		return ns;
	}
	return NULL;
}

static struct expression *clone_expr_for_truth(struct expression *expr, int depth)
{
	struct expression *copy;

	if (!expr)
		return NULL;
	if (depth > 1024) {
		copy = alloc_expression(expr->pos, EXPR_STATEMENT);
		copy->ctype = expr->ctype;
		return copy;
	}
	if (expr->type == EXPR_VALUE || expr->type == EXPR_FVALUE ||
	    expr->type == EXPR_SYMBOL || expr->type == EXPR_STRING ||
	    expr->type == EXPR_LABEL)
		return expr;

	copy = __alloc_expression(0);
	*copy = *expr;
	copy->ts_has_prov = 0;
	copy->ts_tu_local = (input_stream_tu_gen != 0);
	switch (expr->type) {
	case EXPR_PREOP:
	case EXPR_POSTOP:
		copy->unop = clone_expr_for_truth(expr->unop, depth + 1);
		break;
	case EXPR_BINOP:
	case EXPR_COMMA:
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
	case EXPR_ASSIGNMENT:
		copy->left = clone_expr_for_truth(expr->left, depth + 1);
		copy->right = clone_expr_for_truth(expr->right, depth + 1);
		break;
	case EXPR_SLICE:
		copy->base = clone_expr_for_truth(expr->base, depth + 1);
		break;
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		copy->cast_expression = clone_expr_for_truth(expr->cast_expression, depth + 1);
		break;
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		copy->conditional = clone_expr_for_truth(expr->conditional, depth + 1);
		copy->cond_true = clone_expr_for_truth(expr->cond_true, depth + 1);
		copy->cond_false = clone_expr_for_truth(expr->cond_false, depth + 1);
		break;
	case EXPR_CALL: {
		struct expression *arg;
		copy->fn = clone_expr_for_truth(expr->fn, depth + 1);
		copy->args = NULL;
		FOR_EACH_PTR(expr->args, arg) {
			add_expression(&copy->args, clone_expr_for_truth(arg, depth + 1));
		} END_FOR_EACH_PTR(arg);
		break;
	}
	case EXPR_STATEMENT: {
		/* Avoid mutating original statements during speculative expansion. */
		copy->statement = clone_simple_stmt_for_truth(expr->statement, depth + 1);
		break;
	}
	case EXPR_INITIALIZER: {
		struct expression *entry;
		copy->expr_list = NULL;
		FOR_EACH_PTR(expr->expr_list, entry) {
			add_expression(&copy->expr_list, clone_expr_for_truth(entry, depth + 1));
		} END_FOR_EACH_PTR(entry);
		break;
	}
	case EXPR_POS:
		copy->init_expr = clone_expr_for_truth(expr->init_expr, depth + 1);
		break;
	default:
		break;
	}
	return copy;
}

int expr_truth_value(struct expression *expr)
{
	const int saved = conservative;
	struct symbol *ctype;

	if (!expr)
		return 0;

	ctype = evaluate_expression(expr);
	if (!ctype)
		return -1;

	/*
	 * Preserve evaluated AST provenance (e.g. guarded member dereferences
	 * on C23 constexpr objects) when thread-safety analysis or attribute
	 * evaluation is active.
	 */
	if (ts_preserve_ast()) {
		if (expr->type != EXPR_VALUE && expr->type != EXPR_FVALUE)
			expr = clone_expr_for_truth(expr, 0);
		expand_speculative_clone(expr, true);
	} else {
		conservative = 1;
		expand_expression(expr);
		conservative = saved;
	}

redo:
	switch (expr->type) {
	case EXPR_COMMA:
		expr = expr->right;
		goto redo;
	case EXPR_VALUE:
		return expr->value != 0 || expr->value_hi != 0;
	case EXPR_FVALUE:
		return expr->fvalue != 0;
	default:
		return -1;
	}
}

int is_zero_constant(struct expression *expr)
{
	const int saved = conservative;
	if (ts_preserve_ast()) {
		if (expr->type != EXPR_VALUE && expr->type != EXPR_FVALUE)
			expr = clone_expr_for_truth(expr, 0);
		expand_speculative_clone(expr, true);
	} else {
		conservative = 1;
		expand_expression(expr);
		conservative = saved;
	}
	return expr->type == EXPR_VALUE && !expr->value && !expr->value_hi;
}

void expand_constexpr_initializer(struct expression *expr)
{
	const int saved = conservative;
	struct expression *target = expr;
	if (ts_preserve_ast()) {
		if (expr->type != EXPR_VALUE && expr->type != EXPR_FVALUE)
			expr = clone_expr_for_truth(expr, 0);
		expand_speculative_clone(expr, true);
	} else {
		conservative = 1;
		expand_expression(expr);
		conservative = saved;
	}
	if (expr != target) {
		*target = *expr;
		target->ts_has_prov = 0;
	}
}
