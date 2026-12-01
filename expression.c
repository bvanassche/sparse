/*
 * sparse/expression.c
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
 * This is the expression parsing part of parsing C.
 */
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>

#include "lib.h"
#include "allocate.h"
#include "token.h"
#include "parse.h"
#include "symbol.h"
#include "scope.h"
#include "expression.h"
#include "target.h"
#include "char.h"

ALLOCATOR(type_expression, "type-expr-maps");
ALLOCATOR(ts_expr_prov, "ts-expr-prov");

static struct allocator_struct ts_expr_prov_gen0_allocator = {
	.name = "ts-expr-prov-gen0",
	.alignment = __alignof__(struct ts_expr_prov),
	.chunking = CHUNK,
};

struct ts_prov_entry {
	const struct expression *key;
	struct ts_expr_prov *val;
	unsigned int tu_gen;
};

static struct ts_prov_entry *ts_prov_tab;
static size_t ts_prov_cap;
static size_t ts_prov_cnt;

static inline size_t ts_prov_hash(const struct expression *e)
{
	uint64_t h = (uint64_t)(uintptr_t)e;
	h ^= h >> 33;
	h *= 0xff51afd7ed558ccdULL;
	h ^= h >> 33;
	return (size_t)h;
}

static void ts_prov_grow(void)
{
	size_t new_cap = ts_prov_cap ? ts_prov_cap * 2 : 256;
	struct ts_prov_entry *new_tab = calloc(new_cap, sizeof(*new_tab));
	size_t mask = new_cap - 1;
	size_t i;

	if (!new_tab)
		die("out of memory");
	for (i = 0; i < ts_prov_cap; i++) {
		if (!ts_prov_tab[i].key)
			continue;
		size_t idx = ts_prov_hash(ts_prov_tab[i].key) & mask;
		while (new_tab[idx].key)
			idx = (idx + 1) & mask;
		new_tab[idx] = ts_prov_tab[i];
	}
	free(ts_prov_tab);
	ts_prov_tab = new_tab;
	ts_prov_cap = new_cap;
}

void ts_prov_clear(void)
{
	size_t gen0_cnt = 0;
	size_t i;

	for (i = 0; i < ts_prov_cap; i++) {
		if (ts_prov_tab[i].key && ts_prov_tab[i].tu_gen == 0)
			gen0_cnt++;
	}

	if (gen0_cnt == 0) {
		free(ts_prov_tab);
		ts_prov_tab = NULL;
		ts_prov_cap = 0;
		ts_prov_cnt = 0;
	} else {
		size_t new_cap = 256;
		struct ts_prov_entry *new_tab;
		size_t mask;

		while ((gen0_cnt + 1) * 10 >= new_cap * 7)
			new_cap *= 2;
		new_tab = calloc(new_cap, sizeof(*new_tab));
		if (!new_tab)
			die("out of memory");
		mask = new_cap - 1;
		for (i = 0; i < ts_prov_cap; i++) {
			if (!ts_prov_tab[i].key || ts_prov_tab[i].tu_gen != 0)
				continue;
			size_t idx = ts_prov_hash(ts_prov_tab[i].key) & mask;
			while (new_tab[idx].key)
				idx = (idx + 1) & mask;
			new_tab[idx] = ts_prov_tab[i];
		}
		free(ts_prov_tab);
		ts_prov_tab = new_tab;
		ts_prov_cap = new_cap;
		ts_prov_cnt = gen0_cnt;
	}
	clear_ts_expr_prov_alloc();
}

struct ts_expr_prov *expr_ts_prov_lookup(const struct expression *e)
{
	size_t mask, idx;

	if (!e || !e->ts_has_prov || !ts_prov_tab)
		return NULL;
	mask = ts_prov_cap - 1;
	idx = ts_prov_hash(e) & mask;
	while (ts_prov_tab[idx].key) {
		if (ts_prov_tab[idx].key == e)
			return ts_prov_tab[idx].val;
		idx = (idx + 1) & mask;
	}
	return NULL;
}

struct ts_expr_prov *expr_ts_prov_alloc(struct expression *e)
{
	unsigned int tu_gen = (input_stream_tu_gen == 0 ||
			       (!e->ts_tu_local &&
				stream_tu_gen(e->pos.stream) == 0))
			      ? 0 : input_stream_tu_gen;
	size_t mask, idx;
	struct ts_expr_prov *val;

	if (ts_prov_tab) {
		mask = ts_prov_cap - 1;
		idx = ts_prov_hash(e) & mask;
		while (ts_prov_tab[idx].key) {
			if (ts_prov_tab[idx].key == e) {
				val = ts_prov_tab[idx].val;
				if (!e->ts_has_prov) {
					memset(val, 0, sizeof(*val));
					e->ts_has_prov = 1;
				}
				if (tu_gen == 0 && ts_prov_tab[idx].tu_gen != 0) {
					struct ts_expr_prov *persist =
						allocate(&ts_expr_prov_gen0_allocator,
							 sizeof(*persist));
					*persist = *val;
					ts_prov_tab[idx].val = persist;
					ts_prov_tab[idx].tu_gen = 0;
					val = persist;
				}
				return val;
			}
			idx = (idx + 1) & mask;
		}
	}

	if ((ts_prov_cnt + 1) * 10 >= ts_prov_cap * 7)
		ts_prov_grow();

	if (tu_gen == 0)
		val = allocate(&ts_expr_prov_gen0_allocator, sizeof(*val));
	else
		val = __alloc_ts_expr_prov(0);
	mask = ts_prov_cap - 1;
	idx = ts_prov_hash(e) & mask;
	while (ts_prov_tab[idx].key)
		idx = (idx + 1) & mask;
	ts_prov_tab[idx].key = e;
	ts_prov_tab[idx].val = val;
	ts_prov_tab[idx].tu_gen = tu_gen;
	ts_prov_cnt++;
	e->ts_has_prov = 1;
	return val;
}

void expr_ts_prov_remove(struct expression *e)
{
	size_t mask, idx, hole;

	if (!e)
		return;
	e->ts_has_prov = 0;
	if (!ts_prov_tab)
		return;
	mask = ts_prov_cap - 1;
	idx = ts_prov_hash(e) & mask;
	while (ts_prov_tab[idx].key) {
		if (ts_prov_tab[idx].key == e)
			goto found;
		idx = (idx + 1) & mask;
	}
	return;

found:
	ts_prov_cnt--;
	hole = idx;
	for (;;) {
		size_t natural;

		idx = (idx + 1) & mask;
		if (!ts_prov_tab[idx].key) {
			ts_prov_tab[hole].key = NULL;
			ts_prov_tab[hole].val = NULL;
			ts_prov_tab[hole].tu_gen = 0;
			return;
		}
		natural = ts_prov_hash(ts_prov_tab[idx].key) & mask;
		if (((hole - natural) & mask) < ((idx - natural) & mask)) {
			ts_prov_tab[hole] = ts_prov_tab[idx];
			hole = idx;
		}
	}
}

void expr_ts_prov_copy(struct expression *dst, const struct expression *src)
{
	const struct ts_expr_prov *sp = expr_ts_prov_lookup(src);
	struct ts_expr_prov *dp;

	if (!sp)
		return;
	dp = expr_ts_prov_alloc(dst);
	*dp = *sp;
}

static int match_oplist(int op, ...)
{
	va_list args;
	int nextop;

	va_start(args, op);
	do {
		nextop = va_arg(args, int);
	} while (nextop != 0 && nextop != op);
	va_end(args);

	return nextop != 0;
}

static struct token *comma_expression(struct token *, struct expression **);

struct token *parens_expression(struct token *token, struct expression **expr, const char *where)
{
	struct token *p;

	token = expect(token, '(', where);
	p = token;
	if (match_op(token, '{')) {
		struct expression *e = alloc_expression(token->pos, EXPR_STATEMENT);
		struct statement *stmt = alloc_statement(token->pos, STMT_COMPOUND);
		*expr = e;
		e->statement = stmt;
		context_dependent_exprs++;
		start_label_scope();
		token = compound_statement(token->next, stmt);
		end_label_scope();
		token = expect(token, '}', "at end of statement expression");
	} else
		token = parse_expression(token, expr);

	if (token == p)
		sparse_error(token->pos, "an expression is expected before ')'");
	return expect(token, ')', where);
}

struct token *string_expression(struct token *token, struct expression **expr, const char *where)
{
	struct token *next = primary_expression(token, expr);

	if (!*expr || (*expr)->type != EXPR_STRING) {
		sparse_error(token->pos, "string literal expected for %s", where);
		*expr = NULL;
	}
	return next;
}

/*
 * Handle __func__, __FUNCTION__ and __PRETTY_FUNCTION__ token
 * conversion
 */
/*
 * Number of expressions parsed so far that cannot be evaluated outside the
 * context in which these occur: identifiers that could not be resolved and
 * statement expressions.
 */
unsigned int context_dependent_exprs;

static struct symbol *handle_func(struct token *token)
{
	struct ident *ident = token->ident;
	struct symbol *decl, *array;
	struct string *string;
	int len;

	if (ident != &__func___ident &&
	    ident != &__FUNCTION___ident &&
	    ident != &__PRETTY_FUNCTION___ident)
		return NULL;

	if (!current_fn || !current_fn->ident)
		return NULL;

	/* OK, it's one of ours */
	array = alloc_symbol(token->pos, SYM_ARRAY);
	array->ctype.base_type = &char_ctype;
	array->ctype.alignment = 1;
	array->endpos = token->pos;
	decl = alloc_symbol(token->pos, SYM_NODE);
	decl->ctype.base_type = array;
	decl->ctype.alignment = 1;
	decl->ctype.modifiers = MOD_STATIC;
	decl->endpos = token->pos;

	/* NS_SYMBOL but in function-scope */
	bind_symbol_with_scope(decl, ident, NS_SYMBOL, function_scope);

	len = current_fn->ident->len;
	string = __alloc_string(len + 1);
	memcpy(string->data, current_fn->ident->name, len);
	string->data[len] = 0;
	string->length = len + 1;

	decl->initializer = alloc_expression(token->pos, EXPR_STRING);
	decl->initializer->string = string;
	decl->initializer->ctype = decl;
	decl->array_size = alloc_const_expression(token->pos, len + 1);
	array->array_size = decl->array_size;
	decl->bit_size = array->bit_size = bytes_to_bits(len + 1);

	return decl;
}

static struct token *parse_type(struct token *token, struct expression **tree)
{
	struct symbol *sym;
	*tree = alloc_expression(token->pos, EXPR_TYPE);
	token = typename(token, &sym, NULL);
	check_typename_storage(sym);
	if (sym->ident)
		sparse_error(token->pos,
			     "type expression should not include identifier "
			     "\"%s\"", sym->ident->name);
	(*tree)->symbol = sym;
	return token;
}

static struct token *builtin_types_compatible_p_expr(struct token *token,
						     struct expression **tree)
{
	struct expression *expr = alloc_expression(
		token->pos, EXPR_COMPARE);
	expr->op = SPECIAL_EQUAL;
	token = token->next;
	if (!match_op(token, '('))
		return expect(token, '(',
			      "after __builtin_types_compatible_p");
	token = token->next;
	token = parse_type(token, &expr->left);
	if (!match_op(token, ','))
		return expect(token, ',',
			      "in __builtin_types_compatible_p");
	token = token->next;
	token = parse_type(token, &expr->right);
	if (!match_op(token, ')'))
		return expect(token, ')',
			      "at end of __builtin_types_compatible_p");
	token = token->next;
	
	*tree = expr;
	return token;
}

static struct token *builtin_has_attribute_expr(struct token *token,
						struct expression **tree)
{
	struct expression *expr = alloc_expression(token->pos, EXPR_HAS_ATTRIBUTE);
	struct symbol *type_sym = NULL;
	struct expression *val_expr = NULL;
	struct ident *attr_ident = NULL;

	token = token->next;
	if (!match_op(token, '('))
		return expect(token, '(', "after __builtin_has_attribute");
	token = token->next;

	if (lookup_type(token)) {
		token = typename(token, &type_sym, NULL);
		check_typename_storage(type_sym);
	} else {
		token = assignment_expression(token, &val_expr);
	}

	if (!match_op(token, ','))
		return expect(token, ',', "in __builtin_has_attribute");
	token = token->next;

	if (token_type(token) == TOKEN_IDENT &&
	    (token->ident == &__attribute_ident ||
	     token->ident == &__attribute___ident)) {
		token = token->next;
		if (match_op(token, '(')) {
			int depth = 1;
			token = token->next;
			while (depth && !eof_token(token)) {
				if (token_type(token) == TOKEN_IDENT && !attr_ident)
					attr_ident = token->ident;
				if (token_type(token) == TOKEN_SPECIAL) {
					if (token->special == '(')
						depth++;
					else if (token->special == ')')
						depth--;
				}
				token = token->next;
			}
		}
		if (!attr_ident)
			sparse_error(token->pos, "expected attribute name");
	} else if (token_type(token) == TOKEN_IDENT) {
		attr_ident = token->ident;
		token = token->next;
		if (match_op(token, '(')) {
			int depth = 1;
			token = token->next;
			while (depth && !eof_token(token)) {
				if (token_type(token) == TOKEN_SPECIAL) {
					if (token->special == '(')
						depth++;
					else if (token->special == ')')
						depth--;
				}
				token = token->next;
			}
		}
	} else {
		sparse_error(token->pos, "expected attribute name");
		while (!eof_token(token) && !match_op(token, ')'))
			token = token->next;
	}

	token = expect(token, ')', "at end of __builtin_has_attribute");

	expr->has_attr_sym = type_sym;
	expr->has_attr_expr = val_expr;
	expr->has_attr_ident = attr_ident;
	expr->flags = CEF_SET_ICE;
	*tree = expr;
	return token;
}

static struct token *builtin_offsetof_expr(struct token *token,
					   struct expression **tree)
{
	struct expression *expr = NULL;
	struct expression **p = &expr;
	struct symbol *sym;
	int op = '.';

	token = token->next;
	if (!match_op(token, '('))
		return expect(token, '(', "after __builtin_offset");

	token = token->next;
	token = typename(token, &sym, NULL);
	check_typename_storage(sym);
	if (sym->ident)
		sparse_error(token->pos,
			     "type expression should not include identifier "
			     "\"%s\"", sym->ident->name);

	if (!match_op(token, ','))
		return expect(token, ',', "in __builtin_offset");

	while (1) {
		struct expression *e;
		switch (op) {
		case ')':
			expr->in = sym;
			*tree = expr;
		default:
			return expect(token, ')', "at end of __builtin_offset");
		case SPECIAL_DEREFERENCE:
			e = alloc_expression(token->pos, EXPR_OFFSETOF);
			e->op = '[';
			*p = e;
			p = &e->down;
			/* fall through */
		case '.':
			token = token->next;
			e = alloc_expression(token->pos, EXPR_OFFSETOF);
			e->op = '.';
			if (token_type(token) != TOKEN_IDENT) {
				sparse_error(token->pos, "Expected member name");
				return token;
			}
			e->ident = token->ident;
			token = token->next;
			break;
		case '[':
			token = token->next;
			e = alloc_expression(token->pos, EXPR_OFFSETOF);
			e->op = '[';
			token = parse_expression(token, &e->index);
			token = expect(token, ']',
					"at end of array dereference");
			if (!e->index)
				return token;
		}
		*p = e;
		p = &e->down;
		op = token_type(token) == TOKEN_SPECIAL ? token->special : 0;
	}
}

#ifndef ULLONG_MAX
#define ULLONG_MAX (~0ULL)
#endif

static unsigned long long parse_num(const char *nptr, char **end)
{
	if (nptr[0] == '0' && tolower((unsigned char)nptr[1]) == 'b')
		return strtoull(&nptr[2], end, 2);
	return strtoull(nptr, end, 0);
}

#ifdef __SIZEOF_INT128__
static bool parse_num128(const char *nptr, unsigned long long *lo,
			 unsigned long long *hi)
{
	unsigned __int128 val = 0;
	int base = 10;
	const char *p = nptr;

	if (p[0] == '0') {
		if (tolower((unsigned char)p[1]) == 'x') {
			base = 16;
			p += 2;
		} else if (tolower((unsigned char)p[1]) == 'b') {
			base = 2;
			p += 2;
		} else {
			base = 8;
		}
	}
	for (; *p; p++) {
		unsigned int d;
		unsigned char c = *p;

		if (c >= '0' && c <= '9')
			d = c - '0';
		else if (c >= 'a' && c <= 'f')
			d = c - 'a' + 10;
		else if (c >= 'A' && c <= 'F')
			d = c - 'A' + 10;
		else
			break;
		if (d >= (unsigned int)base)
			break;
		if (val > (~(unsigned __int128)0 - d) / base)
			return false;
		val = val * base + d;
	}
	*lo = (unsigned long long)val;
	*hi = (unsigned long long)(val >> 64);
	return true;
}
#endif

static int is_digit_for_base(int c, int base)
{
	if (base == 2)
		return c == '0' || c == '1';
	if (base == 8)
		return c >= '0' && c <= '7';
	if (base == 16)
		return isxdigit((unsigned char)c);
	return isdigit((unsigned char)c);
}

static int validate_digit_separators(struct expression *expr, const char *str)
{
	enum {
		NUM_INT,
		NUM_FRAC,
		NUM_EXP_SIGN,
		NUM_EXP,
		NUM_SUFFIX,
	} state = NUM_INT;
	int is_hex = (str[0] == '0' && (str[1] == 'x' || str[1] == 'X'));
	int is_bin = (str[0] == '0' && (str[1] == 'b' || str[1] == 'B'));
	int is_oct = (str[0] == '0' && !is_hex && !is_bin &&
		      strchr(str, '.') == NULL && strchr(str, 'e') == NULL &&
		      strchr(str, 'E') == NULL);
	int base = is_hex ? 16 : is_bin ? 2 : is_oct ? 8 : 10;
	int in_digits = 0;
	int i = (is_hex || is_bin) ? 2 : 0;

	for (; str[i]; i++) {
		char c = str[i];

		if (c == '\'') {
			char prev = i > 0 ? str[i - 1] : 0;
			char next = str[i + 1];

			if (prev == '\'' || next == '\'') {
				sparse_error(expr->pos,
					     "adjacent digit separators");
				return 0;
			}
			if (i == 2 && (is_hex || is_bin)) {
				sparse_error(
					expr->pos,
					"digit separator after base indicator");
				return 0;
			}
			if (prev == '.' || next == '.') {
				sparse_error(
					expr->pos,
					"digit separator adjacent to decimal point");
				return 0;
			}
			if (state == NUM_EXP_SIGN ||
			    (state != NUM_SUFFIX &&
			     ((is_hex && (next == 'p' || next == 'P')) ||
			      (!is_hex && (next == 'e' || next == 'E')))) ||
			    (!in_digits && state == NUM_EXP)) {
				sparse_error(
					expr->pos,
					"digit separator adjacent to exponent");
				return 0;
			}
			if (state == NUM_SUFFIX || !in_digits ||
			    !is_digit_for_base(next, base)) {
				sparse_error(
					expr->pos,
					"digit separator outside digit sequence");
				return 0;
			}
			in_digits = 0;
			continue;
		}

		switch (state) {
		case NUM_INT:
			if (is_digit_for_base(c, base)) {
				in_digits = 1;
			} else if (c == '.' && (base == 10 || base == 16)) {
				state = NUM_FRAC;
				in_digits = 0;
			} else if ((base == 10 && (c == 'e' || c == 'E')) ||
				   (base == 16 && (c == 'p' || c == 'P'))) {
				state = NUM_EXP_SIGN;
				base = 10;
				in_digits = 0;
			} else {
				state = NUM_SUFFIX;
				in_digits = 0;
			}
			break;
		case NUM_FRAC:
			if (is_digit_for_base(c, base)) {
				in_digits = 1;
			} else if ((base == 10 && (c == 'e' || c == 'E')) ||
				   (base == 16 && (c == 'p' || c == 'P'))) {
				state = NUM_EXP_SIGN;
				base = 10;
				in_digits = 0;
			} else {
				state = NUM_SUFFIX;
				in_digits = 0;
			}
			break;
		case NUM_EXP_SIGN:
			state = NUM_EXP;
			if (c == '+' || c == '-') {
				in_digits = 0;
			} else if (isdigit((unsigned char)c)) {
				in_digits = 1;
			} else {
				state = NUM_SUFFIX;
				in_digits = 0;
			}
			break;
		case NUM_EXP:
			if (isdigit((unsigned char)c)) {
				in_digits = 1;
			} else {
				state = NUM_SUFFIX;
				in_digits = 0;
			}
			break;
		case NUM_SUFFIX:
			break;
		}
	}
	return 1;
}

static const char *strip_digit_separators(const char *str)
{
	size_t len;
	char *buf, *dst;

	if (!strchr(str, '\''))
		return str;

	len = strlen(str);
	buf = __alloc_bytes(len + 1);
	dst = buf;

	while (*str) {
		if (*str != '\'')
			*dst++ = *str;
		str++;
	}
	*dst = '\0';
	return buf;
}

static void get_number_value(struct expression *expr, struct token *token)
{
	const char *str = token->number;
	unsigned long long value;
	char *end;
	int size = 0, want_unsigned = 0;
	int is_bitint = 0;
	int overflow = 0, do_warn = 0;
	int try_unsigned = 1;
	int bits;

	if (strchr(str, '\'')) {
		if (!validate_digit_separators(expr, str)) {
			expr->type = EXPR_VALUE;
			expr->flags = CEF_SET_ICE;
			expr->ctype = &bad_ctype;
			return;
		}
		if (standard < STANDARD_C23 && Wpedantic)
			warning(expr->pos,
				"ISO C does not support digit separators before C23");
		str = strip_digit_separators(str);
	}

	errno = 0;
	value = parse_num(str, &end);
	if (end == str)
		goto Float;
	if (value == ULLONG_MAX && errno == ERANGE)
		overflow = 1;
	while (1) {
		char c = *end++;
		if (!c) {
			break;
		} else if (c == 'w' || c == 'W') {
			if (is_bitint || size)
				goto Enoint;
			if (*end != (c == 'w' ? 'b' : 'B'))
				goto Enoint;
			end++;
			is_bitint = 1;
		} else if (c == 'u' || c == 'U') {
			if (want_unsigned)
				goto Enoint;
			want_unsigned = 1;
		} else if (c == 'l' || c == 'L') {
			if (size || is_bitint)
				goto Enoint;
			size = 1;
			if (*end == c) {
				size = 2;
				end++;
			}
		} else if (c == '.' || c == 'e' || c == 'E' || c == 'p' || c == 'P' ||
			   strchr(end, '.') || strchr(end, 'e') || strchr(end, 'E')) {
			goto Float;
		} else {
			goto Enoint;
		}
	}
	if (is_bitint) {
		unsigned long long value_hi = 0;
		int width;

		if (overflow) {
#ifdef __SIZEOF_INT128__
			if (!parse_num128(str, &value, &value_hi))
				goto Ebitint_overflow;
#else
			goto Ebitint_overflow;
#endif
		}
		if (standard < STANDARD_C23 && Wpedantic)
			warning(expr->pos,
				"bit-precise integer suffix is a C23 feature");
		if (value_hi != 0) {
			int mag_bits = 128 - __builtin_clzll(value_hi);

			width = want_unsigned ? mag_bits : (mag_bits + 1);
			if (width > bits_in_longlonglong)
				goto Ebitint_overflow;
		} else if (want_unsigned) {
			if (value == 0)
				width = 1;
			else
				width = 64 - __builtin_clzll(value);
		} else {
			if (value == 0)
				width = 2;
			else
				width = 64 - __builtin_clzll(value) + 1;
		}
		expr->type = EXPR_VALUE;
		expr->flags = CEF_SET_INT;
		expr->ctype = get_bitint_type(width, !want_unsigned);
		expr->value = value;
		expr->value_hi = value_hi;
		return;
Ebitint_overflow:
		sparse_error(expr->pos,
			     "constant %s is too big for %s_BitInt(%d)",
			     show_token(token),
			     want_unsigned ? "unsigned " : "",
			     bits_in_longlonglong);
		expr->type = EXPR_VALUE;
		expr->flags = CEF_SET_ICE;
		expr->ctype = get_bitint_type(bits_in_longlonglong,
					      !want_unsigned);
		return;
	}
	if (overflow)
		goto Eoverflow;
	/* OK, it's a valid integer */
	/* decimals can be unsigned only if directly specified as such */
	if (str[0] != '0' && !want_unsigned)
		try_unsigned = 0;
	if (!size) {
		bits = bits_in_int - 1;
		if (!(value & (~1ULL << bits))) {
			if (!(value & (1ULL << bits))) {
				goto got_it;
			} else if (try_unsigned) {
				want_unsigned = 1;
				goto got_it;
			}
		}
		size = 1;
		do_warn = 1;
	}
	if (size < 2) {
		bits = bits_in_long - 1;
		if (!(value & (~1ULL << bits))) {
			if (!(value & (1ULL << bits))) {
				goto got_it;
			} else if (try_unsigned) {
				want_unsigned = 1;
				goto got_it;
			}
			do_warn |= 2;
		}
		size = 2;
		do_warn |= 1;
	}
	bits = bits_in_longlong - 1;
	if (value & (~1ULL << bits))
		goto Eoverflow;
	if (!(value & (1ULL << bits)))
		goto got_it;
	if (!try_unsigned)
		warning(expr->pos, "decimal constant %s is too big for long long",
			show_token(token));
	want_unsigned = 1;
got_it:
	if (do_warn && Wconstant_suffix)
		warning(expr->pos, "constant %s is so big it is%s%s%s",
			show_token(token),
			want_unsigned ? " unsigned":"",
			size > 0 ? " long":"",
			size > 1 ? " long":"");
	if (do_warn & 2)
		warning(expr->pos,
			"decimal constant %s is between LONG_MAX and ULONG_MAX."
			" For C99 that means long long, C90 compilers are very "
			"likely to produce unsigned long (and a warning) here",
			show_token(token));
        expr->type = EXPR_VALUE;
	expr->flags = CEF_SET_INT;
        expr->ctype = ctype_integer(size, want_unsigned);
        expr->value = value;
	return;
Eoverflow:
	error_die(expr->pos, "constant %s is too big even for unsigned long long",
			show_token(token));
	return;
Float:
	expr->fvalue = string_to_ld(str, &end);
	if (str == end)
		goto Enoint;

	if (*end && end[1])
		goto Enoint;

	if (*end == 'f' || *end == 'F')
		expr->ctype = &float_ctype;
	else if (*end == 'l' || *end == 'L')
		expr->ctype = &ldouble_ctype;
	else if (!*end)
		expr->ctype = &double_ctype;
	else
		goto Enoint;

	expr->flags = CEF_SET_FLOAT;
	expr->type = EXPR_FVALUE;
	return;

Enoint:
	sparse_error(expr->pos, "constant %s is not a valid number", show_token(token));
	expr_set_value(expr, 0);
	expr->flags = CEF_SET_ICE;
	expr->ctype = &int_ctype;
}

static struct token *generic_selection(struct token *token, struct expression **tree)
{
	struct expression *expr = alloc_expression(token->pos, EXPR_GENERIC);
	struct type_expression **last = &expr->map;

	token = expect(token, '(', "after '_Generic'");
	token = assignment_expression(token, &expr->control);
	if (!match_op(token, ',')) {
		goto end;
	}
	while (match_op(token, ',')) {
		token = token->next;
		if (lookup_type(token)) {
			struct type_expression *map = __alloc_type_expression(0);
			token = typename(token, &map->type, NULL);
			check_typename_storage(map->type);
			token = expect(token, ':', "after typename");
			token = assignment_expression(token, &map->expr);
			if (!map->expr)
				sparse_error(token->pos, "expected expression after ':'");
			else {
				*last = map;
				last = &map->next;
			}
		} else if (match_ident(token, &default_ident)) {
			if (expr->def) {
				warning(token->pos, "multiple default in generic expression");
				info(expr->def->pos, "note: previous was here");
			}
			token = token->next;
			token = expect(token, ':', "after typename");
			token = assignment_expression(token, &expr->def);
			if (!expr->def)
				sparse_error(token->pos, "expected expression after ':'");
		}
	}
end:
	*tree = expr;
	return expect(token, ')', "after expression");
}

struct token *primary_expression(struct token *token, struct expression **tree)
{
	struct expression *expr = NULL;

	switch (token_type(token)) {
	case TOKEN_CHAR ... TOKEN_UTF8_CHAR_EMBEDDED_3:
		expr = alloc_expression(token->pos, EXPR_VALUE);
		expr->flags = CEF_SET_CHAR;
		get_char_constant(token, &expr->value);

		// TODO: handle 'u' & 'U' prefixes.
		if (token_type(token) <= TOKEN_CHAR_EMBEDDED_3) {
			expr->ctype = &char_ctype;
			cast_value(expr, &int_ctype, expr);
		} else if (token_type(token) <= TOKEN_WIDE_CHAR_EMBEDDED_3) {
			expr->ctype = wchar_ctype;
		} else {
			if (standard < STANDARD_C23 && Wpedantic)
				warning(token->pos,
					"UTF-8 character constants are a C23 feature");
			expr->ctype = &uchar_ctype;
			cast_value(expr, &uchar_ctype, expr);
		}
		token = token->next;
		break;

	case TOKEN_NUMBER:
		expr = alloc_expression(token->pos, EXPR_VALUE);
		get_number_value(expr, token); /* will see if it's an integer */
		token = token->next;
		break;

	case TOKEN_ZERO_IDENT: {
		expr = alloc_expression(token->pos, EXPR_SYMBOL);
		expr->flags = CEF_SET_INT;
		expr->ctype = &int_ctype;
		expr->symbol = &zero_int;
		expr->symbol_name = token->ident;
		token = token->next;
		break;
	}

	case TOKEN_IDENT: {
		struct symbol *sym;
		struct token *next = token->next;

		if (standard >= STANDARD_C23 &&
		    (token->ident == &true_ident ||
		     token->ident == &false_ident)) {
			expr = alloc_expression(token->pos, EXPR_VALUE);
			expr->flags = CEF_SET_INT;
			expr->ctype = &bool_ctype;
			expr->value = (token->ident == &true_ident);
			token = next;
			break;
		}

		if (standard >= STANDARD_C23 &&
		    token->ident == &nullptr_ident) {
			expr = alloc_expression(token->pos, EXPR_VALUE);
			expr->flags = CEF_ADDR;
			expr->ctype = &nullptr_ctype;
			expr->value = 0;
			token = next;
			break;
		}

		if (token->ident == &__builtin_has_attribute_ident) {
			token = builtin_has_attribute_expr(token, &expr);
			break;
		}

		sym = lookup_symbol(token->ident, NS_SYMBOL | NS_TYPEDEF);

		if (!sym) {
			sym = handle_func(token);
			if (token->ident == &__builtin_types_compatible_p_ident) {
				token = builtin_types_compatible_p_expr(token, &expr);
				break;
			}
			if (token->ident == &__builtin_offsetof_ident) {
				token = builtin_offsetof_expr(token, &expr);
				break;
			}
			if (token->ident == &_Generic_ident) {
				token = generic_selection(token->next, &expr);
				break;
			}
		} else if (sym->enum_member) {
			unsigned int tu_local;

			expr = alloc_expression(token->pos, EXPR_VALUE);
			/*
			 * An enumerator is a plain constant where it is used:
			 * do not copy how its value was computed, or every
			 * use would share (and re-walk) that provenance.
			 */
			tu_local = expr->ts_tu_local;
			*expr = *sym->initializer;
			clear_ts_provenance(expr);
			expr->ts_tu_local = tu_local;
			/* we want the right position reported, thus the copy */
			expr->pos = token->pos;
			expr->flags = CEF_SET_ENUM;
			token = next;
			break;
		}

		expr = alloc_expression(token->pos, EXPR_SYMBOL);

		/*
		 * We support types as real first-class citizens, with type
		 * comparisons etc:
		 *
		 *	if (typeof(a) == int) ..
		 */
		if (sym && sym->namespace == NS_TYPEDEF) {
			sparse_error(token->pos, "typename in expression");
			sym = NULL;
		}
		expr->symbol_name = token->ident;
		expr->symbol = sym;
		if (!sym)
			context_dependent_exprs++;

		/*
		 * A pointer to an lvalue designating a static storage
		 * duration object is an address constant [6.6(9)].
		 */
		if (sym && (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC)))
			expr->flags = CEF_ADDR;

		token = next;
		break;
	}

	case TOKEN_STRING:
	case TOKEN_WIDE_STRING:
	case TOKEN_UTF8_STRING:
	case TOKEN_UTF16_STRING:
	case TOKEN_UTF32_STRING:
		expr = alloc_expression(token->pos, EXPR_STRING);
		token = get_string_constant(token, expr);
		break;

	case TOKEN_SPECIAL:
		if (token->special == '(') {
			expr = alloc_expression(token->pos, EXPR_PREOP);
			expr->op = '(';
			token = parens_expression(token, &expr->unop, "in expression");
			break;
		}
		if (token->special == '[' && lookup_type(token->next)) {
			expr = alloc_expression(token->pos, EXPR_TYPE);
			token = typename(token->next, &expr->symbol, NULL);
			check_typename_storage(expr->symbol);
			token = expect(token, ']', "in type expression");
			break;
		}
			
	default:
		;
	}
	*tree = expr;
	return token;
}

static struct token *expression_list(struct token *token, struct expression_list **list)
{
	while (!match_op(token, ')')) {
		struct expression *expr = NULL;
		token = assignment_expression(token, &expr);
		if (!expr)
			break;
		add_expression(list, expr);
		if (!match_op(token, ','))
			break;
		token = token->next;
	}
	return token;
}

/*
 * extend to deal with the ambiguous C grammar for parsing
 * a cast expressions followed by an initializer.
 */
static struct token *postfix_expression(struct token *token, struct expression **tree, struct expression *cast_init_expr)
{
	struct expression *expr = cast_init_expr;

	if (!expr)
		token = primary_expression(token, &expr);

	while (expr && token_type(token) == TOKEN_SPECIAL) {
		switch (token->special) {
		case '[': {			/* Array dereference */
			struct expression *deref = alloc_expression(token->pos, EXPR_PREOP);
			struct expression *add = alloc_expression(token->pos, EXPR_BINOP);

			deref->op = '*';
			deref->ts_is_subscript = 1;
			deref->unop = add;

			add->op = '+';
			add->left = expr;
			token = parse_expression(token->next, &add->right);
			token = expect(token, ']', "at end of array dereference");
			expr = deref;
			continue;
		}
		case SPECIAL_INCREMENT:		/* Post-increment */
		case SPECIAL_DECREMENT:	{	/* Post-decrement */
			struct expression *post = alloc_expression(token->pos, EXPR_POSTOP);
			post->op = token->special;
			post->unop = expr;
			expr = post;
			token = token->next;
			continue;
		}
		case SPECIAL_DEREFERENCE: {	/* Structure pointer member dereference */
			/* "x->y" is just shorthand for "(*x).y" */
			struct expression *inner = alloc_expression(token->pos, EXPR_PREOP);
			inner->op = '*';
			inner->ts_is_arrow = 1;
			inner->unop = expr;
			expr = inner;
		}
		/* Fall through!! */
		case '.': {			/* Structure member dereference */
			struct expression *deref = alloc_expression(token->pos, EXPR_DEREF);
			deref->op = '.';
			deref->deref = expr;
			token = token->next;
			if (token_type(token) != TOKEN_IDENT) {
				sparse_error(token->pos, "Expected member name");
				break;
			}
			deref->member = token->ident;
			token = token->next;
			expr = deref;
			continue;
		}

		case '(': {			/* Function call */
			struct expression *call = alloc_expression(token->pos, EXPR_CALL);
			call->op = '(';
			call->fn = expr;
			token = expression_list(token->next, &call->args);
			token = expect(token, ')', "in function call");
			expr = call;
			continue;
		}

		default:
			break;
		}
		break;
	}
	*tree = expr;
	return token;
}

static struct token *cast_expression(struct token *token, struct expression **tree);
static struct token *unary_expression(struct token *token, struct expression **tree);

static void check_compound_literal_storage(struct symbol *sym, int is_force)
{
	unsigned long mods;

	if (toplevel(block_scope))
		sym->ctype.modifiers |= MOD_TOPLEVEL;
	if (is_force)
		warning(sym->pos, "[force] in compound literal");
	mods = sym->ctype.modifiers;
	if (mods & MOD_EXTERN) {
		sparse_error(sym->pos, "'extern' is not allowed in compound literal");
		return;
	}
	if (sym->explicit_typedef) {
		sparse_error(sym->pos, "'typedef' is not allowed in compound literal");
		return;
	}
	if ((mods & MOD_AUTO) || sym->ctype.base_type == &autotype_ctype) {
		sparse_error(sym->pos, "'auto' is not allowed in compound literal");
		if (sym->ctype.base_type == &autotype_ctype)
			sym->ctype.base_type = &int_ctype;
		return;
	}
	if ((mods & MOD_TOPLEVEL) && (mods & MOD_REGISTER)) {
		sparse_error(sym->pos,
			     "file-scope compound literal cannot specify 'register'");
		return;
	}
	if (!(mods & MOD_TOPLEVEL) && (mods & MOD_TLS) && !(mods & MOD_STATIC)) {
		sparse_error(sym->pos,
			     "block-scope compound literal with 'thread_local' requires 'static'");
		return;
	}
	if (mods & (MOD_STATIC | MOD_REGISTER | MOD_TLS | MOD_CONSTEXPR)) {
		if (standard < STANDARD_C23 && Wpedantic)
			warning(sym->pos,
				"storage-class specifiers in compound literals are a C23 feature");
	}
}

static struct token *type_info_expression(struct token *token,
	struct expression **tree, int type)
{
	struct expression *expr = alloc_expression(token->pos, type);
	struct ident *op_ident = token->ident;
	bool std_alignof = (op_ident == &_Alignof_ident ||
			    op_ident == &alignof_ident);
	struct token *p;
	int is_force = 0;

	*tree = expr;
	expr->flags = CEF_SET_ICE; /* XXX: VLA support will need that changed */
	token = token->next;
	if (!match_op(token, '(') || !lookup_type(token->next)) {
		if (std_alignof && Wpedantic)
			warning(expr->pos,
				"ISO C does not allow '%s' on an expression",
				show_ident(op_ident));
		return unary_expression(token, &expr->cast_expression);
	}
	p = token;
	token = typename(token->next, &expr->cast_type, &is_force);

	if (!match_op(token, ')')) {
		static const char * error[] = {
			[EXPR_SIZEOF] = "at end of sizeof",
			[EXPR_ALIGNOF] = "at end of __alignof__",
			[EXPR_PTRSIZEOF] = "at end of __sizeof_ptr__"
		};
		check_typename_storage(expr->cast_type);
		return expect(token, ')', error[type]);
	}

	token = token->next;
	/*
	 * C99 ambiguity: the typename might have been the beginning
	 * of a typed initializer expression..
	 */
	if (match_op(token, '{')) {
		struct symbol *sym = expr->cast_type;
		struct expression *cast = alloc_expression(p->pos, EXPR_CAST);
		if (std_alignof && Wpedantic)
			warning(expr->pos,
				"ISO C does not allow '%s' on an expression",
				show_ident(op_ident));
		check_compound_literal_storage(sym, is_force);
		cast->cast_type = sym;
		expr->cast_type = NULL;
		expr->cast_expression = cast;
		token = initializer(&cast->cast_expression, token);
		token = postfix_expression(token, &expr->cast_expression, cast);
	} else {
		check_typename_storage(expr->cast_type);
	}
	return token;
}

static struct token *unary_expression(struct token *token, struct expression **tree)
{
	if (token_type(token) == TOKEN_IDENT) {
		struct ident *ident = token->ident;
		if (ident->reserved) {
			static const struct {
				struct ident *id;
				int type;
			} type_information[] = {
				{ &sizeof_ident, EXPR_SIZEOF },
				{ &alignof_ident, EXPR_ALIGNOF },
				{ &__alignof___ident, EXPR_ALIGNOF },
				{ &__alignof_ident, EXPR_ALIGNOF },
				{ &_Alignof_ident, EXPR_ALIGNOF },
				{ &__sizeof_ptr___ident, EXPR_PTRSIZEOF },
			};
			int i;
			for (i = 0; i < ARRAY_SIZE(type_information); i++) {
				if (ident == type_information[i].id)
					return type_info_expression(token, tree, type_information[i].type);
			}
		}
	}

	if (token_type(token) == TOKEN_SPECIAL) {
		if (match_oplist(token->special,
		    SPECIAL_INCREMENT, SPECIAL_DECREMENT,
		    '&', '*', 0)) {
		    	struct expression *unop;
			struct expression *unary;
			struct token *next;

			next = cast_expression(token->next, &unop);
			if (!unop) {
				sparse_error(token->pos, "Syntax error in unary expression");
				*tree = NULL;
				return next;
			}
			unary = alloc_expression(token->pos, EXPR_PREOP);
			unary->op = token->special;
			unary->unop = unop;
			*tree = unary;
			return next;
		}
		/* possibly constant ones */
		if (match_oplist(token->special, '+', '-', '~', '!', 0)) {
		    	struct expression *unop;
			struct expression *unary;
			struct token *next;

			next = cast_expression(token->next, &unop);
			if (!unop) {
				sparse_error(token->pos, "Syntax error in unary expression");
				*tree = NULL;
				return next;
			}
			unary = alloc_expression(token->pos, EXPR_PREOP);
			unary->op = token->special;
			unary->unop = unop;
			*tree = unary;
			return next;
		}
		/* Gcc extension: &&label gives the address of a label */
		if (match_op(token, SPECIAL_LOGICAL_AND) &&
		    token_type(token->next) == TOKEN_IDENT) {
			struct expression *label = alloc_expression(token->pos, EXPR_LABEL);
			struct symbol *sym = label_symbol(token->next, 1);
			if (!(sym->ctype.modifiers & MOD_ADDRESSABLE)) {
				sym->ctype.modifiers |= MOD_ADDRESSABLE;
				add_symbol(&function_computed_target_list, sym);
			}
			check_label_usage(sym, token->pos);
			label->flags = CEF_ADDR;
			label->label_symbol = sym;
			*tree = label;
			return token->next->next;
		}
						
	}
			
	return postfix_expression(token, tree, NULL);
}

/*
 * Ambiguity: a '(' can be either a cast-expression or
 * a primary-expression depending on whether it is followed
 * by a type or not. 
 *
 * additional ambiguity: a "cast expression" followed by
 * an initializer is really a postfix-expression.
 */
static struct token *cast_expression(struct token *token, struct expression **tree)
{
	if (match_op(token, '(')) {
		struct token *next = token->next;
		if (lookup_type(next)) {
			struct expression *cast = alloc_expression(next->pos, EXPR_CAST);
			struct expression *v;
			struct symbol *sym;
			int is_force;

			token = typename(next, &sym, &is_force);
			cast->cast_type = sym;
			token = expect(token, ')', "at end of cast operator");
			if (match_op(token, '{')) {
				check_compound_literal_storage(sym, is_force);
				token = initializer(&cast->cast_expression, token);
				return postfix_expression(token, tree, cast);
			}
			check_typename_storage(sym);
			*tree = cast;
			if (is_force)
				cast->type = EXPR_FORCE_CAST;
			token = cast_expression(token, &v);
			if (!v)
				return token;
			cast->cast_expression = v;
			return token;
		}
	}
	return unary_expression(token, tree);
}

/*
 * Generic left-to-right binop parsing
 *
 * This _really_ needs to be inlined, because that makes the inner
 * function call statically deterministic rather than a totally
 * unpredictable indirect call. But gcc-3 is so "clever" that it
 * doesn't do so by default even when you tell it to inline it.
 *
 * Making it a macro avoids the inlining problem, and also means
 * that we can pass in the op-comparison as an expression rather
 * than create a data structure for it.
 */

#define LR_BINOP_EXPRESSION(__token, tree, type, inner, compare)	\
	struct expression *left = NULL;					\
	struct token * next = inner(__token, &left);			\
									\
	if (left) {							\
		while (token_type(next) == TOKEN_SPECIAL) {		\
			struct expression *top, *right = NULL;		\
			int op = next->special;				\
									\
			if (!(compare))					\
				goto out;				\
			top = alloc_expression(next->pos, type);	\
			next = inner(next->next, &right);		\
			if (!right) {					\
				sparse_error(next->pos, "No right hand side of '%s'-expression", show_special(op));	\
				break;					\
			}						\
			top->op = op;					\
			top->left = left;				\
			top->right = right;				\
			left = top;					\
		}							\
	}								\
out:									\
	*tree = left;							\
	return next;							\

static struct token *multiplicative_expression(struct token *token, struct expression **tree)
{
	LR_BINOP_EXPRESSION(
		token, tree, EXPR_BINOP, cast_expression,
		(op == '*') || (op == '/') || (op == '%')
	);
}

static struct token *additive_expression(struct token *token, struct expression **tree)
{
	LR_BINOP_EXPRESSION(
		token, tree, EXPR_BINOP, multiplicative_expression,
		(op == '+') || (op == '-')
	);
}

static struct token *shift_expression(struct token *token, struct expression **tree)
{
	LR_BINOP_EXPRESSION(
		token, tree, EXPR_BINOP, additive_expression,
		(op == SPECIAL_LEFTSHIFT) || (op == SPECIAL_RIGHTSHIFT)
	);
}

static struct token *relational_expression(struct token *token, struct expression **tree)
{
	LR_BINOP_EXPRESSION(
		token, tree, EXPR_COMPARE, shift_expression,
		(op == '<') || (op == '>') ||
		(op == SPECIAL_LTE) || (op == SPECIAL_GTE)
	);
}

static struct token *equality_expression(struct token *token, struct expression **tree)
{
	LR_BINOP_EXPRESSION(
		token, tree, EXPR_COMPARE, relational_expression,
		(op == SPECIAL_EQUAL) || (op == SPECIAL_NOTEQUAL)
	);
}

static struct token *bitwise_and_expression(struct token *token, struct expression **tree)
{
	LR_BINOP_EXPRESSION(
		token, tree, EXPR_BINOP, equality_expression,
		(op == '&')
	);
}

static struct token *bitwise_xor_expression(struct token *token, struct expression **tree)
{
	LR_BINOP_EXPRESSION(
		token, tree, EXPR_BINOP, bitwise_and_expression,
		(op == '^')
	);
}

static struct token *bitwise_or_expression(struct token *token, struct expression **tree)
{
	LR_BINOP_EXPRESSION(
		token, tree, EXPR_BINOP, bitwise_xor_expression,
		(op == '|')
	);
}

static struct token *logical_and_expression(struct token *token, struct expression **tree)
{
	LR_BINOP_EXPRESSION(
		token, tree, EXPR_LOGICAL, bitwise_or_expression,
		(op == SPECIAL_LOGICAL_AND)
	);
}

static struct token *logical_or_expression(struct token *token, struct expression **tree)
{
	LR_BINOP_EXPRESSION(
		token, tree, EXPR_LOGICAL, logical_and_expression,
		(op == SPECIAL_LOGICAL_OR)
	);
}

struct token *conditional_expression(struct token *token, struct expression **tree)
{
	token = logical_or_expression(token, tree);
	if (*tree && match_op(token, '?')) {
		struct expression *expr = alloc_expression(token->pos, EXPR_CONDITIONAL);
		expr->op = token->special;
		expr->conditional = *tree;
		*tree = expr;
		token = parse_expression(token->next, &expr->cond_true);
		token = expect(token, ':', "in conditional expression");
		token = conditional_expression(token, &expr->cond_false);
	}
	return token;
}

struct token *assignment_expression(struct token *token, struct expression **tree)
{
	token = conditional_expression(token, tree);
	if (*tree && token_type(token) == TOKEN_SPECIAL) {
		static const int assignments[] = {
			'=',
			SPECIAL_ADD_ASSIGN, SPECIAL_SUB_ASSIGN,
			SPECIAL_MUL_ASSIGN, SPECIAL_DIV_ASSIGN,
			SPECIAL_MOD_ASSIGN, SPECIAL_SHL_ASSIGN,
			SPECIAL_SHR_ASSIGN, SPECIAL_AND_ASSIGN,
			SPECIAL_OR_ASSIGN,  SPECIAL_XOR_ASSIGN };
		int i, op = token->special;
		for (i = 0; i < ARRAY_SIZE(assignments); i++)
			if (assignments[i] == op) {
				struct expression * expr = alloc_expression(token->pos, EXPR_ASSIGNMENT);
				struct token *next = token->next;
				expr->left = *tree;
				expr->op = op;
				*tree = expr;
				token = assignment_expression(next, &expr->right);
				if (token == next)
					expression_error(expr, "expression expected before '%s'", show_token(token));
				return token;
			}
	}
	return token;
}

static struct token *comma_expression(struct token *token, struct expression **tree)
{
	LR_BINOP_EXPRESSION(
		token, tree, EXPR_COMMA, assignment_expression,
		(op == ',')
	);
}

struct token *parse_expression(struct token *token, struct expression **tree)
{
	return comma_expression(token,tree);
}


