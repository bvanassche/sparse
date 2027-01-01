/*
 * Stupid C parser, version 1e-6.
 *
 * Let's see how hard this is to do.
 *
 * Copyright (C) 2003 Transmeta Corp.
 *               2003-2004 Linus Torvalds
 * Copyright (C) 2004 Christopher Li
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

#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>

#include "lib.h"
#include "allocate.h"
#include "token.h"
#include "parse.h"
#include "symbol.h"
#include "scope.h"
#include "expression.h"
#include "evaluate.h"
#include "target.h"

static struct symbol_list **function_symbol_list;
struct symbol_list *function_computed_target_list;
struct statement_list *function_computed_goto_list;
unsigned int parse_uneval_depth;
static struct statement *current_decl_stmt;
static bool current_defer_is_member;
static void defer_typeof_check_sym(struct symbol *sym);

static struct token *statement(struct token *token, struct statement **tree);
static struct token *handle_attributes(struct token *token, struct decl_state *ctx);
static inline bool match_c23_attribute(struct token *token)
{
	return match_op(token, '[') && match_op(token->next, '[');
}
static struct token *c23_attribute_specifier(struct token *token,
					     struct decl_state *ctx);
static struct token *skip_c23_attributes(struct token *token);
static struct token *skip_attributes(struct token *token);

typedef struct token *declarator_t(struct token *, struct symbol *, struct decl_state *);
static declarator_t
	struct_specifier, union_specifier, enum_specifier,
	attribute_specifier, typeof_specifier, typeof_unqual_specifier,
	storage_specifier, thread_specifier;
static declarator_t generic_qualifier;
static declarator_t autotype_specifier, auto_specifier, constexpr_specifier;
static declarator_t bitint_specifier;

static struct token *parse_if_statement(struct token *token, struct statement *stmt);
static struct token *parse_return_statement(struct token *token, struct statement *stmt);
static struct token *parse_loop_iterator(struct token *token, struct statement *stmt);
static struct token *parse_switch_statement(struct token *token, struct statement *stmt);
static struct token *parse_for_statement(struct token *token, struct statement *stmt);
static struct token *parse_while_statement(struct token *token, struct statement *stmt);
static struct token *parse_do_statement(struct token *token, struct statement *stmt);
static struct token *parse_goto_statement(struct token *token, struct statement *stmt);
static struct token *parse_context_statement(struct token *token, struct statement *stmt);
static struct token *parse_range_statement(struct token *token, struct statement *stmt);
static struct token *parse_asm_statement(struct token *token, struct statement *stmt);
static struct token *toplevel_asm_declaration(struct token *token, struct symbol_list **list);
static struct token *parse_static_assert(struct token *token, struct symbol_list **unused);

typedef struct token *attr_t(struct token *, struct symbol *,
			     struct decl_state *);

static attr_t
	attribute_packed, attribute_aligned, attribute_modifier,
	attribute_function,
	attribute_bitwise,
	attribute_address_space, attribute_context,
	attribute_cleanup,
	attribute_designated_init,
	attribute_transparent_union, ignore_attribute,
	attribute_mode, attribute_force;

typedef struct symbol *to_mode_t(struct symbol *);

static to_mode_t
	to_QI_mode, to_HI_mode, to_SI_mode, to_DI_mode, to_TI_mode;
static to_mode_t to_pointer_mode, to_word_mode;

enum {
	Set_T = 1,
	Set_S = 2,
	Set_Char = 4,
	Set_Int = 8,
	Set_Double = 16,
	Set_Float = 32,
	Set_Signed = 64,
	Set_Unsigned = 128,
	Set_Short = 256,
	Set_Long = 512,
	Set_Vlong = 1024,
	Set_Int128 = 2048,
	Set_BitInt = 4096,
	Set_Any = Set_T | Set_Short | Set_Long | Set_Signed | Set_Unsigned |
		Set_BitInt
};

enum {
	CInt = 0, CSInt, CUInt, CReal,
};

static void asm_modifier(struct token *token, unsigned long *mods, unsigned long mod)
{
	if (*mods & mod)
		warning(token->pos, "duplicated asm modifier");
	*mods |= mod;
}

static struct symbol_op typedef_op = {
	.type = KW_MODIFIER,
	.declarator = storage_specifier,
};

static struct symbol_op inline_op = {
	.type = KW_MODIFIER,
	.declarator = generic_qualifier,
	.asm_modifier = asm_modifier,
};

static struct symbol_op noreturn_op = {
	.type = KW_MODIFIER,
	.declarator = generic_qualifier,
};

static declarator_t alignas_specifier;
static struct symbol_op alignas_op = {
	.type = KW_MODIFIER,
	.declarator = alignas_specifier,
};

static struct symbol_op auto_op = {
	.type = KW_MODIFIER,
	.declarator = auto_specifier,
};

static struct symbol_op constexpr_op = {
	.type = KW_MODIFIER,
	.declarator = constexpr_specifier,
};

static struct symbol_op register_op = {
	.type = KW_MODIFIER,
	.declarator = storage_specifier,
};

static struct symbol_op static_op = {
	.type = KW_MODIFIER|KW_STATIC,
	.declarator = storage_specifier,
};

static struct symbol_op extern_op = {
	.type = KW_MODIFIER,
	.declarator = storage_specifier,
};

static struct symbol_op thread_op = {
	.type = KW_MODIFIER,
	.declarator = thread_specifier,
};

static struct symbol_op const_op = {
	.type = KW_QUALIFIER,
	.declarator = generic_qualifier,
};

static struct symbol_op volatile_op = {
	.type = KW_QUALIFIER,
	.declarator = generic_qualifier,
	.asm_modifier = asm_modifier,
};

static struct symbol_op restrict_op = {
	.type = KW_QUALIFIER,
	.declarator = generic_qualifier,
};

static struct symbol_op atomic_op = {
	.type = KW_QUALIFIER,
	.declarator = generic_qualifier,
};

static struct symbol_op typeof_op = {
	.type = KW_SPECIFIER,
	.declarator = typeof_specifier,
	.test = Set_Any,
	.set = Set_S|Set_T,
};

static struct symbol_op typeof_unqual_op = {
	.type = KW_SPECIFIER,
	.declarator = typeof_unqual_specifier,
	.test = Set_Any,
	.set = Set_S|Set_T,
};

static struct symbol_op autotype_op = {
	.type = KW_SPECIFIER,
	.declarator = autotype_specifier,
	.test = Set_Any,
	.set = Set_S|Set_T,
};

static struct symbol_op attribute_op = {
	.type = KW_ATTRIBUTE,
	.declarator = attribute_specifier,
};

static struct symbol_op struct_op = {
	.type = KW_SPECIFIER,
	.declarator = struct_specifier,
	.test = Set_Any,
	.set = Set_S|Set_T,
};

static struct symbol_op union_op = {
	.type = KW_SPECIFIER,
	.declarator = union_specifier,
	.test = Set_Any,
	.set = Set_S|Set_T,
};

static struct symbol_op enum_op = {
	.type = KW_SPECIFIER,
	.declarator = enum_specifier,
	.test = Set_Any,
	.set = Set_S|Set_T,
};

static struct symbol_op spec_op = {
	.type = KW_SPECIFIER | KW_EXACT,
	.test = Set_Any,
	.set = Set_S|Set_T,
};

static struct symbol_op char_op = {
	.type = KW_SPECIFIER,
	.test = Set_T|Set_Long|Set_Short,
	.set = Set_T|Set_Char,
	.class = CInt,
};

static struct symbol_op int_op = {
	.type = KW_SPECIFIER,
	.test = Set_T,
	.set = Set_T|Set_Int,
};

static struct symbol_op double_op = {
	.type = KW_SPECIFIER,
	.test = Set_T|Set_Signed|Set_Unsigned|Set_Short|Set_Vlong,
	.set = Set_T|Set_Double,
	.class = CReal,
};

static struct symbol_op float_op = {
	.type = KW_SPECIFIER,
	.test = Set_T|Set_Signed|Set_Unsigned|Set_Short|Set_Long,
	.set = Set_T|Set_Float,
	.class = CReal,
};

static struct symbol_op short_op = {
	.type = KW_SPECIFIER,
	.test = Set_S | Set_Char | Set_Float | Set_Double | Set_Long |
		Set_Short | Set_BitInt,
	.set = Set_Short,
};

static struct symbol_op signed_op = {
	.type = KW_SPECIFIER,
	.test = Set_S|Set_Float|Set_Double|Set_Signed|Set_Unsigned,
	.set = Set_Signed,
	.class = CSInt,
};

static struct symbol_op unsigned_op = {
	.type = KW_SPECIFIER,
	.test = Set_S|Set_Float|Set_Double|Set_Signed|Set_Unsigned,
	.set = Set_Unsigned,
	.class = CUInt,
};

static struct symbol_op long_op = {
	.type = KW_SPECIFIER,
	.test = Set_S | Set_Char | Set_Float | Set_Short | Set_Vlong |
		Set_BitInt,
	.set = Set_Long,
};

static struct symbol_op int128_op = {
	.type = KW_SPECIFIER,
	.test = Set_S | Set_T | Set_Char | Set_Short | Set_Int | Set_Float |
		Set_Double | Set_Long | Set_Vlong | Set_Int128 | Set_BitInt,
	.set = Set_T | Set_Int128 | Set_Vlong,
	.class = CInt,
};

static struct symbol_op bitint_op = {
	.type = KW_SPECIFIER,
	.test = Set_S | Set_T | Set_Char | Set_Short | Set_Int | Set_Float |
		Set_Double | Set_Long | Set_Vlong | Set_Int128 | Set_BitInt,
	.set = Set_T | Set_BitInt,
	.declarator = bitint_specifier,
};

static struct symbol_op if_op = {
	.statement = parse_if_statement,
};

static struct symbol_op return_op = {
	.statement = parse_return_statement,
};

static struct symbol_op loop_iter_op = {
	.statement = parse_loop_iterator,
};

static struct symbol_op default_op = {
};

static struct symbol_op case_op = {
};

static struct symbol_op switch_op = {
	.statement = parse_switch_statement,
};

static struct symbol_op for_op = {
	.statement = parse_for_statement,
};

static struct symbol_op while_op = {
	.statement = parse_while_statement,
};

static struct symbol_op do_op = {
	.statement = parse_do_statement,
};

static struct symbol_op goto_op = {
	.statement = parse_goto_statement,
};

static struct symbol_op __context___op = {
	.statement = parse_context_statement,
	.attribute = attribute_context,
};

static struct symbol_op range_op = {
	.statement = parse_range_statement,
};

static struct symbol_op asm_op = {
	.type = KW_ASM,
	.statement = parse_asm_statement,
	.toplevel = toplevel_asm_declaration,
};

static struct symbol_op static_assert_op = {
	.toplevel = parse_static_assert,
};

static struct symbol_op packed_op = {
	.attribute = attribute_packed,
};

static struct symbol_op aligned_op = {
	.attribute = attribute_aligned,
};

static struct symbol_op cleanup_op = {
	.attribute = attribute_cleanup,
};

static struct symbol_op attr_mod_op = {
	.attribute = attribute_modifier,
};

static struct symbol_op attr_fun_op = {
	.attribute = attribute_function,
};

static struct symbol_op attr_bitwise_op = {
	.attribute = attribute_bitwise,
};

static struct symbol_op attr_force_op = {
	.attribute = attribute_force,
};

static struct symbol_op address_space_op = {
	.attribute = attribute_address_space,
};

static struct symbol_op mode_op = {
	.attribute = attribute_mode,
};

static struct symbol_op context_op = {
	.attribute = attribute_context,
};

static struct symbol_op designated_init_op = {
	.attribute = attribute_designated_init,
};

static struct symbol_op transparent_union_op = {
	.attribute = attribute_transparent_union,
};

static struct symbol_op ignore_attr_op = {
	.attribute = ignore_attribute,
};

static struct symbol_op mode_QI_op = {
	.type = KW_MODE,
	.to_mode = to_QI_mode
};

static struct symbol_op mode_HI_op = {
	.type = KW_MODE,
	.to_mode = to_HI_mode
};

static struct symbol_op mode_SI_op = {
	.type = KW_MODE,
	.to_mode = to_SI_mode
};

static struct symbol_op mode_DI_op = {
	.type = KW_MODE,
	.to_mode = to_DI_mode
};

static struct symbol_op mode_TI_op = {
	.type = KW_MODE,
	.to_mode = to_TI_mode
};

static struct symbol_op mode_pointer_op = {
	.type = KW_MODE,
	.to_mode = to_pointer_mode
};

static struct symbol_op mode_word_op = {
	.type = KW_MODE,
	.to_mode = to_word_mode
};

/*
 * Define the keyword and their effects.
 * The entries in the 'typedef' and put in NS_TYPEDEF and
 * are automatically set as reserved keyword while the ones
 * in the 'keyword' table are just put in NS_KEYWORD.
 *
 * The entries are added via the 3 macros:
 *   N() for entries with "name" only,
 *   D() for entries with "name" & "__name__",
 *   A() for entries with "name", "__name" & "__name__",
 *   U() for entries with "__name" & "__name__".
 */
static struct init_keyword {
	const char *name;
	struct symbol_op *op;
	struct symbol *type;
	unsigned long mods;
	int std;
} typedefs[] = {
#define N(I, O,...)	{ I, O,##__VA_ARGS__ }
#define D(I, O,...)	N(I,O,##__VA_ARGS__ ),		\
			N("__" I "__",O,##__VA_ARGS__)
#define A(I, O,...)	N(I,O,##__VA_ARGS__ ),		\
			N("__" I,O,##__VA_ARGS__),	\
			N("__" I "__",O,##__VA_ARGS__)
#define U(I, O,...)	N("__" I,O,##__VA_ARGS__),	\
			N("__" I "__",O,##__VA_ARGS__)
	/* Storage classes */
	N("auto",		&auto_op),
	N("register",		&register_op,	.mods = MOD_REGISTER),
	N("static",		&static_op,	.mods = MOD_STATIC),
	N("extern",		&extern_op,	.mods = MOD_EXTERN),
	N("__thread",		&thread_op),
	N("_Thread_local",	&thread_op),
	N("thread_local",	&thread_op,	.std = STANDARD_C23),
	N("constexpr",		&constexpr_op,	.std = STANDARD_C23),

	A("inline",		&inline_op,	.mods = MOD_INLINE),

	/* Typedef ... */
	N("typedef",		&typedef_op,	.mods = MOD_USERTYPE),
	A("typeof",		&typeof_op),
	A("typeof_unqual",	&typeof_unqual_op),
	N("__auto_type",	&autotype_op),

	/* Type qualifiers */
	A("const",		&const_op,	.mods = MOD_CONST),
	A("volatile",		&volatile_op,	.mods = MOD_VOLATILE),
	A("restrict",		&restrict_op,	.mods = MOD_RESTRICT),

	N("_Atomic",		&atomic_op,	.mods = MOD_ATOMIC),
	N("_Noreturn",		&noreturn_op,	.mods = MOD_NORETURN),
	N("_Alignas",		&alignas_op),
	N("alignas",		&alignas_op,	.std = STANDARD_C23),

	U("attribute",		&attribute_op),

	/* Type specifiers */
	N("struct",		&struct_op),
	N("union",		&union_op),
	N("enum",		&enum_op),

	N("void",		&spec_op,	.type = &void_ctype),
	N("char",		&char_op),
	N("short",		&short_op),
	N("int",		&int_op),
	N("long",		&long_op),
	N("float",		&float_op),
	N("double",		&double_op),
	A("signed",		&signed_op),
	N("unsigned",		&unsigned_op),
	N("__int128",		&int128_op),
	N("_Bool",		&spec_op,	.type = &bool_ctype),
	N("bool",		&spec_op,	.type = &bool_ctype, .std = STANDARD_C23),
	N("_BitInt",		&bitint_op),

	/* Predeclared types */
	N("__builtin_va_list",	&spec_op,	.type = &ptr_ctype),
	N("__builtin_ms_va_list",&spec_op,	.type = &ptr_ctype),
	N("__int128_t",		&spec_op,	.type = &sint128_ctype),
	N("__uint128_t",	&spec_op,	.type = &uint128_ctype),
	N("_Float32",		&spec_op,	.type = &float32_ctype),
	N("_Float32x",		&spec_op,	.type = &float32x_ctype),
	N("_Float64",		&spec_op,	.type = &float64_ctype),
	N("_Float64x",		&spec_op,	.type = &float64x_ctype),
	N("_Float128",		&spec_op,	.type = &float128_ctype),
}, keywords[] = {
	/* Statements */
	N("if",			&if_op),
	N("return",		&return_op),
	N("break",		&loop_iter_op),
	N("continue",		&loop_iter_op),
	N("default",		&default_op),
	N("case",		&case_op),
	N("switch",		&switch_op),
	N("for",		&for_op),
	N("while",		&while_op),
	N("do",			&do_op),
	N("goto",		&goto_op),
	A("asm",		&asm_op),
	N("context",		&context_op),
	N("__context__",	&__context___op),
	N("__range__",		&range_op),
	N("_Static_assert",	&static_assert_op),
	N("static_assert",	&static_assert_op, .std = STANDARD_C23),

	/* Attributes */
	D("packed",		&packed_op),
	D("aligned",		&aligned_op),
	D("cleanup",		&cleanup_op),
	D("nocast",		&attr_mod_op,		.mods = MOD_NOCAST),
	D("noderef",		&attr_mod_op,		.mods = MOD_NODEREF),
	D("safe",		&attr_mod_op,		.mods = MOD_SAFE),
	D("unused",		&attr_mod_op,		.mods = MOD_UNUSED),
	D("maybe_unused",	&attr_mod_op,		.mods = MOD_UNUSED),
	D("externally_visible",	&attr_mod_op,		.mods = MOD_EXT_VISIBLE),
	D("weak",		&attr_mod_op,		.mods = MOD_WEAK),
	D("nonstring",		&attr_mod_op,		.mods = MOD_NONSTRING),
	D("force",		&attr_force_op),
	D("bitwise",		&attr_bitwise_op,	.mods = MOD_BITWISE),
	D("address_space",	&address_space_op),
	D("designated_init",	&designated_init_op),
	D("transparent_union",	&transparent_union_op),
	D("noreturn",		&attr_fun_op,		.mods = MOD_NORETURN),
	D("_Noreturn",		&attr_fun_op,		.mods = MOD_NORETURN),
	D("pure",		&attr_fun_op,		.mods = MOD_PURE),
	A("const",		&attr_fun_op,		.mods = MOD_FCONST),
	D("gnu_inline",		&attr_fun_op,		.mods = MOD_GNU_INLINE),
	D("nodiscard",		&ignore_attr_op),
	D("fallthrough",	&ignore_attr_op),
	D("unsequenced",	&attr_fun_op,		.mods = MOD_FCONST),
	D("reproducible",	&attr_fun_op,		.mods = MOD_PURE),

	/* Modes */
	D("mode",		&mode_op),
	D("QI",			&mode_QI_op),
	D("HI",			&mode_HI_op),
	D("SI",			&mode_SI_op),
	D("DI",			&mode_DI_op),
	D("TI",			&mode_TI_op),
	D("byte",		&mode_QI_op),
	D("pointer",		&mode_pointer_op),
	D("word",		&mode_word_op),
};


static const char *ignored_attributes[] = {

#define GCC_ATTR(x)		\
	STRINGIFY(x), 		\
	STRINGIFY(__##x##__),

#include "gcc-attr-list.h"

#undef GCC_ATTR

	"bounded",
	"__bounded__",
	"__noclone",
	"__nonnull",
	"__nothrow",
};


static void init_keyword(int stream, struct init_keyword *kw, enum namespace ns)
{
	struct symbol *sym = create_symbol(stream, kw->name, SYM_KEYWORD, ns);
	sym->ident->keyword = 1;
	sym->ident->reserved |= (ns == NS_TYPEDEF);
	sym->ctype.modifiers = kw->mods;
	sym->ctype.base_type = kw->type;
	sym->op = kw->op;
}

static int parser_stream;

void init_parser(int stream)
{
	int i;

	parser_stream = stream;
	for (i = 0; i < ARRAY_SIZE(typedefs); i++) {
		if (typedefs[i].std)
			continue;
		init_keyword(stream, &typedefs[i], NS_TYPEDEF);
	}
	for (i = 0; i < ARRAY_SIZE(keywords); i++) {
		if (keywords[i].std)
			continue;
		init_keyword(stream, &keywords[i], NS_KEYWORD);
	}

	for (i = 0; i < ARRAY_SIZE(ignored_attributes); i++) {
		const char * name = ignored_attributes[i];
		struct symbol *sym = create_symbol(stream, name, SYM_KEYWORD,
						   NS_KEYWORD);
		if (!sym->op) {
			sym->ident->keyword = 1;
			sym->op = &ignore_attr_op;
		}
	}
}

void init_parser_finalize(void)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(typedefs); i++) {
		if (typedefs[i].std && standard >= typedefs[i].std)
			init_keyword(parser_stream, &typedefs[i], NS_TYPEDEF);
	}
	for (i = 0; i < ARRAY_SIZE(keywords); i++) {
		if (keywords[i].std && standard >= keywords[i].std)
			init_keyword(parser_stream, &keywords[i], NS_KEYWORD);
	}
	if (standard >= STANDARD_C23) {
		static_assert_ident.reserved = 1;
		alignof_ident.reserved = 1;
		true_ident.reserved = 1;
		false_ident.reserved = 1;
		nullptr_ident.reserved = 1;
	}
}

static struct token *skip_to(struct token *token, int op)
{
	while (!match_op(token, op) && !eof_token(token))
		token = token->next;
	return token;
}

static struct token bad_token = { .pos.type = TOKEN_BAD };
struct token *expect(struct token *token, int op, const char *where)
{
	if (!match_op(token, op)) {
		if (token != &bad_token) {
			bad_token.next = token;
			sparse_error(token->pos, "Expected %s %s", show_special(op), where);
			sparse_error(token->pos, "got %s", show_token(token));
		}
		if (op == ';')
			return skip_to(token, op);
		return &bad_token;
	}
	return token->next;
}

///
// issue an error message on new parsing errors
// @token: the current token
// @errmsg: the error message
// If the current token is from a previous error, an error message
// has already been issued, so nothing more is done.
// Otherwise, @errmsg is displayed followed by the current token.
static void unexpected(struct token *token, const char *errmsg)
{
	if (token == &bad_token)
		return;
	sparse_error(token->pos, "%s", errmsg);
	sparse_error(token->pos, "got %s", show_token(token));
}

// Add a symbol to the list of function-local symbols
static void fn_local_symbol(struct symbol *sym)
{
	if (function_symbol_list)
		add_symbol(function_symbol_list, sym);
}

struct statement *alloc_statement(struct position pos, int type)
{
	struct statement *stmt = __alloc_statement(0);
	stmt->type = type;
	stmt->pos = pos;
	return stmt;
}

static struct token *struct_declaration_list(struct token *token, struct symbol_list **list);

static void apply_mod(struct position *pos, unsigned long *mods, unsigned long mod);
static void apply_ctype(struct position pos, struct ctype *dst, struct ctype *src);

static bool needs_deferred_typeof_mode(const struct symbol *sym)
{
	while (sym) {
		if (sym->type == SYM_TYPEOF || sym->type == SYM_TYPEOF_UNQUAL ||
		    sym->typeof_resolved)
			return true;
		if (sym->type != SYM_NODE && sym->type != SYM_RESTRICT)
			return false;
		sym = sym->ctype.base_type;
	}
	return false;
}

static void apply_modifiers(struct position pos, struct decl_state *ctx)
{
	struct symbol *ctype;
	if (!ctx->mode)
		return;
	if (ctx->ctype.base_type &&
	    ctx->ctype.base_type->type != SYM_FN &&
	    (needs_deferred_typeof_mode(ctx->ctype.base_type) ||
	     ctx->type_accessed_syms)) {
		struct symbol *wrap = alloc_symbol(pos, SYM_TYPEOF);
		wrap->ctype.base_type = ctx->ctype.base_type;
		sym_extra_set(wrap, typeof_mode, ctx->mode);
		if (ctx->type_accessed_syms)
			concat_symbol_list(ctx->type_accessed_syms,
					   &sym_ensure_extra(wrap)->type_accessed_syms);
		ctx->ctype.base_type = wrap;
		return;
	}
	ctype = ctx->mode->to_mode(ctx->ctype.base_type);
	if (!ctype)
		sparse_error(pos, "don't know how to apply mode to %s",
				show_typename(ctx->ctype.base_type));
	else
		ctx->ctype.base_type = ctype;
	
}

static void apply_bitwise(struct position pos, struct decl_state *ctx)
{
	struct symbol *type;

	if (!(ctx->ctype.modifiers & MOD_BITWISE))
		return;
	ctx->ctype.modifiers &= ~MOD_BITWISE;
	if (ctx->ctype.base_type && ctx->ctype.base_type->type == SYM_BITFIELD) {
		struct symbol *bf = ctx->ctype.base_type;
		struct decl_state bf_ctx = {
			.ctype = bf->ctype,
		};

		bf_ctx.ctype.modifiers |= MOD_BITWISE;
		apply_bitwise(pos, &bf_ctx);
		bf->ctype = bf_ctx.ctype;
		if (needs_deferred_typeof_mode(bf->ctype.base_type)) {
			if (!bf->deferred_typeof_check && !in_preamble(bf)) {
				bf->deferred_typeof_check = 1;
				defer_check_duplicates(bf);
			}
		} else {
			if (bf->ctype.base_type &&
			    bf->ctype.base_type != &bad_ctype)
				sparse_error(pos,
					     "invalid bitfield specifier for type %s.",
					     show_typename(bf->ctype.base_type));
			ctx->ctype.base_type = bf->ctype.base_type;
		}
		return;
	}
	if (is_deferred_typeof(ctx->ctype.base_type) ||
	    (ctx->ctype.base_type && ctx->ctype.base_type->type == SYM_ENUM &&
	     (!ctx->ctype.base_type->ctype.base_type ||
	      ctx->ctype.base_type->ctype.base_type == &incomplete_ctype))) {
		type = alloc_symbol(pos, SYM_RESTRICT);
		type->ctype.base_type = ctx->ctype.base_type;
		type->scope = block_scope;
		type->examined = 0;
		ctx->ctype.base_type = type;
		return;
	}
	if (ctx->ctype.base_type && ctx->ctype.base_type->type == SYM_ENUM &&
	    ctx->ctype.base_type->ctype.base_type &&
	    ctx->ctype.base_type->ctype.base_type->type == SYM_RESTRICT &&
	    ctx->ctype.base_type->ctype.base_type->enum_tag_restrict)
		return;
	if (!ctx->ctype.base_type || !is_int_type(ctx->ctype.base_type)) {
		sparse_error(pos, "invalid modifier");
		return;
	}
	type = alloc_symbol(pos, SYM_BASETYPE);
	sym_copy(type, ctx->ctype.base_type);
	type->aux = NULL;
	type->ctype.base_type = ctx->ctype.base_type;
	type->type = SYM_RESTRICT;
	type->scope = block_scope;
	type->typeof_resolved = 0;
	type->typeof_unqual_resolved = 0;
	type->typeof_resolving = 0;
	type->deferred_typeof_check = 0;
	sym_extra_set(type, type_accessed_syms, NULL);
	type->examined = 0;
	ctx->ctype.base_type = type;
	if (type->bit_size > 0 && type->bit_size < bits_in_int &&
	    !is_bitint_type(type))
		create_fouled(type);
}

static void reject_bitwise_modifier(struct position pos, unsigned long *mods)
{
	if (*mods & MOD_BITWISE) {
		sparse_error(pos, "invalid modifier");
		*mods &= ~MOD_BITWISE;
	}
}

static struct symbol * alloc_indirect_symbol(struct position pos, struct ctype *ctype, int type)
{
	struct symbol *sym = alloc_symbol(pos, type);

	sym->ctype.base_type = ctype->base_type;
	sym->ctype.modifiers = ctype->modifiers;

	ctype->base_type = sym;
	ctype->modifiers = 0;
	return sym;
}

/*
 * Wrap ctype with a SYM_FN or SYM_ARRAY while keeping modifiers belonging
 * to an enclosing SYM_PTR or explicit keep_mask on ctype rather than
 * moving them onto the indirect symbol.
 */
static struct symbol *alloc_declarator_symbol(struct position pos,
					      struct ctype *ctype,
					      const struct symbol *ctype_owner,
					      int type,
					      unsigned long keep_mask)
{
	unsigned long keep = ctype->modifiers & keep_mask;
	struct symbol *sym;

	reject_bitwise_modifier(pos, &ctype->modifiers);
	if (ctype_owner && ctype_owner->type == SYM_PTR)
		keep |= ctype->modifiers & (MOD_NODEREF | MOD_SAFE);
	sym = alloc_indirect_symbol(pos, ctype, type);
	if (keep) {
		sym->ctype.modifiers &= ~keep;
		ctype->modifiers |= keep;
	}
	return sym;
}

/*
 * NOTE! NS_LABEL is not just a different namespace,
 * it also ends up using function scope instead of the
 * regular symbol scope.
 */
struct symbol *label_symbol(struct token *token, int used)
{
	struct symbol *sym = lookup_symbol(token->ident, NS_LABEL);
	if (!sym) {
		sym = alloc_symbol(token->pos, SYM_LABEL);
		bind_symbol(sym, token->ident, NS_LABEL);
		if (used)
			sym->used = 1;
		fn_local_symbol(sym);
	}
	return sym;
}

static struct symbol *canonical_enum_underlying_type(struct symbol *sym)
{
	while (sym && (sym->type == SYM_NODE || sym->type == SYM_RESTRICT))
		sym = sym->ctype.base_type;
	return canonical_int_type(sym);
}

static bool has_enum_type_specifier(struct token *token)
{
	struct token *next;

	if (!match_op(token, ':'))
		return false;
	next = skip_attributes(token->next);
	return lookup_type(next) != 0;
}

static struct expression *preamble_eval_expr(struct expression *expr)
{
	if (expr && first_file_stream == INT_MAX) {
		struct expression *probe = clone_probe_expr_readonly(expr);
		if (probe)
			return probe;
	}
	return expr;
}

static struct token *parse_isolated_typename(struct token *token,
					     struct symbol **sym)
{
	unsigned int saved = context_dependent_exprs;

	token = typename(token, sym, NULL);
	check_typename_storage(*sym);
	if (*sym && first_file_stream == INT_MAX) {
		struct symbol *probe = clone_probe_symbol_readonly(*sym);
		if (probe)
			*sym = probe;
	}
	*sym = examine_symbol_type(*sym);
	context_dependent_exprs = saved;
	return token;
}

static bool expr_is_power_of_two(const struct expression *eval)
{
	if (!eval || eval->type != EXPR_VALUE)
		return true;
	if (eval->value_neg)
		return false;
	if (eval->value_hi)
		return !eval->value &&
		       !(eval->value_hi & (eval->value_hi - 1));
	return !eval->value || !(eval->value & (eval->value - 1));
}

static bool expr_value_lt(const struct expression *a,
			  const struct expression *b,
			  long long aval, long long bval)
{
	if (a && b && a->type == EXPR_VALUE && b->type == EXPR_VALUE &&
	    a->ctype && b->ctype) {
		bool aneg = a->value_neg ||
			    (is_signed_type(a->ctype) && !a->value_hi &&
			     (long long)a->value < 0);
		bool bneg = b->value_neg ||
			    (is_signed_type(b->ctype) && !b->value_hi &&
			     (long long)b->value < 0);
		unsigned long long ahi, bhi;

		if (aneg != bneg)
			return aneg;
		ahi = (aneg && !a->value_hi &&
		       effective_int_width(a->ctype) <= 64) ?
		      ~0ULL : a->value_hi;
		bhi = (bneg && !b->value_hi &&
		       effective_int_width(b->ctype) <= 64) ?
		      ~0ULL : b->value_hi;
		if (ahi != bhi)
			return ahi < bhi;
		return a->value < b->value;
	}
	return aval < bval;
}

static long long const_nonneg_expression_value_eval(struct expression *expr,
						    struct expression **out)
{
	struct expression *eval = preamble_eval_expr(expr);
	long long val = const_expression_value(eval);

	if (out)
		*out = eval;
	if (val < 0 && eval && eval->type == EXPR_VALUE && eval->ctype &&
	    !is_signed_type(eval->ctype))
		return LLONG_MAX;
	return val;
}

static long long const_nonneg_expression_value(struct expression *expr)
{
	return const_nonneg_expression_value_eval(expr, NULL);
}

static struct token *parse_parens_const_value(struct token *token,
					      const char *where,
					      long long *val,
					      bool *has_expr,
					      bool *is_pow2)
{
	struct expression *expr = NULL;
	unsigned int saved = context_dependent_exprs;

	token = parens_expression(token, &expr, where);
	if (expr) {
		struct expression *eval = NULL;

		*val = const_nonneg_expression_value_eval(expr, &eval);
		if (is_pow2)
			*is_pow2 = expr_is_power_of_two(eval);
	} else if (is_pow2) {
		*is_pow2 = true;
	}
	context_dependent_exprs = saved;
	if (has_expr)
		*has_expr = expr != NULL;
	return token;
}

static struct token *parse_enum_underlying_type(struct token *token,
						struct symbol **out)
{
	struct symbol *underlying = NULL;

	if (standard < STANDARD_C23 && Wpedantic)
		warning(token->pos,
			"ISO C does not support specifying 'enum' underlying types before C23");
	token = parse_isolated_typename(token->next, &underlying);
	if (!underlying || !is_int_type(underlying) ||
	    is_enum_type(underlying) || is_bitint_type(underlying)) {
		sparse_error(token->pos, "invalid 'enum' underlying type");
		underlying = &int_ctype;
	}
	*out = canonical_enum_underlying_type(underlying);
	return token;
}

static void set_enum_fixed_type(struct symbol *sym, struct symbol *underlying)
{
	sym->fixed_type = 1;
	sym->ctype.base_type = underlying;
	sym->ctype.modifiers |= underlying->ctype.modifiers & MOD_UNSIGNED;
	if (underlying == &bool_ctype)
		sym->bit_size = bits_to_bytes(bits_in_bool) * bits_in_char;
	else
		sym->bit_size = underlying->bit_size;
	sym->ctype.alignment = underlying->ctype.alignment;
	sym->rank = underlying->rank;
}

static bool type_has_typeof(struct symbol *sym);

static void add_unique_typedef_user(struct symbol *src, struct symbol *user)
{
	struct symbol *u;

	if (!src || !user || src == user)
		return;
	FOR_EACH_PTR(sym_extra_get(src, typedef_users), u) {
		if (u == user)
			return;
	} END_FOR_EACH_PTR(u);
	add_symbol(&sym_ensure_extra(src)->typedef_users, user);
}

static void attach_fn_typedef_deps(struct symbol *decl);

static void attach_typedef_user(struct symbol *sym, struct symbol *td,
				struct symbol *td_base)
{
	struct symbol *owner = sym;
	struct symbol *old_base;
	bool seen_unqual = false;
	int depth = 0;

	if (!sym || !td || td->namespace != NS_TYPEDEF ||
	    (!td->deferred_typeof_check && !td->typedef_user_chain &&
	     !type_has_typeof(td) &&
	     !has_unprototyped_fn(td->ctype.base_type, 0)) ||
	    td->deferred_dup_done)
		return;
	if (in_preamble(td) && in_preamble(owner)) {
		if (sym_extra_get(td, visible_same) &&
		    has_unprototyped_fn(td->ctype.base_type, 0) &&
		    owner->type == SYM_NODE)
			sym_extra_set(owner, typedef_source, td);
		return;
	}
	old_base = td->ctype.base_type;
	if (!old_base)
		return;
	while (sym && depth++ < 64) {
		if (sym->type == SYM_TYPEOF_UNQUAL)
			seen_unqual = true;
		else if (sym->type == SYM_PTR || sym->type == SYM_FN)
			seen_unqual = false;
		if (sym->ctype.base_type == old_base ||
		    (td_base && sym->ctype.base_type == td_base)) {
			if (seen_unqual)
				sym->typeof_unqual_resolved = 1;
			if (owner->type == SYM_NODE) {
				if (owner->namespace == NS_TYPEDEF)
					owner->typedef_user_chain = 1;
				sym_extra_set(owner, typedef_source, td);
			}
			add_unique_typedef_user(td, sym);
			if (sym != owner && owner->type == SYM_NODE)
				add_unique_typedef_user(sym, owner);
			return;
		}
		if (sym->type != SYM_NODE && sym->type != SYM_PTR &&
		    sym->type != SYM_ARRAY && sym->type != SYM_FN &&
		    sym->type != SYM_RESTRICT && sym->type != SYM_BITFIELD &&
		    ((sym->type != SYM_TYPEOF &&
		      sym->type != SYM_TYPEOF_UNQUAL) || sym->initializer))
			return;
		sym = sym->ctype.base_type;
	}
}

static void propagate_or_reject_tag_bitwise(struct position pos, enum type type,
					      struct decl_state *ctx,
					      unsigned long mods)
{
	if (!(mods & MOD_BITWISE))
		return;
	if (type == SYM_ENUM)
		apply_mod(&pos, &ctx->ctype.modifiers, MOD_BITWISE);
	else
		sparse_error(pos, "invalid modifier");
}

struct tu_bitwise_enum {
	struct symbol *sym;
	struct position orig_pos;
	struct position orig_endpos;
	struct symbol *orig_base;
	struct symbol_list *orig_symbol_list;
	struct range orig_range;
	int orig_bit_size;
	int orig_rank;
	unsigned long orig_modifiers;
	struct ident *orig_as;
	unsigned long orig_alignment;
	unsigned int orig_explicit_alignment;
	unsigned int orig_has_aligned:1;
	unsigned int orig_packed:1;
	unsigned int orig_fixed_type:1;
	unsigned int orig_has_mode:1;
	unsigned int orig_designated_init:1;
	unsigned int orig_transparent_union:1;
	unsigned int orig_defined:1;
	unsigned int orig_examined:1;
	unsigned int orig_examined_once:1;
	unsigned int orig_enum_mix_bitwise:1;
	unsigned int orig_enum_bitwise:1;
	unsigned int suspend_only:1;
	unsigned int post_def_attrs_saved:1;
	unsigned int post_def_designated_init:1;
	unsigned int post_def_transparent_union:1;
	unsigned int orig_enum_bitwise_tu_gen;
	unsigned int orig_defined_gen;
	unsigned int post_def_defined_gen;
	unsigned int orig_attr_gen;
	unsigned int post_def_attr_gen;
};

struct tu_preamble_enum_save;

static struct tu_bitwise_enum *tu_bitwise_enums;
static unsigned int nr_tu_bitwise_enums;
static unsigned int cap_tu_bitwise_enums;

static void snapshot_tu_preamble_enum(struct tu_bitwise_enum *dst,
				      struct symbol *esym)
{
	*dst = (struct tu_bitwise_enum){
		.sym = esym,
		.orig_pos = esym->pos,
		.orig_endpos = esym->endpos,
		.orig_base = esym->ctype.base_type,
		.orig_symbol_list = esym->symbol_list,
		.orig_range = sym_get_range(esym),
		.orig_bit_size = esym->bit_size,
		.orig_rank = esym->rank,
		.orig_modifiers = esym->ctype.modifiers,
		.orig_as = esym->ctype.as,
		.orig_alignment = esym->ctype.alignment,
		.orig_explicit_alignment = esym->explicit_alignment,
		.orig_has_aligned = esym->has_aligned,
		.orig_packed = esym->packed,
		.orig_fixed_type = esym->fixed_type,
		.orig_has_mode = esym->has_mode,
		.orig_designated_init = esym->designated_init,
		.orig_transparent_union = esym->transparent_union,
		.orig_defined = esym->defined,
		.orig_examined = esym->examined,
		.orig_examined_once = esym->examined_once,
		.orig_enum_mix_bitwise = esym->enum_mix_bitwise,
		.orig_enum_bitwise = esym->enum_bitwise,
		.orig_enum_bitwise_tu_gen = sym_extra_get(esym, enum_bitwise_tu_gen),
		.orig_defined_gen = esym->defined_gen,
		.orig_attr_gen = sym_extra_get(esym, attr_gen),
	};
}

static void restore_tu_preamble_enum_full(struct symbol *esym,
					  const struct tu_bitwise_enum *e,
					  bool restore_examined)
{
	esym->pos = e->orig_pos;
	esym->endpos = e->orig_endpos;
	esym->ctype.base_type = e->orig_base;
	esym->symbol_list = e->orig_symbol_list;
	sym_set_range(esym, e->orig_range);
	esym->bit_size = e->orig_bit_size;
	esym->rank = e->orig_rank;
	esym->ctype.modifiers = e->orig_modifiers;
	esym->ctype.as = e->orig_as;
	esym->ctype.alignment = e->orig_alignment;
	esym->explicit_alignment = e->orig_explicit_alignment;
	esym->has_aligned = e->orig_has_aligned;
	esym->packed = e->orig_packed;
	esym->fixed_type = e->orig_fixed_type;
	esym->has_mode = e->orig_has_mode;
	esym->designated_init = e->orig_designated_init;
	esym->transparent_union = e->orig_transparent_union;
	esym->defined = e->orig_defined;
	esym->enum_mix_bitwise = e->orig_enum_mix_bitwise;
	esym->enum_bitwise = e->orig_enum_bitwise;
	sym_extra_set(esym, enum_bitwise_tu_gen, e->orig_enum_bitwise_tu_gen);
	esym->defined_gen = e->orig_defined_gen;
	sym_extra_set(esym, attr_gen, e->orig_attr_gen);
	esym->examined = restore_examined ? e->orig_examined : 0;
	esym->examined_once = restore_examined ? e->orig_examined_once : 0;
}

static void save_tu_preamble_enum_snap(const struct tu_bitwise_enum *snap)
{
	unsigned int i;

	if (!snap || !snap->sym || !input_stream_tu_gen)
		return;
	for (i = 0; i < nr_tu_bitwise_enums; i++) {
		struct tu_bitwise_enum *e = &tu_bitwise_enums[i];

		if (e->sym == snap->sym) {
			if (e->suspend_only && !snap->suspend_only &&
			    snap->orig_defined && !e->post_def_attrs_saved) {
				e->post_def_attrs_saved = 1;
				e->post_def_designated_init =
					snap->orig_designated_init;
				e->post_def_transparent_union =
					snap->orig_transparent_union;
				e->post_def_defined_gen =
					snap->orig_defined_gen;
				e->post_def_attr_gen =
					snap->orig_attr_gen;
			}
			return;
		}
	}
	if (nr_tu_bitwise_enums == cap_tu_bitwise_enums) {
		unsigned int ncap = cap_tu_bitwise_enums ?
				    cap_tu_bitwise_enums * 2 : 8;
		struct tu_bitwise_enum *n =
			realloc(tu_bitwise_enums, ncap * sizeof(*n));
		if (!n)
			return;
		tu_bitwise_enums = n;
		cap_tu_bitwise_enums = ncap;
	}
	tu_bitwise_enums[nr_tu_bitwise_enums++] = *snap;
}

static bool promote_tu_preamble_enum_suspend_only(const struct symbol *esym)
{
	unsigned int i;

	if (!esym || !input_stream_tu_gen)
		return false;
	for (i = 0; i < nr_tu_bitwise_enums; i++) {
		struct tu_bitwise_enum *e = &tu_bitwise_enums[i];

		if (e->sym == esym && !e->suspend_only && !e->orig_defined) {
			e->suspend_only = 1;
			return true;
		}
	}
	return false;
}

static void save_tu_preamble_enum(struct symbol *esym)
{
	struct tu_bitwise_enum snap;

	if (!esym || !input_stream_tu_gen ||
	    (!in_preamble(esym) && !in_earlier_translation_unit(esym)))
		return;
	snapshot_tu_preamble_enum(&snap, esym);
	save_tu_preamble_enum_snap(&snap);
}

int tu_preamble_enum_kind(const struct symbol *esym)
{
	unsigned int i;

	if (!esym)
		return 0;
	for (i = 0; i < nr_tu_bitwise_enums; i++) {
		if (tu_bitwise_enums[i].sym == esym &&
		    !tu_bitwise_enums[i].orig_defined)
			return tu_bitwise_enums[i].suspend_only ? 1 : 2;
	}
	return 0;
}

bool is_tu_preamble_enum(const struct symbol *esym)
{
	return tu_preamble_enum_kind(esym) != 0;
}

struct tu_collapsed_restrict {
	struct symbol *sym;
	struct ident *orig_ident;
	struct ctype orig_ctype;
	int orig_bit_size;
	int orig_rank;
	unsigned int orig_explicit_alignment;
	unsigned int orig_typedef_alignment;
	unsigned int orig_container_align;
	unsigned int orig_has_aligned:1;
	unsigned int orig_has_alignas:1;
	unsigned int orig_packed:1;
	unsigned int orig_typedef_align_locked:1;
	struct symbol *f;
	struct ident *f_orig_ident;
	struct ctype f_orig_ctype;
	int f_orig_bit_size;
	int f_orig_rank;
	unsigned int f_orig_explicit_alignment;
	unsigned int f_orig_typedef_alignment;
	unsigned int f_orig_container_align;
	unsigned int f_orig_has_aligned:1;
	unsigned int f_orig_has_alignas:1;
	unsigned int f_orig_packed:1;
	unsigned int f_orig_typedef_align_locked:1;
};

static struct tu_collapsed_restrict *tu_collapsed_restricts;
static unsigned int nr_tu_collapsed_restricts;
static unsigned int cap_tu_collapsed_restricts;

struct tu_preamble_node {
	struct symbol *sym;
	struct ctype orig_ctype;
	int orig_bit_size;
	int orig_rank;
	unsigned long orig_offset;
	unsigned int orig_explicit_alignment;
	unsigned int orig_typedef_alignment;
	unsigned int orig_container_align;
	unsigned int orig_has_aligned:1;
	unsigned int orig_has_alignas:1;
	unsigned int orig_packed:1;
	unsigned int orig_typedef_align_locked:1;
	unsigned int orig_needs_reexam:1;
	unsigned int suspend_only:1;
};

static struct tu_preamble_node *tu_preamble_nodes;
static unsigned int nr_tu_preamble_nodes;
static unsigned int cap_tu_preamble_nodes;

void record_tu_collapsed_restrict(struct symbol *sym, struct symbol *f)
{
	unsigned int i;

	if (!sym)
		return;
	for (i = 0; i < nr_tu_collapsed_restricts; i++) {
		if (tu_collapsed_restricts[i].sym == sym)
			return;
	}
	if (nr_tu_collapsed_restricts == cap_tu_collapsed_restricts) {
		unsigned int ncap = cap_tu_collapsed_restricts ?
				    cap_tu_collapsed_restricts * 2 : 8;
		struct tu_collapsed_restrict *n =
			realloc(tu_collapsed_restricts, ncap * sizeof(*n));
		if (!n)
			return;
		tu_collapsed_restricts = n;
		cap_tu_collapsed_restricts = ncap;
	}
	{
		struct tu_collapsed_restrict rec = {
			.sym = sym,
			.orig_ident = sym->ident,
			.orig_ctype = sym->ctype,
			.orig_bit_size = sym->bit_size,
			.orig_rank = sym->rank,
			.orig_explicit_alignment = sym->explicit_alignment,
			.orig_typedef_alignment = sym->typedef_alignment,
			.orig_container_align = sym_extra_get(sym, container_align),
			.orig_has_aligned = sym->has_aligned,
			.orig_has_alignas = sym->has_alignas,
			.orig_packed = sym->packed,
			.orig_typedef_align_locked = sym->typedef_align_locked,
			.f = f,
		};

		rec.orig_ctype.contexts = NULL;
		concat_ptr_list((struct ptr_list *)sym->ctype.contexts,
				(struct ptr_list **)&rec.orig_ctype.contexts);
		if (f) {
			rec.f_orig_ident = f->ident;
			rec.f_orig_ctype = f->ctype;
			rec.f_orig_ctype.contexts = NULL;
			concat_ptr_list((struct ptr_list *)f->ctype.contexts,
					(struct ptr_list **)&rec.f_orig_ctype.contexts);
			rec.f_orig_bit_size = f->bit_size;
			rec.f_orig_rank = f->rank;
			rec.f_orig_explicit_alignment = f->explicit_alignment;
			rec.f_orig_typedef_alignment = f->typedef_alignment;
			rec.f_orig_container_align = sym_extra_get(f, container_align);
			rec.f_orig_has_aligned = f->has_aligned;
			rec.f_orig_has_alignas = f->has_alignas;
			rec.f_orig_packed = f->packed;
			rec.f_orig_typedef_align_locked = f->typedef_align_locked;
		}
		tu_collapsed_restricts[nr_tu_collapsed_restricts++] = rec;
	}
}

void record_tu_preamble_node(struct symbol *sym, bool suspend_only)
{
	unsigned int i;

	if (!sym)
		return;
	for (i = 0; i < nr_tu_preamble_nodes; i++) {
		if (tu_preamble_nodes[i].sym == sym) {
			if (!suspend_only)
				tu_preamble_nodes[i].suspend_only = 0;
			return;
		}
	}
	if (nr_tu_preamble_nodes == cap_tu_preamble_nodes) {
		unsigned int ncap = cap_tu_preamble_nodes ?
				    cap_tu_preamble_nodes * 2 : 8;
		struct tu_preamble_node *n =
			realloc(tu_preamble_nodes, ncap * sizeof(*n));
		if (!n)
			return;
		tu_preamble_nodes = n;
		cap_tu_preamble_nodes = ncap;
	}
	{
		struct tu_preamble_node rec = {
			.sym = sym,
			.orig_ctype = sym->ctype,
			.orig_bit_size = sym->bit_size,
			.orig_rank = sym->rank,
			.orig_offset = sym->offset,
			.orig_explicit_alignment = sym->explicit_alignment,
			.orig_typedef_alignment = sym->typedef_alignment,
			.orig_container_align = sym_extra_get(sym, container_align),
			.orig_has_aligned = sym->has_aligned,
			.orig_has_alignas = sym->has_alignas,
			.orig_packed = sym->packed,
			.orig_typedef_align_locked = sym->typedef_align_locked,
			.orig_needs_reexam = sym->needs_reexam,
			.suspend_only = suspend_only,
		};

		rec.orig_ctype.contexts = NULL;
		concat_ptr_list((struct ptr_list *)sym->ctype.contexts,
				(struct ptr_list **)&rec.orig_ctype.contexts);
		tu_preamble_nodes[nr_tu_preamble_nodes++] = rec;
	}
}

struct tu_collapsed_restrict_save {
	struct symbol *sym;
	enum type type;
	struct ident *ident;
	struct ctype ctype;
	int bit_size;
	int rank;
	void *aux;
	unsigned int explicit_alignment;
	unsigned int typedef_alignment;
	unsigned int container_align;
	unsigned int has_aligned:1;
	unsigned int has_alignas:1;
	unsigned int packed:1;
	unsigned int typedef_align_locked:1;
	unsigned int tu_collapsed_restrict:1;
	unsigned int examined:1;
	unsigned int examined_once:1;
	unsigned int needs_reexam:1;
	struct symbol *f;
	enum type f_type;
	struct ident *f_ident;
	struct ctype f_ctype;
	int f_bit_size;
	int f_rank;
	void *f_aux;
	unsigned int f_explicit_alignment;
	unsigned int f_typedef_alignment;
	unsigned int f_container_align;
	unsigned int f_has_aligned:1;
	unsigned int f_has_alignas:1;
	unsigned int f_packed:1;
	unsigned int f_typedef_align_locked:1;
	unsigned int f_tu_collapsed_restrict:1;
	unsigned int f_examined:1;
	unsigned int f_examined_once:1;
	unsigned int f_needs_reexam:1;
};

struct tu_preamble_node_save {
	struct symbol *sym;
	struct ctype ctype;
	int bit_size;
	int rank;
	unsigned long offset;
	void *aux;
	unsigned int explicit_alignment;
	unsigned int typedef_alignment;
	unsigned int container_align;
	unsigned int has_aligned:1;
	unsigned int has_alignas:1;
	unsigned int packed:1;
	unsigned int typedef_align_locked:1;
	unsigned int needs_reexam:1;
	unsigned int examined:1;
	unsigned int examined_once:1;
	unsigned int layout_frozen:1;
	unsigned int frozen_tu_gen;
};

struct tu_preamble_enum_save {
	unsigned int nr;
	struct tu_bitwise_enum *saved;
	unsigned int nr_collapsed;
	struct tu_collapsed_restrict_save *saved_collapsed;
	unsigned int nr_nodes;
	struct tu_preamble_node_save *saved_nodes;
};

struct tu_preamble_enum_save *suspend_tu_preamble_enums(void)
{
	struct tu_preamble_enum_save *s;
	unsigned int i;

	if (!nr_tu_bitwise_enums && !nr_tu_collapsed_restricts &&
	    !nr_tu_preamble_nodes)
		return NULL;
	s = calloc(1, sizeof(*s));
	if (!s)
		return NULL;
	if (nr_tu_bitwise_enums) {
		s->saved = calloc(nr_tu_bitwise_enums, sizeof(*s->saved));
		if (!s->saved) {
			free(s);
			return NULL;
		}
		s->nr = nr_tu_bitwise_enums;
		for (i = 0; i < nr_tu_bitwise_enums; i++) {
			struct tu_bitwise_enum *e = &tu_bitwise_enums[i];
			struct symbol *esym = e->sym;

			snapshot_tu_preamble_enum(&s->saved[i], esym);
			if (!e->orig_defined) {
				restore_tu_preamble_enum_full(esym, e, false);
			} else {
				esym->designated_init = e->orig_designated_init;
				esym->transparent_union = e->orig_transparent_union;
				esym->defined_gen = e->orig_defined_gen;
				sym_extra_set(esym, attr_gen, e->orig_attr_gen);
			}
		}
	}
	if (nr_tu_collapsed_restricts) {
		s->saved_collapsed = calloc(nr_tu_collapsed_restricts,
					    sizeof(*s->saved_collapsed));
		if (!s->saved_collapsed) {
			resume_tu_preamble_enums(s);
			return NULL;
		}
		s->nr_collapsed = nr_tu_collapsed_restricts;
		for (i = 0; i < nr_tu_collapsed_restricts; i++) {
			struct tu_collapsed_restrict *r =
				&tu_collapsed_restricts[i];
			struct symbol *sym = r->sym;
			struct symbol *f = r->f;
			struct tu_collapsed_restrict_save *sc =
				&s->saved_collapsed[i];

			*sc = (struct tu_collapsed_restrict_save){
				.sym = sym,
				.type = sym->type,
				.ident = sym->ident,
				.ctype = sym->ctype,
				.bit_size = sym->bit_size,
				.rank = sym->rank,
				.aux = sym->aux,
				.explicit_alignment = sym->explicit_alignment,
				.typedef_alignment = sym->typedef_alignment,
				.container_align = sym_extra_get(sym, container_align),
				.has_aligned = sym->has_aligned,
				.has_alignas = sym->has_alignas,
				.packed = sym->packed,
				.typedef_align_locked = sym->typedef_align_locked,
				.tu_collapsed_restrict = sym->tu_collapsed_restrict,
				.examined = sym->examined,
				.examined_once = sym->examined_once,
				.needs_reexam = sym->needs_reexam,
				.f = f,
			};
			sym->type = SYM_RESTRICT;
			sym->ident = r->orig_ident;
			sym->ctype = r->orig_ctype;
			sym->ctype.contexts = NULL;
			concat_ptr_list((struct ptr_list *)r->orig_ctype.contexts,
					(struct ptr_list **)&sym->ctype.contexts);
			sym->bit_size = r->orig_bit_size;
			sym->rank = r->orig_rank;
			sym->aux = NULL;
			sym->explicit_alignment = r->orig_explicit_alignment;
			sym->typedef_alignment = r->orig_typedef_alignment;
			sym_extra_set(sym, container_align, r->orig_container_align);
			sym->has_aligned = r->orig_has_aligned;
			sym->has_alignas = r->orig_has_alignas;
			sym->packed = r->orig_packed;
			sym->typedef_align_locked = r->orig_typedef_align_locked;
			sym->tu_collapsed_restrict = 0;
			sym->examined = 0;
			sym->examined_once = 0;
			sym->needs_reexam = 1;
			if (f) {
				sc->f_type = f->type;
				sc->f_ident = f->ident;
				sc->f_ctype = f->ctype;
				sc->f_bit_size = f->bit_size;
				sc->f_rank = f->rank;
				sc->f_aux = f->aux;
				sc->f_explicit_alignment = f->explicit_alignment;
				sc->f_typedef_alignment = f->typedef_alignment;
				sc->f_container_align = sym_extra_get(f, container_align);
				sc->f_has_aligned = f->has_aligned;
				sc->f_has_alignas = f->has_alignas;
				sc->f_packed = f->packed;
				sc->f_typedef_align_locked = f->typedef_align_locked;
				sc->f_tu_collapsed_restrict = f->tu_collapsed_restrict;
				sc->f_examined = f->examined;
				sc->f_examined_once = f->examined_once;
				sc->f_needs_reexam = f->needs_reexam;

				f->type = SYM_FOULED;
				f->ident = r->f_orig_ident;
				f->ctype = r->f_orig_ctype;
				f->ctype.contexts = NULL;
				concat_ptr_list((struct ptr_list *)r->f_orig_ctype.contexts,
						(struct ptr_list **)&f->ctype.contexts);
				f->bit_size = r->f_orig_bit_size;
				f->rank = r->f_orig_rank;
				f->aux = NULL;
				f->explicit_alignment = r->f_orig_explicit_alignment;
				f->typedef_alignment = r->f_orig_typedef_alignment;
				sym_extra_set(f, container_align, r->f_orig_container_align);
				f->has_aligned = r->f_orig_has_aligned;
				f->has_alignas = r->f_orig_has_alignas;
				f->packed = r->f_orig_packed;
				f->typedef_align_locked = r->f_orig_typedef_align_locked;
				f->tu_collapsed_restrict = 0;
				f->examined = 0;
				f->examined_once = 0;
				f->needs_reexam = 1;
			}
		}
	}
	if (nr_tu_preamble_nodes) {
		s->saved_nodes = calloc(nr_tu_preamble_nodes,
					sizeof(*s->saved_nodes));
		if (!s->saved_nodes) {
			resume_tu_preamble_enums(s);
			return NULL;
		}
		s->nr_nodes = nr_tu_preamble_nodes;
		for (i = 0; i < nr_tu_preamble_nodes; i++) {
			struct tu_preamble_node *n = &tu_preamble_nodes[i];
			struct symbol *sym = n->sym;

			if (sym->layout_frozen && sym_extra_get(sym, frozen_tu_gen) == 0)
				continue;
			s->saved_nodes[i] = (struct tu_preamble_node_save){
				.sym = sym,
				.ctype = sym->ctype,
				.bit_size = sym->bit_size,
				.rank = sym->rank,
				.offset = sym->offset,
				.aux = sym->aux,
				.explicit_alignment = sym->explicit_alignment,
				.typedef_alignment = sym->typedef_alignment,
				.container_align = sym_extra_get(sym, container_align),
				.has_aligned = sym->has_aligned,
				.has_alignas = sym->has_alignas,
				.packed = sym->packed,
				.typedef_align_locked = sym->typedef_align_locked,
				.needs_reexam = sym->needs_reexam,
				.examined = sym->examined,
				.examined_once = sym->examined_once,
				.layout_frozen = sym->layout_frozen,
				.frozen_tu_gen = sym_extra_get(sym, frozen_tu_gen),
			};
			sym->ctype = n->orig_ctype;
			sym->ctype.contexts = NULL;
			concat_ptr_list((struct ptr_list *)n->orig_ctype.contexts,
					(struct ptr_list **)&sym->ctype.contexts);
			sym->bit_size = n->orig_bit_size;
			sym->rank = n->orig_rank;
			sym->offset = n->orig_offset;
			sym->aux = NULL;
			sym->explicit_alignment = n->orig_explicit_alignment;
			sym->typedef_alignment = n->orig_typedef_alignment;
			sym_extra_set(sym, container_align, n->orig_container_align);
			sym->has_aligned = n->orig_has_aligned;
			sym->has_alignas = n->orig_has_alignas;
			sym->packed = n->orig_packed;
			sym->typedef_align_locked = n->orig_typedef_align_locked;
			sym->needs_reexam = n->orig_needs_reexam;
			sym->examined = 0;
			sym->examined_once = 0;
			sym->layout_frozen = 0;
			sym_extra_set(sym, frozen_tu_gen, 0);
		}
	}
	return s;
}

void resume_tu_preamble_enums(struct tu_preamble_enum_save *s)
{
	unsigned int i;

	if (!s)
		return;
	for (i = 0; i < s->nr_nodes; i++) {
		struct tu_preamble_node_save *sn = &s->saved_nodes[i];
		struct symbol *sym = sn->sym;

		if (!sym)
			continue;
		sym->ctype = sn->ctype;
		sym->bit_size = sn->bit_size;
		sym->rank = sn->rank;
		sym->offset = sn->offset;
		sym->aux = sn->aux;
		sym->explicit_alignment = sn->explicit_alignment;
		sym->typedef_alignment = sn->typedef_alignment;
		sym_extra_set(sym, container_align, sn->container_align);
		sym->has_aligned = sn->has_aligned;
		sym->has_alignas = sn->has_alignas;
		sym->packed = sn->packed;
		sym->typedef_align_locked = sn->typedef_align_locked;
		sym->needs_reexam = sn->needs_reexam;
		sym->examined = sn->examined;
		sym->examined_once = sn->examined_once;
		sym->layout_frozen = sn->layout_frozen;
		sym_extra_set(sym, frozen_tu_gen, sn->frozen_tu_gen);
	}
	for (i = 0; i < s->nr_collapsed; i++) {
		struct tu_collapsed_restrict_save *sc = &s->saved_collapsed[i];
		struct symbol *sym = sc->sym;
		struct symbol *f = sc->f;

		if (!sym)
			continue;
		sym->type = sc->type;
		sym->ident = sc->ident;
		sym->ctype = sc->ctype;
		sym->bit_size = sc->bit_size;
		sym->rank = sc->rank;
		sym->aux = sc->aux;
		sym->explicit_alignment = sc->explicit_alignment;
		sym->typedef_alignment = sc->typedef_alignment;
		sym_extra_set(sym, container_align, sc->container_align);
		sym->has_aligned = sc->has_aligned;
		sym->has_alignas = sc->has_alignas;
		sym->packed = sc->packed;
		sym->typedef_align_locked = sc->typedef_align_locked;
		sym->tu_collapsed_restrict = sc->tu_collapsed_restrict;
		sym->examined = sc->examined;
		sym->examined_once = sc->examined_once;
		sym->needs_reexam = sc->needs_reexam;
		if (f) {
			f->type = sc->f_type;
			f->ident = sc->f_ident;
			f->ctype = sc->f_ctype;
			f->bit_size = sc->f_bit_size;
			f->rank = sc->f_rank;
			f->aux = sc->f_aux;
			f->explicit_alignment = sc->f_explicit_alignment;
			f->typedef_alignment = sc->f_typedef_alignment;
			sym_extra_set(f, container_align, sc->f_container_align);
			f->has_aligned = sc->f_has_aligned;
			f->has_alignas = sc->f_has_alignas;
			f->packed = sc->f_packed;
			f->typedef_align_locked = sc->f_typedef_align_locked;
			f->tu_collapsed_restrict = sc->f_tu_collapsed_restrict;
			f->examined = sc->f_examined;
			f->examined_once = sc->f_examined_once;
			f->needs_reexam = sc->f_needs_reexam;
		}
	}
	for (i = 0; i < s->nr; i++) {
		struct tu_bitwise_enum *e = &s->saved[i];
		struct symbol *esym = e->sym;

		restore_tu_preamble_enum_full(esym, e, true);
	}
	free(s->saved_nodes);
	free(s->saved_collapsed);
	free(s->saved);
	free(s);
}

void reset_tu_preamble_enums(void)
{
	bool reverted = false;
	unsigned int i, keep = 0;

	for (i = 0; i < nr_tu_bitwise_enums; i++) {
		struct tu_bitwise_enum *e = &tu_bitwise_enums[i];
		struct symbol *esym = e->sym;

		if (e->suspend_only) {
			if (e->post_def_attrs_saved) {
				if (esym->designated_init != e->post_def_designated_init ||
				    esym->transparent_union != e->post_def_transparent_union ||
				    esym->defined_gen != e->post_def_defined_gen ||
				    sym_extra_get(esym, attr_gen) != e->post_def_attr_gen) {
					esym->designated_init = e->post_def_designated_init;
					esym->transparent_union = e->post_def_transparent_union;
					esym->defined_gen = e->post_def_defined_gen;
					sym_extra_set(esym, attr_gen, e->post_def_attr_gen);
					reverted = true;
				}
				e->post_def_attrs_saved = 0;
			}
			if (keep != i)
				tu_bitwise_enums[keep] = *e;
			keep++;
			continue;
		}
		if (!e->orig_defined) {
			restore_tu_preamble_enum_full(esym, e, false);
			esym->aux = NULL;
			reverted = true;
		} else if (esym->designated_init != e->orig_designated_init ||
			   esym->transparent_union != e->orig_transparent_union ||
			   esym->defined_gen != e->orig_defined_gen ||
			   sym_extra_get(esym, attr_gen) != e->orig_attr_gen) {
			esym->designated_init = e->orig_designated_init;
			esym->transparent_union = e->orig_transparent_union;
			esym->defined_gen = e->orig_defined_gen;
			sym_extra_set(esym, attr_gen, e->orig_attr_gen);
			reverted = true;
		}
	}
	nr_tu_bitwise_enums = keep;
	if (!keep) {
		free(tu_bitwise_enums);
		tu_bitwise_enums = NULL;
		cap_tu_bitwise_enums = 0;
	}

	for (i = 0; i < nr_tu_collapsed_restricts; i++) {
		struct tu_collapsed_restrict *r = &tu_collapsed_restricts[i];
		struct symbol *sym = r->sym;

		sym->type = SYM_RESTRICT;
		sym->ident = r->orig_ident;
		sym->ctype = r->orig_ctype;
		sym->bit_size = r->orig_bit_size;
		sym->rank = r->orig_rank;
		sym->explicit_alignment = r->orig_explicit_alignment;
		sym->typedef_alignment = r->orig_typedef_alignment;
		sym_extra_set(sym, container_align, r->orig_container_align);
		sym->has_aligned = r->orig_has_aligned;
		sym->has_alignas = r->orig_has_alignas;
		sym->packed = r->orig_packed;
		sym->typedef_align_locked = r->orig_typedef_align_locked;
		sym->tu_collapsed_restrict = 0;
		sym->examined = 0;
		sym->examined_once = 0;
		sym->needs_reexam = 1;
		if (r->f) {
			r->f->type = SYM_FOULED;
			r->f->ident = r->f_orig_ident;
			r->f->ctype = r->f_orig_ctype;
			r->f->bit_size = r->f_orig_bit_size;
			r->f->rank = r->f_orig_rank;
			r->f->explicit_alignment = r->f_orig_explicit_alignment;
			r->f->typedef_alignment = r->f_orig_typedef_alignment;
			sym_extra_set(r->f, container_align, r->f_orig_container_align);
			r->f->has_aligned = r->f_orig_has_aligned;
			r->f->has_alignas = r->f_orig_has_alignas;
			r->f->packed = r->f_orig_packed;
			r->f->typedef_align_locked = r->f_orig_typedef_align_locked;
			r->f->tu_collapsed_restrict = 0;
			r->f->examined = 0;
			r->f->examined_once = 0;
			r->f->needs_reexam = 1;
		}
		reverted = true;
	}
	free(tu_collapsed_restricts);
	tu_collapsed_restricts = NULL;
	nr_tu_collapsed_restricts = 0;
	cap_tu_collapsed_restricts = 0;

	keep = 0;
	for (i = 0; i < nr_tu_preamble_nodes; i++) {
		struct tu_preamble_node *n = &tu_preamble_nodes[i];
		struct symbol *sym = n->sym;

		if (n->suspend_only) {
			if (keep != i)
				tu_preamble_nodes[keep] = *n;
			keep++;
			continue;
		}
		if (sym->layout_frozen && sym_extra_get(sym, frozen_tu_gen) == 0)
			continue;
		sym->ctype = n->orig_ctype;
		sym->bit_size = n->orig_bit_size;
		sym->rank = n->orig_rank;
		sym->offset = n->orig_offset;
		sym->aux = NULL;
		sym->explicit_alignment = n->orig_explicit_alignment;
		sym->typedef_alignment = n->orig_typedef_alignment;
		sym_extra_set(sym, container_align, n->orig_container_align);
		sym->has_aligned = n->orig_has_aligned;
		sym->has_alignas = n->orig_has_alignas;
		sym->packed = n->orig_packed;
		sym->typedef_align_locked = n->orig_typedef_align_locked;
		sym->needs_reexam = n->orig_needs_reexam;
		sym->examined = 0;
		sym->examined_once = 0;
		reverted = true;
	}
	nr_tu_preamble_nodes = keep;
	if (!keep) {
		free(tu_preamble_nodes);
		tu_preamble_nodes = NULL;
		cap_tu_preamble_nodes = 0;
	}

	if (reverted)
		bump_tag_def_gen();
}

static bool apply_enum_tag_bitwise(struct symbol *esym, bool allow_wrap)
{
	struct symbol *orig, *r, *m;

	if (!allow_wrap || !esym || esym->type != SYM_ENUM ||
	    !esym->ctype.base_type ||
	    !is_int_type(esym->ctype.base_type) ||
	    is_restricted_type(esym->ctype.base_type) ||
	    is_fouled_type(esym->ctype.base_type))
		return false;

	orig = esym->ctype.base_type;
	save_tu_preamble_enum(esym);
	r = alloc_symbol(esym->pos, SYM_BASETYPE);
	sym_copy(r, orig);
	r->aux = NULL;
	r->ctype.base_type = orig;
	r->type = SYM_RESTRICT;
	r->enum_tag_restrict = 1;
	r->ident = esym->ident;
	r->scope = esym->scope;
	r->examined = 0;
	if (is_bool_underlying_type(orig))
		r->bit_size = bits_to_bytes(bits_in_bool) * bits_in_char;
	if (r->bit_size > 0 && r->bit_size < bits_in_int && !is_bitint_type(r))
		create_fouled(r);
	esym->ctype.base_type = r;
	esym->examined = 0;
	bump_tag_def_gen();
	esym->defined_gen = tag_def_gen;
	FOR_EACH_PTR(esym->symbol_list, m) {
		if (m->initializer && m->initializer->ctype &&
		    is_int_type(m->initializer->ctype) &&
		    !is_restricted_type(m->initializer->ctype) &&
		    !is_fouled_type(m->initializer->ctype))
			m->initializer->ctype = r;
	} END_FOR_EACH_PTR(m);
	return true;
}

static bool enum_bitwise_active(const struct symbol *sym)
{
	return sym && sym->enum_bitwise &&
	       (sym_extra_get(sym, enum_bitwise_tu_gen) == 0 ||
		sym_extra_get(sym, enum_bitwise_tu_gen) == input_stream_tu_gen);
}

static struct token *struct_union_enum_specifier(enum type type,
	struct token *token, struct decl_state *ctx,
	struct token *(*parse)(struct token *, struct symbol *))
{
	struct decl_state attr = { };
	struct symbol *sym;
	struct position *repos;
	struct tu_bitwise_enum pre_def_snap = { };
	bool has_pre_def_snap = false;
	unsigned long pre_bitwise, bitwise_mod;

	token = handle_attributes(token, &attr);
	if (token_type(token) == TOKEN_IDENT) {
		sym = lookup_symbol(token->ident, NS_STRUCT);
		if (!sym ||
		    (is_outer_scope(sym->scope) &&
		     (match_op(token->next, ';') ||
		      match_op(token->next, '{') ||
		      (type == SYM_ENUM &&
		       has_enum_type_specifier(token->next))))) {
			// Either a new symbol, or else an out-of-scope
			// symbol being redefined.
			sym = alloc_symbol(token->pos, type);
			bind_symbol_with_scope(sym, token->ident, NS_STRUCT,
					       prototype_scope_active() ?
					       prototype_scope : block_scope);
		}
		if (sym->type != type)
			error_die(token->pos, "invalid tag applied to %s", show_typename (sym));
		ctx->ctype.base_type = sym;
		if (type == SYM_ENUM)
			ctx->has_enum_spec = 1;
		if (!sym->defined && input_stream_tu_gen &&
		    (in_preamble(sym) || in_earlier_translation_unit(sym))) {
			snapshot_tu_preamble_enum(&pre_def_snap, sym);
			has_pre_def_snap = true;
		}
		repos = &token->pos;
		token = token->next;

		if (type == SYM_ENUM && has_enum_type_specifier(token)) {
			struct position colon_pos = token->pos;
			struct symbol *underlying = NULL;

			token = parse_enum_underlying_type(token, &underlying);
			if (sym->fixed_type) {
				if (canonical_enum_underlying_type(sym->ctype.base_type) !=
				    underlying)
					sparse_error(
						token->pos,
						"'enum' underlying type incompatible with previous declaration");
			} else if (sym->examined || sym->symbol_list ||
				   (sym->ctype.base_type ==
				    &incomplete_ctype)) {
				sparse_error(
					token->pos,
					"'enum' declared both with and without fixed underlying type");
			} else {
				set_enum_fixed_type(sym, underlying);
			}
			token = handle_attributes(token, &attr);
			if (!match_op(token, '{') && !sym->defined) {
				unsigned long saved_mods = sym->ctype.modifiers;
				struct ident *saved_as = sym->ctype.as;
				bool changed = (attr.packed && !sym->packed) ||
					       (attr.has_aligned && !sym->has_aligned) ||
					       (attr.explicit_alignment > sym->explicit_alignment);
				unsigned long saved_bw = attr.ctype.modifiers & MOD_BITWISE;

				if (attr.ctype.alignment || attr.ctype.as ||
				    (attr.ctype.modifiers & ~MOD_BITWISE) ||
				    changed)
					save_tu_preamble_enum(sym);
				if (attr.ctype.alignment || attr.ctype.as ||
				    (attr.ctype.modifiers & ~MOD_BITWISE)) {
					attr.ctype.modifiers &= ~MOD_BITWISE;
					apply_ctype(token->pos, &sym->ctype, &attr.ctype);
					attr.ctype.modifiers |= saved_bw;
					if (sym->ctype.modifiers != saved_mods ||
					    sym->ctype.as != saved_as)
						changed = true;
				}
				if (attr.explicit_alignment > sym->explicit_alignment)
					sym->explicit_alignment = attr.explicit_alignment;
				if (changed) {
					sym->packed |= attr.packed;
					sym->has_aligned |= attr.has_aligned;
					sym->examined = 0;
					bump_tag_def_gen();
					sym->defined_gen = tag_def_gen;
				}
			}
			if (!match_op(token, '{')) {
				ctx->opaque_fixed_enum = 1;
				ctx->opaque_fixed_enum_pos = colon_pos;
			}
		} else if (type == SYM_ENUM && sym->fixed_type &&
			   match_op(token, '{')) {
			sparse_error(
				token->pos,
				"'enum' declared with but defined without fixed underlying type");
		}

		if (!match_op(token, '{')) {
			if (sym->context_dependent)
				context_dependent_exprs++;
			if (attr.designated_init) {
				if (sym->type == SYM_STRUCT) {
					if (!sym->designated_init) {
						bool sync = preamble_tag_clone_up_to_date(sym);

						save_tu_preamble_enum(sym);
						sym->designated_init = 1;
						bump_tag_def_gen();
						sym_extra_set(sym, attr_gen, tag_def_gen);
						if (sync)
							sync_preamble_tag_clone_attr(sym);
					}
				} else {
					warning(token->pos, "attribute designated_init applied to non-structure type");
				}
			}
			if (attr.transparent_union) {
				if (sym->type == SYM_UNION) {
					if (!sym->transparent_union) {
						bool sync = preamble_tag_clone_up_to_date(sym);

						save_tu_preamble_enum(sym);
						sym->transparent_union = 1;
						bump_tag_def_gen();
						sym_extra_set(sym, attr_gen, tag_def_gen);
						if (sync)
							sync_preamble_tag_clone_attr(sym);
					}
				} else {
					warning(token->pos, "attribute __transparent_union__ applied to non-union type");
				}
			}
			if (type == SYM_ENUM && (attr.ctype.modifiers & MOD_BITWISE)) {
				if (!(input_stream_tu_gen > 0 &&
				      (in_preamble(sym) ||
				       in_earlier_translation_unit(sym)) &&
				      (!match_op(token, ';') || sym->defined)) &&
				    !apply_enum_tag_bitwise(sym,
							    !sym->enum_mix_bitwise) &&
				    (!sym->ctype.base_type ||
				     sym->ctype.base_type == &incomplete_ctype)) {
					if (!enum_bitwise_active(sym)) {
						save_tu_preamble_enum(sym);
						sym->enum_bitwise = 1;
						sym_extra_set(sym, enum_bitwise_tu_gen,
							      input_stream_tu_gen);
					}
				}
			}
			if (!(type == SYM_ENUM &&
			      (enum_bitwise_active(sym) || sym->enum_mix_bitwise)))
				propagate_or_reject_tag_bitwise(token->pos, type, ctx,
								attr.ctype.modifiers);
			if (input_stream_tu_gen > 0 && in_preamble(sym) &&
			    toplevel(sym->scope) && sym->defined &&
			    (type == SYM_STRUCT || type == SYM_UNION ||
			     type == SYM_ENUM))
				ctx->ctype.base_type =
					clone_preamble_typeof_type(sym);
			return token;
		}

		// The following test is actually wrong for empty
		// structs, but (1) they are not C99, (2) gcc does
		// the same thing, and (3) it's easier.
		if (sym->symbol_list)
			error_die(token->pos, "redefinition of %s", show_typename (sym));
		sym->pos = *repos;

		// Mark the structure as needing re-examination
		sym->examined = 0;
	} else if (match_op(token, '{') ||
		   (type == SYM_ENUM && match_op(token, ':'))) {
		// private struct/union/enum type
		sym = alloc_symbol(token->pos, type);
		set_current_scope(sym);		// used by dissect
		ctx->ctype.base_type = sym;
		if (type == SYM_ENUM)
			ctx->has_enum_spec = 1;
		if (type == SYM_ENUM && match_op(token, ':')) {
			struct symbol *underlying = NULL;

			token = parse_enum_underlying_type(token, &underlying);
			set_enum_fixed_type(sym, underlying);
			token = handle_attributes(token, &attr);
			if (!match_op(token, '{')) {
				sparse_error(
					token->pos,
					"expected '{' after enum type specifier");
				return token;
			}
		}
	} else {
		sparse_error(token->pos, "expected declaration");
		ctx->ctype.base_type = &bad_ctype;
		return token;
	}

	sym->packed |= attr.packed;
	sym->has_aligned |= attr.has_aligned;
	pre_bitwise = attr.ctype.modifiers & MOD_BITWISE;
	attr.ctype.modifiers &= ~MOD_BITWISE;
	if (sym->type == SYM_ENUM && sym->fixed_type && pre_bitwise) {
		if (has_pre_def_snap)
			save_tu_preamble_enum_snap(&pre_def_snap);
		apply_enum_tag_bitwise(sym, true);
	}
	{
		unsigned int ctx_exprs = context_dependent_exprs;

		token = parse(token->next, sym);
		if (ctx_exprs != context_dependent_exprs) {
			sym->context_dependent = 1;
			context_dependent_tags++;
		}
	}
	token = expect(token, '}', "at end of specifier");
	attr.ctype.base_type = sym;
	{
		struct position post_pos = token->pos;

		token = handle_attributes(token, &attr);
		bitwise_mod = attr.ctype.modifiers & MOD_BITWISE;
		attr.ctype.modifiers &= ~MOD_BITWISE;
		if (pre_bitwise && bitwise_mod)
			warning(post_pos, "duplicate [bitwise]");
	}
	apply_ctype(token->pos, &sym->ctype, &attr.ctype);
	if (sym->type != SYM_ENUM && pre_bitwise)
		sparse_error(token->pos, "invalid modifier");
	else if (!(sym->type == SYM_ENUM && sym->enum_mix_bitwise))
		propagate_or_reject_tag_bitwise(token->pos, sym->type, ctx,
						bitwise_mod);
	sym->packed |= attr.packed;
	sym->has_aligned |= attr.has_aligned;
	if (attr.explicit_alignment > sym->explicit_alignment)
		sym->explicit_alignment = attr.explicit_alignment;
	if (sym->type == SYM_ENUM && sym->packed && sym->has_aligned)
		warning(sym->pos,
			"Clang and GCC treat 'packed' and 'aligned' attributes on enum types differently");
	if (attr.designated_init) {
		if (sym->type == SYM_STRUCT)
			sym->designated_init = 1;
		else
			warning(token->pos, "attribute designated_init applied to non-structure type");
	}
	if (attr.transparent_union) {
		if (sym->type == SYM_UNION)
			sym->transparent_union = 1;
		else
			warning(token->pos, "attribute __transparent_union__ applied to non-union type");
	}
	if (sym->type == SYM_ENUM && attr.mode && attr.mode->to_mode &&
	    !sym->fixed_type && sym->ctype.base_type &&
	    is_int_type(sym->ctype.base_type)) {
		struct symbol *mtype = attr.mode->to_mode(sym);
		if (mtype) {
			sym->ctype.base_type = mtype;
			sym->has_mode = 1;
			sym->ctype.modifiers &= ~MOD_SIGNEDNESS;
			sym->ctype.modifiers |= (mtype->ctype.modifiers & MOD_SIGNEDNESS);
			sym->bit_size = mtype->bit_size;
			sym->ctype.alignment = mtype->ctype.alignment;
			sym->rank = mtype->rank;
		}
	}
	if (sym->type == SYM_ENUM && sym->packed && !sym->fixed_type &&
	    !sym->has_mode && sym->ctype.base_type &&
	    is_int_type(sym->ctype.base_type)) {
		struct symbol *base = get_enum_base_type(sym_get_range(sym), 1);
		if (base && base != &bad_ctype) {
			sym->ctype.base_type = base;
			sym->ctype.modifiers &= ~MOD_SIGNEDNESS;
			sym->ctype.modifiers |= (base->ctype.modifiers & MOD_SIGNEDNESS);
		}
	}
	if (sym->type == SYM_ENUM &&
	    (pre_bitwise || bitwise_mod || enum_bitwise_active(sym))) {
		bool had_deferred = enum_bitwise_active(sym) || (pre_bitwise != 0);

		if (has_pre_def_snap)
			save_tu_preamble_enum_snap(&pre_def_snap);
		sym->enum_bitwise = 0;
		sym_extra_set(sym, enum_bitwise_tu_gen, 0);
		if (!apply_enum_tag_bitwise(sym, !sym->enum_mix_bitwise) &&
		    had_deferred && !bitwise_mod && !sym->enum_mix_bitwise) {
			if (!sym->ctype.base_type ||
			    sym->ctype.base_type->type != SYM_RESTRICT ||
			    !sym->ctype.base_type->enum_tag_restrict)
				sparse_error(token->pos, "invalid modifier");
		}
	} else if (sym->type == SYM_ENUM && has_pre_def_snap) {
		if (sym->enum_mix_bitwise ||
		    (sym->ctype.base_type &&
		     (is_restricted_type(sym->ctype.base_type) ||
		      is_fouled_type(sym->ctype.base_type)))) {
			save_tu_preamble_enum_snap(&pre_def_snap);
		} else if (!promote_tu_preamble_enum_suspend_only(sym) &&
			   (sym->packed != pre_def_snap.orig_packed ||
			    sym->has_aligned != pre_def_snap.orig_has_aligned ||
			    sym->explicit_alignment !=
			    pre_def_snap.orig_explicit_alignment ||
			    sym->ctype.alignment != pre_def_snap.orig_alignment ||
			    (sym->ctype.modifiers & ~MOD_SIGNEDNESS) !=
			    (pre_def_snap.orig_modifiers & ~MOD_SIGNEDNESS) ||
			    sym->ctype.as != pre_def_snap.orig_as ||
			    sym->has_mode != pre_def_snap.orig_has_mode)) {
			pre_def_snap.suspend_only = 1;
			save_tu_preamble_enum_snap(&pre_def_snap);
		}
	} else if ((sym->type == SYM_STRUCT || sym->type == SYM_UNION) &&
		   has_pre_def_snap &&
		   !promote_tu_preamble_enum_suspend_only(sym) &&
		   (sym->designated_init != pre_def_snap.orig_designated_init ||
		    sym->transparent_union != pre_def_snap.orig_transparent_union ||
		    sym->packed != pre_def_snap.orig_packed ||
		    sym->has_aligned != pre_def_snap.orig_has_aligned ||
		    sym->explicit_alignment != pre_def_snap.orig_explicit_alignment ||
		    sym->ctype.alignment != pre_def_snap.orig_alignment ||
		    sym->ctype.modifiers != pre_def_snap.orig_modifiers ||
		    sym->ctype.as != pre_def_snap.orig_as)) {
		pre_def_snap.suspend_only = 1;
		save_tu_preamble_enum_snap(&pre_def_snap);
	}

	sym->defined = 1;
	sym->examined = 0;
	bump_tag_def_gen();
	sym->defined_gen = tag_def_gen;
	sym->endpos = token->pos;

	return token;
}

static struct token *parse_struct_declaration(struct token *token, struct symbol *sym)
{
	struct symbol *field, *last = NULL;
	struct token *res;
	res = struct_declaration_list(token, &sym->symbol_list);
	FOR_EACH_PTR(sym->symbol_list, field) {
		if (!field->ident) {
			struct symbol *base = field->ctype.base_type;
			if (base && base->type == SYM_BITFIELD)
				continue;
		}
		if (last)
			last->next_subobject = field;
		last = field;
	} END_FOR_EACH_PTR(field);
	return res;
}

static struct token *parse_union_declaration(struct token *token, struct symbol *sym)
{
	return struct_declaration_list(token, &sym->symbol_list);
}

static struct token *struct_specifier(struct token *token, struct symbol *sym, struct decl_state *ctx)
{
	return struct_union_enum_specifier(SYM_STRUCT, token, ctx, parse_struct_declaration);
}

static struct token *union_specifier(struct token *token, struct symbol *sym, struct decl_state *ctx)
{
	return struct_union_enum_specifier(SYM_UNION, token, ctx, parse_union_declaration);
}

struct enum_val {
	unsigned long long lo;
	unsigned long long hi;
	bool neg;
};

struct enum_range {
	struct enum_val min;
	struct enum_val max;
};

static struct symbol *enum_unwrapped_type(struct symbol *ctype)
{
	while (ctype && (ctype->type == SYM_NODE || ctype->type == SYM_ENUM ||
			 ctype->type == SYM_RESTRICT ||
			 ctype->type == SYM_FOULED)) {
		if (ctype->type == SYM_FOULED)
			return &int_ctype;
		ctype = ctype->ctype.base_type;
	}
	return ctype;
}

static void enum_expr_value(struct expression *expr, struct enum_val *v)
{
	struct probe_sym_map *map = NULL;
	struct expression *eval = expr;
	struct symbol *ctype;

	if (expr && first_file_stream == INT_MAX) {
		struct expression *probe =
			clone_probe_expr_readonly_map(expr, &map);
		if (probe)
			eval = probe;
	}
	v->lo = get_expression_value(eval);
	v->hi = 0;
	v->neg = false;
	if (!eval || eval->type != EXPR_VALUE || !eval->ctype) {
		free_probe_map(map);
		return;
	}
	ctype = enum_unwrapped_type(eval->ctype);
	if (eval != expr) {
		struct symbol *ectype = unprobe_type(map, eval->ctype);

		if (ectype && ectype->type == SYM_NODE && !ectype->ident &&
		    ectype->ctype.base_type &&
		    (is_restricted_type(ectype->ctype.base_type) ||
		     is_fouled_type(ectype->ctype.base_type)))
			ectype = ectype->ctype.base_type;
		expr->type = EXPR_VALUE;
		expr->value = eval->value;
		expr->value_hi = eval->value_hi;
		expr->value_neg = eval->value_neg;
		expr->ctype = ectype;
	}
	free_probe_map(map);
	if (!ctype || !is_int_type(ctype))
		return;
	if (effective_int_width(ctype) > 64) {
		v->lo = eval->value;
		v->hi = (eval->value_neg && !eval->value_hi) ?
			~0ULL : eval->value_hi;
		v->neg = is_signed_type(ctype) && eval->value_neg;
		return;
	}
	v->lo = extend_value(eval->value, ctype);
	if (is_signed_type(ctype) && (long long)v->lo < 0) {
		v->neg = true;
		v->hi = ~0ULL;
	}
}

static bool enum_val_fits_64bit(struct enum_val v)
{
	if (!v.neg)
		return v.hi == 0;
	return v.hi == ~0ULL && (v.lo & (1ULL << 63)) != 0;
}

static bool enum_val_eq(struct enum_val a, struct enum_val b)
{
	return a.neg == b.neg && a.hi == b.hi && a.lo == b.lo;
}

static void enum_val_inc(struct enum_val *v)
{
	v->lo++;
	if (v->lo == 0)
		v->hi++;
	if (v->neg && v->hi == 0 && v->lo == 0)
		v->neg = false;
}

static void update_range(struct range *range, unsigned long long uval,
			 bool is_neg)
{
	long long sval = uval;

	if (is_neg) {
		if (sval < range->neg)
			range->neg = sval;
	} else {
		if (uval > range->pos)
			range->pos = uval;
	}
}

static struct enum_range enum_type_range(struct symbol *type)
{
	struct enum_range range = { };
	unsigned int size = effective_int_width(type);

	if (!size)
		return range;
	if (size <= 64) {
		if (is_signed_type(type)) {
			range.min = (struct enum_val){
				~sign_mask(size), ~0ULL, true
			};
			range.max = (struct enum_val){
				sign_mask(size), 0ULL, false
			};
		} else {
			range.max = (struct enum_val){
				bits_mask(size), 0ULL, false
			};
		}
		return range;
	}

	if (is_signed_type(type)) {
		range.min = (struct enum_val){
			0ULL, ~sign_mask_hi(size), true
		};
		range.max = (struct enum_val){
			~0ULL, sign_mask_hi(size), false
		};
	} else {
		range.max = (struct enum_val){
			~0ULL, bits_mask_hi(size), false
		};
	}
	return range;
}

static bool enum_val_in_range(const struct enum_range *range, struct enum_val v)
{
	if (v.neg) {
		if (!range->min.neg)
			return false;
		return (long long)range->min.hi < (long long)v.hi ||
		       (range->min.hi == v.hi && range->min.lo <= v.lo);
	}
	return v.hi < range->max.hi ||
	       (v.hi == range->max.hi && v.lo <= range->max.lo);
}

static void enum_overflow_error(struct position pos, struct symbol *parent,
				struct ident *id)
{
	if (parent->fixed_type)
		sparse_error(
			pos,
			"enumerator value outside the range of underlying type");
	else
		sparse_error(pos, "enumerator value for '%s' overflows",
			     show_ident(id));
}

static void cast_enum_list(struct symbol_list *list, struct symbol *base_type,
			   struct range range)
{
	struct enum_range irange = enum_type_range(&int_ctype);
	struct symbol *target = base_type;
	struct symbol *sym;

	if (is_int_type(base_type) && range.neg >= (long long)irange.min.lo &&
	    range.pos <= irange.max.lo)
		target = &int_ctype;

	FOR_EACH_PTR(list, sym) {
		struct expression *expr = sym->initializer;
		struct symbol *ctype;
		struct symbol *etype = target;

		if (expr->type != EXPR_VALUE)
			continue;
		ctype = expr->ctype;
		if (standard < STANDARD_C23 && etype != &int_ctype &&
		    is_int_type(ctype)) {
			struct enum_val val;

			enum_expr_value(expr, &val);
			if (enum_val_fits_64bit(val) && !val.neg &&
			    val.lo <= irange.max.lo)
				etype = &int_ctype;
		}
		if (!is_int_type(ctype) && is_int_type(etype))
			continue;
		if (!(ctype == etype &&
		      (is_restricted_type(etype) || is_fouled_type(etype)) &&
		      !etype->examined))
			cast_value_const(expr, etype, expr);
		expr->ctype = etype;
	} END_FOR_EACH_PTR(sym);
}

static struct symbol *enum_member_base_type(struct symbol *ctype,
					    struct symbol *parent,
					    struct symbol *base_type)
{
	if (!ctype)
		return NULL;
	if (ctype->type == SYM_NODE)
		ctype = ctype->ctype.base_type;
	if (ctype && (ctype->type == SYM_RESTRICT ||
		      ctype->type == SYM_FOULED)) {
		struct symbol *inner = ctype->ctype.base_type;
		int depth = 0;

		if (parent->ctype.base_type &&
		    parent->ctype.base_type->type == SYM_RESTRICT &&
		    parent->ctype.base_type->enum_tag_restrict &&
		    (ctype == parent->ctype.base_type ||
		     (ctype->type == SYM_FOULED &&
		      ctype->ctype.base_type == parent->ctype.base_type))) {
			if (!parent->defined && !parent->fixed_type)
				return NULL;
			return base_type;
		}
		while (inner && depth++ < 64 &&
		       (inner->type == SYM_NODE ||
			inner->type == SYM_RESTRICT ||
			inner->type == SYM_FOULED))
			inner = inner->ctype.base_type;
		if (inner == parent) {
			if (!parent->defined && !parent->fixed_type)
				return NULL;
		}
	}
	if (ctype && ctype->type == SYM_ENUM) {
		if (ctype == parent) {
			if (!parent->defined && !parent->fixed_type)
				return NULL;
			ctype = base_type;
		} else {
			ctype = ctype->ctype.base_type;
		}
	}
	return ctype;
}

static struct token *parse_enum_declaration(struct token *token, struct symbol *parent)
{
	struct enum_val lastval = { };
	bool last_overflow = false;
	struct symbol *ctype = NULL, *base_type = NULL;
	struct symbol *tag_restrict = NULL;
	struct symbol *first_restrict = NULL;
	struct range range = { };
	int mix_bitwise = 0;

	parent->examined = 1;
	if (parent->fixed_type) {
		if (parent->ctype.base_type &&
		    parent->ctype.base_type->type == SYM_RESTRICT &&
		    parent->ctype.base_type->enum_tag_restrict) {
			tag_restrict = parent->ctype.base_type;
			first_restrict = tag_restrict;
			base_type = tag_restrict->ctype.base_type;
		} else {
			base_type = parent->ctype.base_type;
		}
	} else {
		parent->ctype.base_type = &int_ctype;
	}
	while (token_type(token) == TOKEN_IDENT) {
		struct expression *expr = NULL;
		struct token *next = token->next;
		struct decl_state ctx = { };
		struct symbol *sym;
		bool wide_overflow = false;
		bool overflowed = false;

		// FIXME: only 'deprecated' should be accepted
		next = handle_attributes(next, &ctx);

		if (match_op(next, '=')) {
			unsigned int saved = context_dependent_exprs;

			next = constant_expression(next->next, &expr);
			enum_expr_value(expr, &lastval);
			wide_overflow = !enum_val_fits_64bit(lastval);
			last_overflow = !parent->fixed_type && wide_overflow;
			context_dependent_exprs = saved;
			ctype = &void_ctype;
			if (expr && expr->ctype) {
				ctype = enum_member_base_type(expr->ctype,
							      parent, base_type);
				if (!ctype) {
					sparse_error(expr->pos,
						     "conversion to incomplete type");
					ctype = &bad_ctype;
				}
			}
			if (is_nullptr_type(ctype)) {
				sparse_error(expr->pos,
					     "enumerator value for '%s' is not an integer constant",
					     show_ident(token->ident));
				ctype = &int_ctype;
			} else if (!parent->fixed_type && wide_overflow) {
				sparse_error(token->pos,
					     "enumerator value for '%s' overflows",
					     show_ident(token->ident));
				overflowed = true;
			}
		} else if (!ctype) {
			ctype = parent->fixed_type ? base_type : &int_ctype;
			lastval = (struct enum_val){ };
			last_overflow = false;
		} else if (last_overflow) {
			enum_overflow_error(token->pos, parent, token->ident);
			overflowed = true;
		} else if (is_int_type(ctype)) {
			struct enum_range crange;
			unsigned int width;

			if (!parent->fixed_type &&
			    effective_int_width(ctype) > 64)
				ctype = lastval.neg ? &llong_ctype : &ullong_ctype;
			crange = enum_type_range(ctype);
			width = effective_int_width(ctype);
			if (!lastval.neg && lastval.lo == ~0ULL &&
			    lastval.hi == ~0ULL) {
				enum_overflow_error(token->pos, parent,
						    token->ident);
				overflowed = true;
				last_overflow = true;
			} else if (is_signed_type(ctype) && !lastval.neg &&
				   enum_val_eq(lastval, crange.max)) {
				if (width < bits_in_int)
					ctype = &int_ctype;
				else if (width < bits_in_long)
					ctype = &long_ctype;
				else if (width < bits_in_longlong)
					ctype = &llong_ctype;
				else if (width <= bits_in_longlong)
					ctype = &ullong_ctype;
				else if (width < 128)
					ctype = &int128_ctype;
				else
					ctype = &uint128_ctype;
			} else if (!is_signed_type(ctype) &&
				   enum_val_eq(lastval, crange.max)) {
				if (width < bits_in_int - 1)
					ctype = &int_ctype;
				else if (width < bits_in_int)
					ctype = &uint_ctype;
				else if (width < bits_in_long)
					ctype = &ulong_ctype;
				else if (width < bits_in_longlong)
					ctype = &ullong_ctype;
				else {
					enum_overflow_error(token->pos, parent,
							    token->ident);
					overflowed = true;
					last_overflow = true;
				}
			}
			if (!overflowed)
				enum_val_inc(&lastval);
		} else {
			sparse_error(token->pos, "can't increment the last enum member");
			ctype = parent->fixed_type ? base_type : &int_ctype;
		}

		if (!expr) {
			unsigned int width = effective_int_width(ctype);

			expr = alloc_expression(token->pos, EXPR_VALUE);
			if (width > 64) {
				expr->value = lastval.lo;
				expr->value_hi = lastval.hi;
				expr->value_neg = lastval.neg;
			} else {
				expr->value = lastval.lo & bits_mask(width);
			}
			expr->ctype = ctype;
		}

		struct symbol *enum_ctype = ctype;

		if (parent->fixed_type) {
			struct enum_range urange = enum_type_range(base_type);

			if ((is_int_type(enum_ctype) ||
			     is_restricted_type(enum_ctype) ||
			     is_fouled_type(enum_ctype))) {
				if (!overflowed &&
				    !enum_val_in_range(&urange, lastval))
					sparse_error(
						token->pos,
						"enumerator value outside the range of underlying type");
			}
			if (is_restricted_type(enum_ctype) ||
			    is_fouled_type(enum_ctype)) {
				struct symbol *saved_ctype = enum_ctype;

				if (expr) {
					cast_value_const(expr, base_type, expr);
					expr->ctype = saved_ctype;
				}
			} else if (is_int_type(enum_ctype)) {
				if (expr) {
					cast_value_const(expr, base_type, expr);
					if (tag_restrict)
						expr->ctype = tag_restrict;
				}
				ctype = base_type;
			}
		}

		sym = alloc_symbol(token->pos, SYM_NODE);
		bind_symbol_with_scope(sym, token->ident, NS_SYMBOL,
				       prototype_scope_active() ?
				       prototype_scope : block_scope);
		sym->ctype.modifiers &= ~MOD_ADDRESSABLE;
		sym->initializer = expr;
		sym->enum_member = 1;
		sym->ctype.base_type = parent;
		add_ptr_list(&parent->symbol_list, sym);

		if (base_type != &bad_ctype) {
			struct symbol *enum_restrict = NULL;
			struct symbol *first_unfouled = NULL;
			bool ctype_bw, base_bw;

			enum_ctype = enum_member_base_type(enum_ctype, parent,
							   tag_restrict ?: base_type);
			ctype_bw = enum_ctype &&
				   (is_restricted_type(enum_ctype) ||
				    is_fouled_type(enum_ctype));
			if (ctype_bw)
				enum_restrict = is_fouled_type(enum_ctype) ?
						enum_ctype->ctype.base_type :
						enum_ctype;
			base_bw = base_type &&
				  (is_restricted_type(base_type) ||
				   is_fouled_type(base_type));
			if (ctype_bw && !first_restrict)
				first_restrict = enum_ctype;
			if (first_restrict)
				first_unfouled = is_fouled_type(first_restrict) ?
						 first_restrict->ctype.base_type :
						 first_restrict;
			/*
			 * base_type rules:
			 *  - if all enums are of the same type, then
			 *    the base_type is that type (two first
			 *    cases)
			 *  - if enums are of different types, they
			 *    all have to be integer types, and the
			 *    base type is at least "int_ctype".
			 *  - otherwise the base_type is "bad_ctype".
			 */
			if (enum_restrict && first_unfouled &&
			    enum_restrict != first_unfouled) {
				struct position pos =
					expr ? expr->pos : token->pos;

				sparse_error(pos, "incompatible restricted type");
				info(pos, "   expected: %s",
				     show_typename(first_restrict));
				info(pos, "        got: %s",
				     show_typename(enum_ctype));
				if (!parent->fixed_type)
					base_type = &bad_ctype;
			} else if (parent->fixed_type) {
				if (ctype_bw && enum_restrict != tag_restrict &&
				    !mix_bitwise++)
					warning(expr ? expr->pos : token->pos,
						"mixed bitwiseness");
				else if (!ctype_bw &&
					 !is_int_type(enum_ctype) &&
					 enum_ctype != &bad_ctype)
					sparse_error(expr ? expr->pos : token->pos,
						     "enumerator value for '%s' is not an integer constant",
						     show_ident(token->ident));
			} else if (!base_type || enum_ctype == &bad_ctype) {
				base_type = enum_ctype;
			} else if (enum_ctype == base_type) {
				/* nothing */
			} else if (base_bw && ctype_bw) {
				if (is_fouled_type(enum_ctype))
					base_type = enum_ctype;
			} else if (is_int_type(base_type) &&
				   is_int_type(enum_ctype)) {
				base_type = &int_ctype;
			} else if (base_bw != ctype_bw &&
				   (ctype_bw ? is_int_type(base_type) :
					       is_int_type(enum_ctype))) {
				if (!mix_bitwise++)
					warning(expr ? expr->pos : token->pos,
						"mixed bitwiseness");
				if (base_bw)
					base_type = &int_ctype;
			} else if (base_type != &bad_ctype) {
				sparse_error(token->pos, "bad enum definition");
				base_type = &bad_ctype;
			}
			if (!parent->fixed_type)
				parent->ctype.base_type = base_type;
		}
		if (!parent->fixed_type &&
		    base_type &&
		    (is_int_type(base_type) || is_restricted_type(base_type) ||
		     is_fouled_type(base_type)) &&
		    !last_overflow) {
			update_range(&range, lastval.lo, lastval.neg);
		}
		token = next;

		sym->endpos = token->pos;

		if (!match_op(token, ','))
			break;
		token = token->next;
	}
	if (!parent->fixed_type) {
		if (!base_type) {
			sparse_error(token->pos, "empty enum definition");
			base_type = &bad_ctype;
		} else if (!is_int_type(base_type))
			;
		else
			base_type = get_enum_base_type(range, parent->packed);
		sym_set_range(parent, range);
		parent->ctype.base_type = base_type;
		parent->ctype.modifiers |=
			(base_type->ctype.modifiers & MOD_UNSIGNED);
		parent->examined = 0;

		if (mix_bitwise) {
			parent->enum_mix_bitwise = 1;
			return token;
		}
		cast_enum_list(parent->symbol_list, base_type, range);
	} else {
		if (mix_bitwise)
			parent->enum_mix_bitwise = 1;
		if (!parent->symbol_list) {
			sparse_error(token->pos, "empty enum definition");
		} else if (tag_restrict && !mix_bitwise) {
			struct symbol *m;

			FOR_EACH_PTR(parent->symbol_list, m) {
				if (m->initializer && m->initializer->ctype &&
				    is_int_type(m->initializer->ctype) &&
				    !is_restricted_type(m->initializer->ctype) &&
				    !is_fouled_type(m->initializer->ctype))
					m->initializer->ctype = tag_restrict;
			} END_FOR_EACH_PTR(m);
		}
		parent->examined = 0;
	}

	return token;
}

static struct token *enum_specifier(struct token *token, struct symbol *sym, struct decl_state *ctx)
{
	struct token *ret = struct_union_enum_specifier(SYM_ENUM, token, ctx, parse_enum_declaration);
	struct ctype *ctype = &ctx->ctype.base_type->ctype;

	if (!ctype->base_type)
		ctype->base_type = &incomplete_ctype;

	return ret;
}

struct typeof_defer_entry {
	struct symbol *sym;
	int max_budget[2];
	bool active;
};

struct typeof_defer_visit {
	struct typeof_defer_entry *items;
	int nr;
	int cap;
};

static int typeof_defer_enter(struct typeof_defer_visit *vis,
			      struct symbol *sym, int ptr_budget,
			      bool check_incomplete)
{
	int ci = check_incomplete ? 1 : 0;
	int i;

	for (i = 0; i < vis->nr; i++) {
		if (vis->items[i].sym != sym)
			continue;
		if (vis->items[i].active)
			return -1;
		if (vis->items[i].max_budget[ci] >= ptr_budget)
			return -1;
		vis->items[i].max_budget[ci] = ptr_budget;
		vis->items[i].active = true;
		return i;
	}
	if (vis->nr == vis->cap) {
		int new_cap = vis->cap ? vis->cap * 2 : 16;
		struct typeof_defer_entry *ni =
			realloc(vis->items, new_cap * sizeof(*ni));
		if (!ni)
			return -1;
		vis->items = ni;
		vis->cap = new_cap;
	}
	i = vis->nr++;
	vis->items[i].sym = sym;
	vis->items[i].max_budget[0] = -2;
	vis->items[i].max_budget[1] = -2;
	vis->items[i].max_budget[ci] = ptr_budget;
	vis->items[i].active = true;
	return i;
}

static bool type_needs_typeof_defer_rec(struct symbol *sym, int ptr_budget,
					bool check_incomplete,
					struct typeof_defer_visit *visited,
					int depth);

static bool expr_needs_typeof_defer(struct expression *expr,
				    int deref_depth,
				    struct typeof_defer_visit *visited,
				    int depth)
{
	struct expression *e;

	if (!expr)
		return false;
	if (depth > 256)
		return true;
	switch (expr->type) {
	case EXPR_SYMBOL: {
		struct symbol *s = expr->symbol;
		struct symbol *def;
		int idx;
		bool res = false;

		if (!s || s->context_dependent ||
		    (s->ctype.modifiers & MOD_INLINE))
			return true;
		def = current_tu_definition(s);
		if ((def && (def->ctype.modifiers & MOD_INLINE)) ||
		    (s->definition && (s->definition->ctype.modifiers & MOD_INLINE)))
			return true;
		if (is_fn_sym(s) && !def &&
		    (in_preamble(s) || inline_fn_body_depth))
			return true;
		/*
		 * The type of a parameter that contains an unprototyped
		 * function type may still be completed into a composite
		 * type when the function definition is evaluated (see
		 * inherit_composite_prototype()).
		 */
		if (s->is_param && has_unprototyped_fn(s->ctype.base_type, 0))
			return true;
		idx = typeof_defer_enter(visited, s, deref_depth, true);
		if (idx < 0)
			return false;
		/*
		 * The type of an __auto_type or C23 auto object that has not
		 * yet been deduced depends on the type of its initializer,
		 * e.g. on the type of such a parameter.
		 */
		if (s->ctype.base_type == &autotype_ctype && s->initializer)
			res = expr_needs_typeof_defer(s->initializer,
						      deref_depth, visited,
						      depth + 1);
		else if (!s->ident && s->initializer)
			res = expr_needs_typeof_defer(s->initializer, 1,
						      visited, depth + 1);
		if (!res)
			res = type_needs_typeof_defer_rec(s, deref_depth, true,
							  visited, depth + 1);
		visited->items[idx].active = false;
		return res;
	}
	case EXPR_TYPE:
		return type_needs_typeof_defer_rec(expr->symbol, 1, true,
						   visited, depth + 1);
	case EXPR_STATEMENT:
		return true;
	case EXPR_INITIALIZER:
		FOR_EACH_PTR(expr->expr_list, e) {
			if (expr_needs_typeof_defer(e, deref_depth,
						    visited, depth + 1))
				return true;
		} END_FOR_EACH_PTR(e);
		return false;
	case EXPR_IDENTIFIER:
		return expr_needs_typeof_defer(expr->ident_expression,
					       deref_depth, visited, depth + 1);
	case EXPR_INDEX:
		return expr_needs_typeof_defer(expr->idx_expression,
					       deref_depth, visited, depth + 1);
	case EXPR_POS:
		return expr_needs_typeof_defer(expr->init_expr,
					       deref_depth, visited, depth + 1);
	case EXPR_SLICE:
		return expr_needs_typeof_defer(expr->base,
					       deref_depth, visited, depth + 1);
	case EXPR_PREOP: {
		int next_deref = 1;

		if (expr->op == '*' ||
		    expr->op == SPECIAL_INCREMENT ||
		    expr->op == SPECIAL_DECREMENT)
			next_deref = deref_depth + 1;
		else if (expr->op == '(')
			next_deref = deref_depth;
		else if (expr->op == '&' && deref_depth > 1)
			next_deref = deref_depth - 1;
		return expr_needs_typeof_defer(expr->unop, next_deref,
					       visited, depth + 1);
	}
	case EXPR_POSTOP:
		return expr_needs_typeof_defer(expr->unop, deref_depth + 1,
					       visited, depth + 1);
	case EXPR_BINOP: {
		int next_deref = (expr->op == '+' || expr->op == '-') ?
				 deref_depth + 1 : 1;

		return expr_needs_typeof_defer(expr->left, next_deref,
					       visited, depth + 1) ||
		       expr_needs_typeof_defer(expr->right, next_deref,
					       visited, depth + 1);
	}
	case EXPR_COMPARE:
	case EXPR_LOGICAL:
		return expr_needs_typeof_defer(expr->left, 1,
					       visited, depth + 1) ||
		       expr_needs_typeof_defer(expr->right, 1,
					       visited, depth + 1);
	case EXPR_ASSIGNMENT: {
		int left_deref = (expr->op == SPECIAL_ADD_ASSIGN ||
				  expr->op == SPECIAL_SUB_ASSIGN) ?
				 deref_depth + 1 : deref_depth;

		return expr_needs_typeof_defer(expr->left, left_deref,
					       visited, depth + 1) ||
		       expr_needs_typeof_defer(expr->right, deref_depth,
					       visited, depth + 1);
	}
	case EXPR_COMMA:
		return expr_needs_typeof_defer(expr->left, 1,
					       visited, depth + 1) ||
		       expr_needs_typeof_defer(expr->right, deref_depth,
					       visited, depth + 1);
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		return expr_needs_typeof_defer(expr->conditional,
					       expr->cond_true ? 1 : deref_depth,
					       visited, depth + 1) ||
		       expr_needs_typeof_defer(expr->cond_true, deref_depth,
					       visited, depth + 1) ||
		       expr_needs_typeof_defer(expr->cond_false, deref_depth,
					       visited, depth + 1);
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
	case EXPR_SIZEOF:
	case EXPR_PTRSIZEOF:
	case EXPR_ALIGNOF: {
		int cast_budget = (expr->type == EXPR_CAST ||
				   expr->type == EXPR_FORCE_CAST ||
				   expr->type == EXPR_IMPLIED_CAST) ?
				  deref_depth : 1;

		if (type_needs_typeof_defer_rec(expr->cast_type, cast_budget,
						true, visited, depth + 1))
			return true;
		return expr_needs_typeof_defer(expr->cast_expression, 1,
					       visited, depth + 1);
	}
	case EXPR_HAS_ATTRIBUTE:
		if (type_needs_typeof_defer_rec(expr->has_attr_sym, 1, true,
						visited, depth + 1))
			return true;
		return expr_needs_typeof_defer(expr->has_attr_expr, 1,
					       visited, depth + 1);
	case EXPR_CALL: {
		bool poly_ret = false;

		if (expr_needs_typeof_defer(expr->fn, deref_depth + 1,
					    visited, depth + 1))
			return true;
		if (expr->fn) {
			struct expression *fn = expr->fn;
			struct symbol *fn_sym = NULL;

			while (fn && fn->type == EXPR_PREOP && fn->op == '(')
				fn = fn->unop;
			if (fn && fn->type == EXPR_SYMBOL)
				fn_sym = fn->symbol;
			while (fn_sym && (fn_sym->type == SYM_NODE ||
					  fn_sym->type == SYM_PTR))
				fn_sym = fn_sym->ctype.base_type;
			if (fn_sym && fn_sym->type == SYM_FN &&
			    !fn_sym->ctype.base_type)
				poly_ret = true;
		}
		FOR_EACH_PTR(expr->args, e) {
			if (expr_needs_typeof_defer(e,
						    poly_ret ? deref_depth + 1 : 1,
						    visited, depth + 1))
				return true;
		} END_FOR_EACH_PTR(e);
		return false;
	}
	case EXPR_DEREF:
		return expr_needs_typeof_defer(expr->deref, deref_depth,
					       visited, depth + 1);
	case EXPR_OFFSETOF:
		if (type_needs_typeof_defer_rec(expr->in, 1, true,
						visited, depth + 1))
			return true;
		if (expr->op == '[' &&
		    expr_needs_typeof_defer(expr->index, 1,
					    visited, depth + 1))
			return true;
		return expr_needs_typeof_defer(expr->down, 1,
					       visited, depth + 1);
	case EXPR_GENERIC: {
		struct type_expression *map;

		if (expr_needs_typeof_defer(expr->control, 1,
					    visited, depth + 1))
			return true;
		if (expr_needs_typeof_defer(expr->def, deref_depth,
					    visited, depth + 1))
			return true;
		for (map = expr->map; map; map = map->next) {
			if (type_needs_typeof_defer_rec(map->type, 1, true,
							visited, depth + 1) ||
			    expr_needs_typeof_defer(map->expr, deref_depth,
						    visited, depth + 1))
				return true;
		}
		return false;
	}
	default:
		return false;
	}
}

static bool type_needs_typeof_defer_rec(struct symbol *sym, int ptr_budget,
					bool check_incomplete,
					struct typeof_defer_visit *visited,
					int depth)
{
	struct symbol *s;
	int idx;

	if (!sym)
		return false;
	if (depth > 256)
		return true;
	if (sym_extra_get(sym, type_accessed_syms) && ptr_budget >= 0)
		return true;
	switch (sym->type) {
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		if (sym->initializer) {
			int budget = ptr_budget > 0 ? ptr_budget : 1;
			bool res;

			idx = typeof_defer_enter(visited, sym, budget, true);
			if (idx < 0)
				return false;
			res = expr_needs_typeof_defer(sym->initializer, budget,
						      visited, depth + 1);
			visited->items[idx].active = false;
			return res;
		}
		return true;
	case SYM_PTR: {
		int next_budget = sym_extra_get(sym, deferred_f_modifiers) ?
				  ptr_budget :
				  (ptr_budget > 0 ? ptr_budget - 1 : -1);

		return type_needs_typeof_defer_rec(sym->ctype.base_type,
						   next_budget,
						   check_incomplete, visited,
						   depth + 1);
	}
	case SYM_ARRAY: {
		int next_budget = ptr_budget > 0 ? ptr_budget - 1 : ptr_budget;
		bool res;

		idx = typeof_defer_enter(visited, sym, ptr_budget,
					 check_incomplete);
		if (idx < 0)
			return false;
		res = expr_needs_typeof_defer(sym->array_size, 1,
					      visited, depth + 1);
		if (!res)
			res = type_needs_typeof_defer_rec(sym->ctype.base_type,
							  next_budget,
							  check_incomplete,
							  visited, depth + 1);
		visited->items[idx].active = false;
		return res;
	}
	case SYM_NODE:
		if (sym_extra_get(sym, typedef_source) && in_preamble(sym_extra_get(sym, typedef_source))) {
			struct symbol *prev;

			for (prev = sym_extra_get(sym, typedef_source); prev;
			     prev = sym_extra_get(prev, visible_same)) {
				struct symbol *pbase =
					sym_extra_get(prev, preamble_raw_fn) ?
					sym_extra_get(prev, preamble_raw_fn) :
					prev->ctype.base_type;

				if (type_needs_typeof_defer_rec(pbase,
								ptr_budget,
								check_incomplete,
								visited,
								depth + 1))
					return true;
			}
		}
		return type_needs_typeof_defer_rec(sym->ctype.base_type, ptr_budget,
						   check_incomplete, visited, depth + 1);
	case SYM_BITFIELD:
	case SYM_RESTRICT:
	case SYM_FOULED:
		return type_needs_typeof_defer_rec(sym->ctype.base_type, ptr_budget,
						   check_incomplete, visited, depth + 1);
	case SYM_FN:
		idx = typeof_defer_enter(visited, sym, ptr_budget, check_incomplete);
		if (idx < 0)
			return false;
		if (type_needs_typeof_defer_rec(sym->ctype.base_type, ptr_budget,
						check_incomplete, visited, depth + 1)) {
			visited->items[idx].active = false;
			return true;
		}
		FOR_EACH_PTR(sym->arguments, s) {
			if (type_needs_typeof_defer_rec(s, 0, check_incomplete,
							visited, depth + 1)) {
				visited->items[idx].active = false;
				return true;
			}
		} END_FOR_EACH_PTR(s);
		visited->items[idx].active = false;
		return false;
	case SYM_ENUM:
		return check_incomplete && ptr_budget >= 0 && !sym->endpos.line;
	case SYM_STRUCT:
	case SYM_UNION:
		if (ptr_budget < 0)
			return false;
		if (check_incomplete && (!sym->endpos.line || sym->bit_size < 0))
			return true;
		idx = typeof_defer_enter(visited, sym, ptr_budget, check_incomplete);
		if (idx < 0)
			return false;
		FOR_EACH_PTR(sym->symbol_list, s) {
			if (type_needs_typeof_defer_rec(s, ptr_budget, check_incomplete,
							visited, depth + 1)) {
				visited->items[idx].active = false;
				return true;
			}
		} END_FOR_EACH_PTR(s);
		visited->items[idx].active = false;
		return false;
	default:
		return false;
	}
}

static bool type_has_typeof(struct symbol *sym)
{
	struct typeof_defer_visit visited = { 0 };
	bool res = type_needs_typeof_defer_rec(sym, 0, false, &visited, 0);

	free(visited.items);
	return res;
}

/*
 * Record the object named by a nested typeof(), e.g. 'x' in
 * 'extern typeof(typeof(x)) x;', if the declarator did not derive another
 * type from the typeof() type, such that self-redeclarations are recognized.
 */
static void apply_typeof_target(struct symbol *sym, struct decl_state *ctx)
{
	if (ctx->typeof_target && sym->ctype.base_type == ctx->typeof_base)
		sym_extra_set(sym, typeof_target, ctx->typeof_target);
}

static inline void merge_ctx_typedef_alignment(struct decl_state *ctx,
						const struct symbol *sym)
{
	unsigned int td_align = node_specifier_typedef_alignment(sym);

	if (td_align > ctx->typedef_alignment)
		ctx->typedef_alignment = td_align;
	if ((sym->has_aligned && !sym->has_alignas) ||
	    sym->typedef_align_locked)
		ctx->typedef_align_locked = 1;
}

static inline void clear_ctx_transient_alignment(struct decl_state *ctx)
{
	ctx->typedef_alignment = 0;
	ctx->typedef_align_locked = 0;
	if (!ctx->packed && !ctx->has_aligned && !ctx->has_alignas)
		ctx->ctype.alignment = 0;
}

static void inherit_array_typedef_alignment(struct position pos,
					    struct decl_state *ctx,
					    const struct symbol *sym)
{
	struct symbol *base = ctx->ctype.base_type;

	if (!base || base->type != SYM_ARRAY) {
		struct symbol *unwrapped = base;

		while (unwrapped && unwrapped->type == SYM_NODE)
			unwrapped = unwrapped->ctype.base_type;
		if (unwrapped &&
		    (unwrapped->type == SYM_TYPEOF ||
		     unwrapped->type == SYM_TYPEOF_UNQUAL ||
		     unwrapped->type == SYM_ARRAY) &&
		    (sym->has_aligned || sym->has_alignas || sym->packed ||
		     sym->explicit_alignment || sym->typedef_alignment)) {
			struct symbol *node = alloc_symbol(pos, SYM_NODE);

			node->ctype.base_type = base;
			node->ctype.alignment = sym->ctype.alignment;
			node->typedef_alignment =
				node_specifier_typedef_alignment(sym);
			if ((sym->has_aligned && !sym->has_alignas) ||
			    sym->typedef_align_locked)
				node->typedef_align_locked = 1;
			apply_array_align_overrides(node, sym);
			ctx->ctype.base_type = node;
			if (!ctx->packed && !ctx->has_aligned && !ctx->has_alignas)
				ctx->ctype.alignment = 0;
			return;
		}
		merge_ctx_typedef_alignment(ctx, sym);
		return;
	}
	if (sym->has_aligned || sym->has_alignas || sym->packed ||
	    sym->explicit_alignment || sym->typedef_alignment) {
		struct symbol *arr = alloc_symbol(pos, SYM_ARRAY);

		sym_copy(arr, base);
		arr->aux = NULL;
		sym_extra_set(arr, orig_array, sym_extra_get(base, orig_array) ? sym_extra_get(base, orig_array) : base);
		arr->examined = 0;
		arr->needs_reexam = 0;
		arr->ctype.alignment = 0;
		sym_extra_set(arr, vla_freezes, dup_symbol_list(sym_extra_get(base, vla_freezes)));
		apply_array_align_overrides(arr, sym);
		ctx->ctype.base_type = arr;
	}
	/*
	 * Array typedef alignment belongs on the array type itself rather
	 * than propagating into ctx->typedef_alignment for outer dimensions
	 * or pointer targets.
	 */
	if (!ctx->packed && !ctx->has_aligned && !ctx->has_alignas)
		ctx->ctype.alignment = 0;
}

static struct token *parse_typename_td(struct token *token, struct symbol **p,
				       int *forced, struct symbol **td_source,
				       struct symbol **td_base);

static bool type_has_array_size_rec(struct symbol *sym, bool in_record,
				    int depth)
{
	while (sym && depth++ < 32) {
		if (sym->type == SYM_ARRAY) {
			if (sym->array_size || in_record)
				return true;
			sym = sym->ctype.base_type;
			continue;
		}
		if (sym->type == SYM_BITFIELD && in_record)
			return true;
		if (sym->type == SYM_STRUCT || sym->type == SYM_UNION) {
			struct symbol *m;

			if (!in_record && sym->examined)
				return false;
			if (in_record && sym->defined)
				return true;
			FOR_EACH_PTR(sym->symbol_list, m) {
				if (type_has_array_size_rec(m, true, depth + 1))
					return true;
			} END_FOR_EACH_PTR(m);
			return false;
		}
		if (sym->type == SYM_FN) {
			struct symbol *arg;

			if (type_has_array_size_rec(sym->ctype.base_type,
						    false, depth + 1))
				return true;
			FOR_EACH_PTR(sym->arguments, arg) {
				if (type_has_array_size_rec(arg, false,
							    depth + 1))
					return true;
			} END_FOR_EACH_PTR(arg);
			return false;
		}
		if ((sym->type == SYM_TYPEOF || sym->type == SYM_TYPEOF_UNQUAL) &&
		    !sym->initializer) {
			sym = sym->ctype.base_type;
			continue;
		}
		if (sym->type != SYM_NODE && sym->type != SYM_PTR &&
		    sym->type != SYM_RESTRICT)
			break;
		if (in_record && sym->type == SYM_PTR)
			return false;
		sym = sym->ctype.base_type;
	}
	return false;
}

static bool type_has_array_size(struct symbol *sym)
{
	return type_has_array_size_rec(sym, false, 0);
}

static bool type_has_undef_fixed_enum_rec(struct symbol *sym, int depth)
{
	while (sym && depth++ < 32) {
		if (sym->type == SYM_ENUM)
			return !sym->defined && sym->fixed_type;
		if (sym->type == SYM_STRUCT || sym->type == SYM_UNION) {
			struct symbol *m;

			if (!sym->defined)
				return false;
			FOR_EACH_PTR(sym->symbol_list, m) {
				if (type_has_undef_fixed_enum_rec(m, depth + 1))
					return true;
			} END_FOR_EACH_PTR(m);
			return false;
		}
		if ((sym->type == SYM_TYPEOF || sym->type == SYM_TYPEOF_UNQUAL) &&
		    !sym->initializer) {
			sym = sym->ctype.base_type;
			continue;
		}
		if (sym->type != SYM_NODE && sym->type != SYM_ARRAY &&
		    sym->type != SYM_RESTRICT && sym->type != SYM_FOULED &&
		    sym->type != SYM_BITFIELD)
			break;
		sym = sym->ctype.base_type;
	}
	return false;
}

static bool type_has_undef_fixed_enum(struct symbol *sym)
{
	return type_has_undef_fixed_enum_rec(sym, 0);
}

static struct token *typeof_specifier_helper(struct token *token, struct symbol *sym, struct decl_state *ctx, bool qual)
{

	if (!match_op(token, '(')) {
		sparse_error(token->pos, "expected '(' after typeof");
		return token;
	}
	if (lookup_type(token->next)) {
		struct symbol *sym, *td_source = NULL, *td_base = NULL;
		parse_uneval_depth++;
		token = parse_typename_td(token->next, &sym, NULL, &td_source,
					  &td_base);
		parse_uneval_depth--;
		check_typename_storage(sym);
		if (type_has_typeof(sym) ||
		    type_has_array_size(sym) ||
		    type_has_undef_fixed_enum(sym) ||
		    (td_source && td_source->namespace == NS_TYPEDEF &&
		     (td_source->deferred_typeof_check ||
		      td_source->typedef_user_chain ||
		      type_has_typeof(td_source) ||
		      has_unprototyped_fn(td_source->ctype.base_type, 0)) &&
		     !td_source->deferred_dup_done &&
		     (!in_preamble(td_source) || !in_preamble(sym) ||
		      sym_extra_get(td_source, visible_same)))) {
			struct symbol *typeof_sym = alloc_symbol(token->pos, qual ? SYM_TYPEOF : SYM_TYPEOF_UNQUAL);
			typeof_sym->ctype.base_type = sym;
			ctx->ctype.base_type = typeof_sym;
			if (td_source) {
				ctx->td_source = td_source;
				ctx->td_base = td_base;
			}
			return expect(token, ')', "after typeof");
		}
		{
			struct symbol *typeof_target = qual ? typeof_unwrap_target(sym) : NULL;
			bool has_explicit_qual = sym->ctype.as ||
				(sym->ctype.modifiers & (MOD_NODEREF | MOD_SAFE));

			unevaluated_expr_depth++;
			sym = examine_symbol_type(sym);
			unevaluated_expr_depth--;
			if (!qual) {
				sym->ctype.modifiers &= ~MOD_QUALIFIER;
				if (!sym->ctype.base_type || sym->ctype.base_type->type != SYM_ARRAY)
					sym->ctype.modifiers &= ~MOD_ATOMIC;
				sym->ctype.as = NULL;
				sym->ctype.base_type = strip_array_qualifiers(sym->ctype.base_type);
			}
			if (typeof_target && !has_explicit_qual && !sym->ctype.as &&
			    !is_fn_sym(sym)) {
				/*
				 * Any noderef or safe attribute comes from the
				 * base type and is picked up again when the
				 * declared symbol is examined. Do not let it
				 * look like an explicit attribute that would
				 * prevent inheriting the address space of the
				 * typeof() target.
				 */
				sym->ctype.modifiers &= ~(MOD_NODEREF | MOD_SAFE);
				ctx->typeof_target = typeof_target;
				ctx->typeof_base = sym->ctype.base_type;
			}
			ctx->ctype.base_type = sym->ctype.base_type;
			apply_ctype(token->pos, &ctx->ctype, &sym->ctype);
			if (qual && td_source &&
			    !(ctx->ctype.modifiers & ~MOD_USERTYPE) &&
			    (sym->ctype.base_type == td_source->ctype.base_type ||
			     (td_base && sym->ctype.base_type == td_base))) {
				ctx->td_source = td_source;
				ctx->td_base = sym->ctype.base_type;
			}
		}
		inherit_array_typedef_alignment(token->pos, ctx, sym);
	} else {
		struct symbol *typeof_sym = alloc_symbol(token->pos, qual? SYM_TYPEOF : SYM_TYPEOF_UNQUAL);
		struct statement *saved_decl_stmt = current_decl_stmt;

		current_decl_stmt = NULL;
		parse_uneval_depth++;
		token = parse_expression(token->next, &typeof_sym->initializer);
		parse_uneval_depth--;
		current_decl_stmt = saved_decl_stmt;

		typeof_sym->endpos = token->pos;
		if (!typeof_sym->initializer) {
			sparse_error(token->pos, "expected expression after the '(' token");
			typeof_sym = &bad_ctype;
		}
		ctx->ctype.base_type = typeof_sym;
	}
	return expect(token, ')', "after typeof");
}

static struct token *typeof_specifier(struct token *token, struct symbol *sym, struct decl_state *ctx)
{
	return typeof_specifier_helper(token, sym, ctx, true);
}

static struct token *typeof_unqual_specifier(struct token *token, struct symbol *sym, struct decl_state *ctx)
{
	return typeof_specifier_helper(token, sym, ctx, false);
}

static struct token *autotype_specifier(struct token *token, struct symbol *sym, struct decl_state *ctx)
{
	ctx->ctype.base_type = &autotype_ctype;
	ctx->autotype = 1;
	return token;
}

static struct token *auto_specifier(struct token *token, struct symbol *sym,
				    struct decl_state *ctx)
{
	if (ctx->has_auto)
		sparse_error(token->pos, "duplicate auto");
	ctx->has_auto = 1;
	return token;
}

static struct token *constexpr_specifier(struct token *token,
					 struct symbol *sym,
					 struct decl_state *ctx)
{
	if (ctx->is_constexpr)
		sparse_error(token->pos, "duplicate constexpr");
	ctx->is_constexpr = 1;
	ctx->ctype.modifiers |= MOD_CONSTEXPR;
	return token;
}

static void apply_constexpr_const(struct symbol *sym)
{
	struct ctype *ctype;

	if (!sym)
		return;
	sym->ctype.modifiers |= MOD_CONST;
	ctype = &sym->ctype;
	while (ctype->base_type) {
		struct symbol *base = ctype->base_type;
		if (base->type != SYM_NODE && base->type != SYM_ARRAY)
			break;
		struct symbol *copy = alloc_symbol(base->pos, base->type);
		sym_copy(copy, base);
		copy->aux = NULL;
		copy->ctype.modifiers |= MOD_CONST;
		if (copy->type == SYM_ARRAY) {
			sym_extra_set(copy, vla_freezes, dup_symbol_list(sym_extra_get(base, vla_freezes)));
			sym_extra_set(copy, orig_array,
				      sym_extra_get(base, orig_array) ?
				      sym_extra_get(base, orig_array) : base);
		}
		ctype->base_type = copy;
		ctype = &copy->ctype;
	}
}

static struct token *bitint_specifier(struct token *token, struct symbol *sym,
				      struct decl_state *ctx)
{
	struct expression *expr = NULL;

	if (standard < STANDARD_C23 && Wpedantic)
		warning(token->pos, "'_BitInt' is a C23 feature");

	ctx->bitint_pos = token->pos;
	if (!match_op(token, '(')) {
		sparse_error(token->pos, "expected '(' after '_BitInt'");
		ctx->bitint_width = -1;
		return token;
	}
	{
		unsigned int saved = context_dependent_exprs;

		token = conditional_expression(token->next, &expr);
		if (!expr) {
			sparse_error(token->pos,
				     "expected expression for _BitInt width");
			ctx->bitint_width = -1;
		} else {
			ctx->bitint_width =
				const_nonneg_expression_value(expr);
		}
		context_dependent_exprs = saved;
	}
	token = expect(token, ')', "after _BitInt width");
	return token;
}

static struct token *ignore_attribute(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	struct expression *expr = NULL;
	if (match_op(token, '(')) {
		/* Accept an empty argument list, e.g. __attribute__((nonnull())) */
		if (match_op(token->next, ')')) {
			token = token->next->next;
		} else {
			unsigned int saved = context_dependent_exprs;

			token = parens_expression(token, &expr, "in attribute");
			context_dependent_exprs = saved;
		}
	}
	return token;
}

static struct token *attribute_packed(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	if (!ctx->explicit_alignment)
		ctx->ctype.alignment = 1;
	else
		ctx->ctype.alignment = ctx->explicit_alignment;
	ctx->packed = 1;
	return token;
}

static struct token *attribute_aligned(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	long long alignment = max_alignment;

	if (match_op(token, '('))
		token = parse_parens_const_value(token, "in attribute",
						 &alignment, NULL, NULL);
	if (alignment <= 0 || alignment > INT_MAX || (alignment & (alignment - 1))) {
		warning(token->pos, "I don't like non-power-of-2 alignments");
		return token;
	} else {
		if (alignment > ctx->explicit_alignment)
			ctx->explicit_alignment = alignment;
		if (ctx->packed)
			ctx->ctype.alignment = ctx->explicit_alignment;
		else if (alignment > ctx->ctype.alignment)
			ctx->ctype.alignment = alignment;
	}
	ctx->has_aligned = 1;
	ctx->ctype.modifiers |= MOD_ALIGNED;
	ctx->typedef_mods &= ~MOD_ALIGNED;
	return token;
}

static struct token *attribute_cleanup(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	struct expression *expr = NULL;

	if (match_op(token, '(')) {
		unsigned int saved = context_dependent_exprs;

		token = token->next;
		if (match_op(token, ')'))
			sparse_error(token->pos, "an argument is expected for attribute 'cleanup'");
		else if (token_type(token) != TOKEN_IDENT)
			sparse_error(token->pos, "argument is not an identifier");
		token = primary_expression(token, &expr);
		context_dependent_exprs = saved;
		if (expr && expr->type == EXPR_SYMBOL && match_op(token, ')'))
			ctx->cleanup = expr;
		return expect(token, ')', "after attribute's argument'");
	}

	sparse_error(token->pos, "an argument is expected for attribute 'cleanup'");
	return token;
}

static void apply_mod(struct position *pos, unsigned long *mods, unsigned long mod)
{
	if (*mods & mod & ~MOD_DUP_OK)
		warning(*pos, "duplicate %s", modifier_name(mod));
	*mods |= mod;
}

static void apply_qualifier(struct position *pos, struct ctype *ctx, unsigned long qual)
{
	apply_mod(pos, &ctx->modifiers, qual);
}

static struct token *attribute_modifier(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	apply_mod(&token->pos, &ctx->ctype.modifiers, attr->ctype.modifiers);
	ctx->typedef_mods &= ~attr->ctype.modifiers;
	return token;
}

static struct token *attribute_function(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	apply_mod(&token->pos, &ctx->f_modifiers, attr->ctype.modifiers);
	return token;
}

static struct token *attribute_bitwise(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	if (Wbitwise)
		attribute_modifier(token, attr, ctx);
	return token;
}

static struct ident *numerical_address_space(int asn)
{
	char buff[32];

	if (!asn)
		return NULL;
	sprintf(buff, "<asn:%d>", asn);
	return built_in_ident(buff);
}

static struct token *attribute_address_space(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	struct expression *expr = NULL;
	struct ident *as = NULL;
	struct token *next;

	token = expect(token, '(', "after address_space attribute");
	switch (token_type(token)) {
	case TOKEN_NUMBER:
		next = primary_expression(token, &expr);
		if (expr->type != EXPR_VALUE || expr->value > INT_MAX)
			goto invalid;
		as = numerical_address_space(expr->value);
		break;
	case TOKEN_IDENT:
		next = token->next;
		as = token->ident;
		break;
	default:
		next = token->next;
	invalid:
		as = NULL;
		warning(token->pos, "invalid address space name");
	}

	if (Waddress_space && as) {
		if (ctx->ctype.as)
			sparse_error(token->pos,
				     "multiple address spaces given: %s & %s",
				     show_as(ctx->ctype.as), show_as(as));
		ctx->ctype.as = as;
	}
	token = expect(next, ')', "after address_space attribute");
	return token;
}

static inline bool is_int_or_enum(struct symbol *ctype)
{
	if (!ctype)
		return false;
	if (ctype->type == SYM_ENUM)
		return true;
	if (ctype->ctype.base_type == &int_type)
		return true;
	if (ctype->type == SYM_NODE && ctype->ctype.base_type &&
	    (ctype->ctype.base_type->type == SYM_ENUM ||
	     ctype->ctype.base_type->ctype.base_type == &int_type))
		return true;
	return false;
}

static inline bool is_unsigned_mode_type(struct symbol *ctype)
{
	if (!ctype)
		return false;
	if (ctype->type == SYM_NODE || ctype->type == SYM_ENUM)
		examine_symbol_type(ctype);
	while (ctype && (ctype->type == SYM_NODE || ctype->type == SYM_ENUM)) {
		if (ctype->ctype.modifiers & MOD_UNSIGNED)
			return true;
		if (ctype->ctype.modifiers & MOD_SIGNED)
			return false;
		ctype = ctype->ctype.base_type;
	}
	return ctype && (ctype->ctype.modifiers & MOD_UNSIGNED);
}

static struct symbol *to_QI_mode(struct symbol *ctype)
{
	if (!is_int_or_enum(ctype))
		return NULL;
	if (cbase_type(ctype) == &char_ctype)
		return &char_ctype;
	return is_unsigned_mode_type(ctype) ? &uchar_ctype : &schar_ctype;
}

static struct symbol *to_HI_mode(struct symbol *ctype)
{
	if (!is_int_or_enum(ctype))
		return NULL;
	return is_unsigned_mode_type(ctype) ? &ushort_ctype : &sshort_ctype;
}

static struct symbol *to_SI_mode(struct symbol *ctype)
{
	if (!is_int_or_enum(ctype))
		return NULL;
	return is_unsigned_mode_type(ctype) ? &uint_ctype : &sint_ctype;
}

static struct symbol *to_DI_mode(struct symbol *ctype)
{
	if (!is_int_or_enum(ctype))
		return NULL;
	return is_unsigned_mode_type(ctype) ? &ullong_ctype : &sllong_ctype;
}

static struct symbol *to_TI_mode(struct symbol *ctype)
{
	if (!is_int_or_enum(ctype))
		return NULL;
	return is_unsigned_mode_type(ctype) ? &uint128_ctype : &sint128_ctype;
}

static struct symbol *to_pointer_mode(struct symbol *ctype)
{
	if (!is_int_or_enum(ctype))
		return NULL;
	return is_unsigned_mode_type(ctype) ? uintptr_ctype : intptr_ctype;
}

static struct symbol *to_word_mode(struct symbol *ctype)
{
	if (!is_int_or_enum(ctype))
		return NULL;
	return is_unsigned_mode_type(ctype) ? &ulong_ctype : &slong_ctype;
}

static struct token *attribute_mode(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	token = expect(token, '(', "after mode attribute");
	if (token_type(token) == TOKEN_IDENT) {
		struct symbol *mode = lookup_keyword(token->ident, NS_KEYWORD);
		if (mode && mode->op->type & KW_MODE)
			ctx->mode = mode->op;
		else
			sparse_error(token->pos, "unknown mode attribute %s", show_ident(token->ident));
		token = token->next;
	} else
		sparse_error(token->pos, "expect attribute mode symbol\n");
	token = expect(token, ')', "after mode attribute");
	return token;
}

static struct token *attribute_context(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	struct context *context = alloc_context();
	struct expression *args[3];
	unsigned int saved = context_dependent_exprs;
	int idx = 0;

	token = expect(token, '(', "after context attribute");
	token = conditional_expression(token, &args[0]);
	token = expect(token, ',', "after context 1st argument");
	token = conditional_expression(token, &args[1]);
	if (match_op(token, ',')) {
		token = token->next;
		token = conditional_expression(token, &args[2]);
		token = expect(token, ')', "after context 3rd argument");
		context->context = args[0];
		idx++;
	} else {
		token = expect(token, ')', "after context 2nd argument");
	}
	context->in =  get_expression_value(preamble_eval_expr(args[idx++]));
	context->out = get_expression_value(preamble_eval_expr(args[idx++]));
	add_ptr_list(&ctx->ctype.contexts, context);
	/*
	 * The context expression is not evaluated when the type of the
	 * declared symbol is examined.
	 */
	context_dependent_exprs = saved;
	return token;
}

static struct token *attribute_designated_init(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	if (ctx->ctype.base_type && ctx->ctype.base_type->type == SYM_STRUCT) {
		struct symbol *tag = ctx->ctype.base_type;
		struct symbol *orig = find_preamble_tag_orig(tag);

		if (!tag->designated_init) {
			bool sync = preamble_tag_clone_up_to_date(tag);

			save_tu_preamble_enum(tag);
			tag->designated_init = 1;
			bump_tag_def_gen();
			sym_extra_set(tag, attr_gen, tag_def_gen);
			if (sync)
				sync_preamble_tag_clone_attr(tag);
		}
		if (orig && !orig->designated_init) {
			bool sync = preamble_tag_clone_up_to_date(orig);

			save_tu_preamble_enum(orig);
			orig->designated_init = 1;
			bump_tag_def_gen();
			sym_extra_set(orig, attr_gen, tag_def_gen);
			if (sync)
				sync_preamble_tag_clone_attr(orig);
		}
	} else if (!ctx->ctype.base_type)
		ctx->designated_init = 1;
	else
		warning(token->pos, "attribute designated_init applied to non-structure type");
	return token;
}

static struct token *attribute_transparent_union(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	if (Wtransparent_union)
		warning(token->pos, "attribute __transparent_union__");

	if (ctx->ctype.base_type && ctx->ctype.base_type->type == SYM_UNION) {
		struct symbol *tag = ctx->ctype.base_type;
		struct symbol *orig = find_preamble_tag_orig(tag);

		if (!tag->transparent_union) {
			bool sync = preamble_tag_clone_up_to_date(tag);

			save_tu_preamble_enum(tag);
			tag->transparent_union = 1;
			bump_tag_def_gen();
			sym_extra_set(tag, attr_gen, tag_def_gen);
			if (sync)
				sync_preamble_tag_clone_attr(tag);
		}
		if (orig && !orig->transparent_union) {
			bool sync = preamble_tag_clone_up_to_date(orig);

			save_tu_preamble_enum(orig);
			orig->transparent_union = 1;
			bump_tag_def_gen();
			sym_extra_set(orig, attr_gen, tag_def_gen);
			if (sync)
				sync_preamble_tag_clone_attr(orig);
		}
	} else if (!ctx->ctype.base_type)
		ctx->transparent_union = 1;
	else
		warning(token->pos, "attribute __transparent_union__ applied to non-union type");
	return token;
}

static struct token *skip_parens(struct token *token)
{
	if (match_op(token, '(')) {
		int depth = 1;
		token = token->next;
		while (depth && !eof_token(token)) {
			if (match_op(token, '('))
				depth++;
			else if (match_op(token, ')'))
				depth--;
			token = token->next;
		}
	}
	return token;
}

static struct token *recover_unknown_attribute(struct token *token)
{
	if (Wunknown_attribute)
		warning(token->pos, "unknown attribute '%s'", show_ident(token->ident));
	return skip_parens(token->next);
}

static struct token *attribute_specifier(struct token *token, struct symbol *sym, struct decl_state *ctx)
{
	token = expect(token, '(', "after attribute");
	token = expect(token, '(', "after attribute");

	while (token_type(token) == TOKEN_IDENT) {
		struct symbol *attr = lookup_keyword(token->ident, NS_KEYWORD);
		if (attr && attr->op->attribute)
			token = attr->op->attribute(token->next, attr, ctx);
		else
			token = recover_unknown_attribute(token);

		if (!match_op(token, ','))
			break;
		token = token->next;
	}

	token = expect(token, ')', "after attribute");
	token = expect(token, ')', "after attribute");
	return token;
}

static unsigned long decl_modifiers(struct decl_state *ctx)
{
	unsigned long mask = MOD_DECLARE & ~ctx->typedef_mods;
	unsigned long mods = ctx->ctype.modifiers & mask;
	ctx->ctype.modifiers &= ~mask;
	return ctx->storage_class | mods;
}

static struct token *storage_specifier(struct token *next, struct symbol *sym, struct decl_state *ctx)
{
	int is_tls = ctx->ctype.modifiers & MOD_TLS;
	unsigned long class = sym->ctype.modifiers;
	const char *storage = modifier_name(class);

	/* __thread can be used alone, or with extern or static */
	if (is_tls && (class & ~(MOD_STATIC|MOD_EXTERN)))
		sparse_error(next->pos, "__thread cannot be used with '%s'", storage);
	else if (!ctx->storage_class)
		ctx->storage_class = class;
	else if (ctx->storage_class == class)
		sparse_error(next->pos, "duplicate %s", storage);
	else
		sparse_error(next->pos, "multiple storage classes");
	return next;
}

static struct token *thread_specifier(struct token *next, struct symbol *sym, struct decl_state *ctx)
{
	/* This GCC extension can be used alone, or with extern or static */
	if (!(ctx->storage_class & ~(MOD_STATIC|MOD_EXTERN))) {
		apply_qualifier(&next->pos, &ctx->ctype, MOD_TLS);
	} else {
		sparse_error(next->pos, "__thread cannot be used with '%s'",
			modifier_name(ctx->storage_class));
	}

	return next;
}

static struct token *attribute_force(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	ctx->forced = 1;
	return token;
}

static struct token *alignas_specifier(struct token *token, struct symbol *sym, struct decl_state *ctx)
{
	long long alignment = 0;
	bool is_pow2 = true;

	ctx->has_alignas = 1;
	if (!match_op(token, '(')) {
		sparse_error(token->pos, "expected '(' after _Alignas");
		return token;
	}
	if (lookup_type(token->next)) {
		struct symbol *sym = NULL;

		token = parse_isolated_typename(token->next, &sym);
		alignment = sym->ctype.alignment;
		is_pow2 = !(alignment & (alignment - 1));
		token = expect(token, ')', "after _Alignas(...");
	} else {
		long long val = 0;
		bool has_expr;

		token = parse_parens_const_value(token, "after _Alignas",
						 &val, &has_expr, &is_pow2);
		if (!has_expr)
			return token;
		alignment = val;
	}

	if (alignment < 0) {
		warning(token->pos, "non-positive alignment");
		return token;
	}
	if (!is_pow2) {
		warning(token->pos, "non-power-of-2 alignment");
		return token;
	}
	if (alignment > INT_MAX) {
		warning(token->pos, "requested alignment is too large");
		return token;
	}
	if (alignment > 0) {
		if ((unsigned int)alignment > ctx->explicit_alignment)
			ctx->explicit_alignment = alignment;
		if (ctx->packed)
			ctx->ctype.alignment = ctx->explicit_alignment;
		else if ((unsigned int)alignment > ctx->ctype.alignment)
			ctx->ctype.alignment = alignment;
		ctx->ctype.modifiers |= MOD_ALIGNED;
		ctx->typedef_mods &= ~MOD_ALIGNED;
	}
	return token;
}

static struct token *generic_qualifier(struct token *next, struct symbol *sym, struct decl_state *ctx)
{
	apply_qualifier(&next->pos, &ctx->ctype, sym->ctype.modifiers);
	return next;
}

static void apply_ctype(struct position pos, struct ctype *dst, struct ctype *src)
{
	unsigned long mod = src->modifiers;

	if (mod)
		apply_qualifier(&pos, dst, mod);

	/* Context */
	concat_ptr_list((struct ptr_list *)src->contexts,
	                (struct ptr_list **)&dst->contexts);

	/* Alignment */
	if (src->alignment > dst->alignment)
		dst->alignment = src->alignment;

	/* Address space */
	if (src->as)
		dst->as = src->as;
}

static void specifier_conflict(struct position pos, int what, struct ident *new)
{
	const char *old;
	if (what & (Set_S | Set_T | Set_BitInt))
		goto Catch_all;
	if (what & Set_Char)
		old = "char";
	else if (what & Set_Double)
		old = "double";
	else if (what & Set_Float)
		old = "float";
	else if (what & Set_Signed)
		old = "signed";
	else if (what & Set_Unsigned)
		old = "unsigned";
	else if (what & Set_Short)
		old = "short";
	else if (what & Set_Long)
		old = "long";
	else
		old = "long long";
	sparse_error(pos, "impossible combination of type specifiers: %s %s",
			old, show_ident(new));
	return;

Catch_all:
	sparse_error(pos, "two or more data types in declaration specifiers");
}

static struct symbol * const int_types[] =
	{&char_ctype, &short_ctype, &int_ctype, &long_ctype, &llong_ctype, &int128_ctype};
static struct symbol * const signed_types[] =
	{&schar_ctype, &sshort_ctype, &sint_ctype, &slong_ctype, &sllong_ctype,
	 &sint128_ctype};
static struct symbol * const unsigned_types[] =
	{&uchar_ctype, &ushort_ctype, &uint_ctype, &ulong_ctype, &ullong_ctype,
	 &uint128_ctype};
static struct symbol * const real_types[] =
	{&float_ctype, &double_ctype, &ldouble_ctype};
static struct symbol * const * const types[] = {
	[CInt]  = int_types + 2,
	[CSInt] = signed_types + 2,
	[CUInt] = unsigned_types + 2,
	[CReal] = real_types + 1,
};

struct symbol *ctype_integer(int size, int want_unsigned)
{
	return types[want_unsigned ? CUInt : CInt][size];
}

static struct token *handle_qualifiers(struct token *t, struct decl_state *ctx)
{
	while (token_type(t) == TOKEN_IDENT || match_c23_attribute(t)) {
		if (match_c23_attribute(t)) {
			t = c23_attribute_specifier(t, ctx);
			continue;
		}
		struct symbol *s = lookup_keyword(t->ident, NS_TYPEDEF);
		if (!s || !s->op)
			break;
		if (!(s->op->type & (KW_ATTRIBUTE | KW_QUALIFIER)))
			break;
		t = t->next;
		if (s->op->declarator)
			t = s->op->declarator(t, s, ctx);
	}
	return t;
}

static bool sym_contains_deferred_typeof(struct symbol *sym);

static bool has_direct_unprototyped_fn(struct symbol *sym, int depth)
{
	struct symbol *arg;

	while (sym && depth++ < 64) {
		switch (sym->type) {
		case SYM_NODE:
		case SYM_PTR:
		case SYM_ARRAY:
			sym = sym->ctype.base_type;
			continue;
		case SYM_TYPEOF:
		case SYM_TYPEOF_UNQUAL:
			return false;
		case SYM_FN:
			if (sym->no_proto && !sym->kr_args)
				return true;
			if (has_direct_unprototyped_fn(sym->ctype.base_type,
						       depth + 1))
				return true;
			FOR_EACH_PTR(sym->arguments, arg) {
				if (has_direct_unprototyped_fn(arg, depth + 1))
					return true;
			} END_FOR_EACH_PTR(arg);
			return false;
		default:
			return false;
		}
	}
	return false;
}

static struct token *declaration_specifiers(struct token *token, struct decl_state *ctx)
{
	int seen = 0;
	int class = CInt;
	int rank = 0;

	while (token_type(token) == TOKEN_IDENT || match_c23_attribute(token)) {
		if (match_c23_attribute(token)) {
			token = c23_attribute_specifier(token, ctx);
			continue;
		}
		struct symbol *s = lookup_symbol(token->ident,
						 NS_TYPEDEF | NS_SYMBOL);
		if (!s || !(s->namespace & NS_TYPEDEF))
			break;
		if (s->type != SYM_KEYWORD) {
			if (seen & Set_Any)
				break;
			unsigned long prev_mods = ctx->ctype.modifiers;
			seen |= Set_S | Set_T;
			if (in_preamble(s) && toplevel(s->scope)) {
				struct symbol *raw_td_base =
					sym_extra_get(s, preamble_raw_fn) ?
					sym_extra_get(s, preamble_raw_fn) : s->ctype.base_type;
				struct symbol *td_base =
					clone_preamble_typeof_type(raw_td_base);

				if (sym_extra_get(s, visible_same) && td_base &&
				    has_unprototyped_fn(td_base, 0)) {
					bool has_def_typeof =
						sym_contains_deferred_typeof(td_base);
					struct symbol *vp;

					for (vp = sym_extra_get(s, visible_same);
					     !has_def_typeof && vp;
					     vp = sym_extra_get(vp, visible_same)) {
						struct symbol *vbase =
							sym_extra_get(vp, preamble_raw_fn) ?
							sym_extra_get(vp, preamble_raw_fn) :
							vp->ctype.base_type;

						if (sym_contains_deferred_typeof(vbase))
							has_def_typeof = true;
					}
					if (first_file_stream != INT_MAX &&
					    !has_def_typeof &&
					    has_direct_unprototyped_fn(td_base, 0)) {
						struct symbol *tmp =
							alloc_symbol(token->pos,
								     s->type);

						sym_copy(tmp, s);
						tmp->pos = token->pos;
						tmp->ctype.base_type = td_base;
						tmp->examined = 0;
						examine_symbol_type(tmp);
						if (tmp->ctype.base_type)
							td_base =
								inherit_composite_prototype(
									tmp,
									tmp->ctype.base_type);
					} else {
						struct symbol *wrap =
							alloc_symbol(token->pos,
								     SYM_NODE);

						wrap->ctype = s->ctype;
						wrap->ctype.contexts = NULL;
						wrap->ctype.modifiers &=
							~(MOD_STORAGE |
							  MOD_ACCESS |
							  MOD_USERTYPE);
						wrap->ctype.base_type = td_base;
						sym_extra_set(wrap, typedef_source, s);
						td_base = wrap;
					}
				}
				ctx->ctype.base_type = td_base;
			} else {
				ctx->ctype.base_type = s->ctype.base_type;
			}
			if (sym_extra_get(s, type_accessed_syms))
				concat_symbol_list(sym_extra_get(s, type_accessed_syms),
						   &ctx->type_accessed_syms);
			if (s->ctype.base_type &&
			    sym_extra_get(s->ctype.base_type, type_accessed_syms))
				concat_symbol_list(
					sym_extra_get(s->ctype.base_type, type_accessed_syms),
					&ctx->type_accessed_syms);
			apply_ctype(token->pos, &ctx->ctype, &s->ctype);
			if (sym_extra_get(s, deferred_f_modifiers)) {
				struct symbol *wrap;

				wrap = alloc_symbol(token->pos, SYM_NODE);
				wrap->ctype.base_type = ctx->ctype.base_type;
				sym_extra_set(wrap, deferred_f_modifiers,
					      sym_extra_get(s, deferred_f_modifiers));
				ctx->ctype.base_type = wrap;
			}
			if (sym_extra_get(s, deferred_f_fallback_mods)) {
				struct symbol *sb = s->ctype.base_type;

				while (sb && sb->type == SYM_NODE)
					sb = sb->ctype.base_type;
				if (sb && sb->type == SYM_FN)
					ctx->deferred_f_fallback_mods |=
						sym_extra_get(s, deferred_f_fallback_mods);
			}
			ctx->typedef_mods |= (s->ctype.modifiers & ~prev_mods) &
					     (MOD_ALIGNED | MOD_WEAK | MOD_NONSTRING);
			inherit_array_typedef_alignment(token->pos, ctx, s);
			if (s->suppressed_type_warn && sym_extra_get(s, typeof_warn_src)) {
				struct symbol *wrap;

				wrap = alloc_symbol(token->pos, SYM_NODE);
				wrap->ctype.base_type = ctx->ctype.base_type;
				sym_extra_set(wrap, typeof_warn_src, sym_extra_get(s, typeof_warn_src));
				wrap->suppressed_type_warn = 1;
				ctx->ctype.base_type = wrap;
			}
			if (s->context_dependent)
				context_dependent_exprs++;
			ctx->td_source = s;
			ctx->td_base = ctx->ctype.base_type;
			token = token->next;
			continue;
		}
		if (s->op->type & KW_SPECIFIER) {
			if (seen & s->op->test) {
				specifier_conflict(token->pos,
						   seen & s->op->test,
						   token->ident);
				ctx->ctype.base_type = &bad_ctype;
				seen |= Set_S;
				break;
			}
			seen |= s->op->set;
			class += s->op->class;
			if (s->op->set & Set_Int128)
				rank = 3;
			else if (s->op->set & Set_Char)
				rank = -2;
			if (s->op->set & (Set_Short|Set_Float)) {
				rank = -1;
			} else if (s->op->set & Set_Long) {
				if (rank) {
					if (class == CReal) {
						specifier_conflict(token->pos,
								   Set_Vlong,
								   &double_ident);
						break;
					}
					seen |= Set_Vlong;
				}
				rank++;
			}
		}
		token = token->next;
		if (s->op->declarator)	// Note: this eats attributes
			token = s->op->declarator(token, s, ctx);
		if (s->op->type & KW_EXACT) {
			ctx->ctype.base_type = s->ctype.base_type;
			ctx->ctype.modifiers |= s->ctype.modifiers;
		}
	}

	if (ctx->has_auto) {
		if (seen & (Set_S | Set_Any)) {
			if (ctx->storage_class)
				sparse_error(token->pos,
					     "multiple storage classes");
			else
				ctx->storage_class = MOD_AUTO;
		} else {
			if (standard < STANDARD_C23 && Wpedantic)
				warning(token->pos,
					"'auto' type inference is a C23 feature");
			ctx->ctype.base_type = &autotype_ctype;
			ctx->autotype = 1;
			seen |= Set_S;
		}
	}

	if (seen & Set_BitInt) {
		int is_signed = !(seen & Set_Unsigned);
		long long width = ctx->bitint_width;
		struct position pos = ctx->bitint_pos;

		if (width <= 0) {
			sparse_error(pos, "invalid bit width %lld for _BitInt",
				     width);
			ctx->ctype.base_type = &bad_ctype;
		} else if (is_signed && width < 2) {
			sparse_error(pos,
				     "signed _BitInt width must be at least 2");
			ctx->ctype.base_type = &bad_ctype;
		} else if (!is_signed && width < 1) {
			sparse_error(
				pos,
				"unsigned _BitInt width must be at least 1");
			ctx->ctype.base_type = &bad_ctype;
		} else if (width > bits_in_longlonglong) {
			sparse_error(
				pos,
				"_BitInt width %lld exceeds __BITINT_MAXWIDTH__ (%d)",
				width, bits_in_longlonglong);
			ctx->ctype.base_type = &bad_ctype;
		} else {
			ctx->ctype.base_type =
				get_bitint_type(width, is_signed);
		}
		seen |= Set_S;
	}

	if (!(seen & Set_S)) {	/* not set explicitly? */
		struct symbol *base = &incomplete_ctype;
		if (seen & Set_Any)
			base = types[class][rank];
		ctx->ctype.base_type = base;
	}

	apply_bitwise(token->pos, ctx);
	return token;
}

static struct token *abstract_array_declarator(struct token *token, struct symbol *sym)
{
	struct expression *expr = NULL;
	int has_static = 0;

	while (token_type(token) == TOKEN_IDENT) {
		struct symbol *sym = lookup_keyword(token->ident, NS_TYPEDEF);
		if (!sym || !(sym->op->type & (KW_STATIC|KW_QUALIFIER)))
			break;
		if (has_static && (sym->op->type & KW_STATIC))
			sparse_error(token->pos, "duplicate array static declarator");
		has_static |= (sym->op->type & KW_STATIC);
		token = token->next;
	}
	if (match_op(token, '*') && match_op(token->next, ']')) {
		// FIXME: '[*]' is treated like '[]'
		token = token->next;
	} else {
		token = assignment_expression(token, &expr);
	}
	sym->array_size = expr;
	return token;
}

static struct token *parameter_type_list(struct token *, struct symbol *);
static struct token *identifier_list(struct token *, struct symbol *);
static struct token *declarator(struct token *token, struct decl_state *ctx);

static struct token *handle_asm_name(struct token *token, struct decl_state *ctx)
{
	struct expression *expr;
	struct symbol *keyword;

	if (token_type(token) != TOKEN_IDENT)
		return token;
	keyword = lookup_keyword(token->ident, NS_KEYWORD);
	if (!keyword)
		return token;
	if (!(keyword->op->type & KW_ASM))
		return token;

	token = token->next;
	token = expect(token, '(', "after asm");
	token = string_expression(token, &expr, "asm name");
	token = expect(token, ')', "after asm");
	return token;
}

///
// test if @token is '__attribute__' (or one of its variant)
static bool match_attribute(struct token *token)
{
	struct symbol *sym;

	if (token_type(token) != TOKEN_IDENT)
		return false;
	sym = lookup_keyword(token->ident, NS_TYPEDEF);
	if (!sym || !sym->op)
		return false;
	return sym->op->type & KW_ATTRIBUTE;
}

static struct token *skip_attribute(struct token *token)
{
	return skip_parens(token->next);
}

static struct token *skip_c23_attributes(struct token *token)
{
	while (match_c23_attribute(token)) {
		token = token->next->next;
		while (!eof_token(token)) {
			if (match_op(token, ']') &&
			    match_op(token->next, ']')) {
				token = token->next->next;
				break;
			}
			if (match_op(token, '(')) {
				token = skip_parens(token);
				continue;
			}
			token = token->next;
		}
	}
	return token;
}

static struct token *skip_gnu_and_c23_attributes(struct token *token)
{
	for (;;) {
		if (match_attribute(token)) {
			token = token->next;
			if (match_op(token, '('))
				token = skip_parens(token);
		} else if (match_c23_attribute(token)) {
			token = skip_c23_attributes(token);
		} else {
			break;
		}
	}
	return token;
}

static struct token *c23_attribute_specifier(struct token *token,
					     struct decl_state *ctx)
{
	if (standard < STANDARD_C23 && Wpedantic)
		warning(token->pos, "C23 attribute syntax is a C23 extension");

	token = expect(token, '[', "in attribute specifier");
	token = expect(token, '[', "in attribute specifier");

	while (!match_op(token, ']') && !eof_token(token)) {
		struct ident *prefix = NULL;
		struct ident *attr_ident = NULL;
		struct token *id_tok = NULL;

		if (match_op(token, ',')) {
			token = token->next;
			continue;
		}

		if (token_type(token) != TOKEN_IDENT) {
			sparse_error(token->pos, "expected attribute name");
			break;
		}

		id_tok = token;
		attr_ident = token->ident;
		token = token->next;

		if (match_op(token, ':') && match_op(token->next, ':')) {
			prefix = attr_ident;
			token = token->next->next;
			if (token_type(token) != TOKEN_IDENT) {
				sparse_error(
					token->pos,
					"expected attribute name after '::'");
				break;
			}
			id_tok = token;
			attr_ident = token->ident;
			token = token->next;
		}

		if (!prefix || prefix == &gnu_ident ||
		    prefix == &__gnu___ident) {
			struct symbol *attr =
				lookup_keyword(attr_ident, NS_KEYWORD);
			if (attr && attr->op && attr->op->attribute)
				token = attr->op->attribute(token, attr, ctx);
			else {
				if (Wunknown_attribute)
					warning(id_tok->pos,
						"unknown attribute '%s'",
						show_ident(attr_ident));
				token = skip_parens(token);
			}
		} else {
			/* Other vendor prefixes (e.g. clang::...): ignore */
			token = skip_parens(token);
		}

		if (match_op(token, ','))
			token = token->next;
		else if (match_op(token, ']'))
			break;
		else {
			sparse_error(token->pos,
				     "expected ']' or ',' after attribute");
			break;
		}
	}

	token = expect(token, ']', "at end of attribute specifier");
	token = expect(token, ']', "at end of attribute specifier");
	return token;
}

static struct token *skip_attributes(struct token *token)
{
	for (;;) {
		if (match_attribute(token)) {
			token = expect(token->next, '(', "after attribute");
			token = expect(token, '(', "after attribute");
			while (token_type(token) == TOKEN_IDENT) {
				token = skip_attribute(token);
				if (!match_op(token, ','))
					break;
				token = token->next;
			}
			token = expect(token, ')', "after attribute");
			token = expect(token, ')', "after attribute");
		} else if (match_c23_attribute(token)) {
			token = skip_c23_attributes(token);
		} else {
			break;
		}
	}
	return token;
}

static struct token *handle_attributes(struct token *token, struct decl_state *ctx)
{
	while (match_attribute(token) || match_c23_attribute(token)) {
		if (match_attribute(token))
			token = attribute_specifier(token->next, NULL, ctx);
		else
			token = c23_attribute_specifier(token, ctx);
	}
	return token;
}

static int is_nested(struct token *token, struct token **p,
		    int prefer_abstract)
{
	/*
	 * This can be either a parameter list or a grouping.
	 * For the direct (non-abstract) case, we know if must be
	 * a parameter list if we already saw the identifier.
	 * For the abstract case, we know if must be a parameter
	 * list if it is empty or starts with a type.
	 */
	struct token *next = token->next;

	*p = next = skip_attributes(next);

	if (token_type(next) == TOKEN_IDENT) {
		if (lookup_type(next))
			return !prefer_abstract;
		return 1;
	}

	if (match_op(next, ')') || match_op(next, SPECIAL_ELLIPSIS))
		return 0;

	return 1;
}

enum kind {
	Empty, K_R, Proto, Bad_Func,
};

static enum kind which_func(struct token *token,
			    struct ident **n,
			    int prefer_abstract)
{
	struct token *next = skip_attributes(token->next);

	if (token_type(next) == TOKEN_IDENT) {
		if (lookup_type(next) || next != token->next)
			return Proto;
		/* identifier list not in definition; complain */
		if (prefer_abstract || !n) {
			if (standard >= STANDARD_C23)
				sparse_error(token->pos,
					     "identifier list not in definition");
			else
				warning(token->pos,
					"identifier list not in definition");
		}
		return K_R;
	}

	if (token_type(next) != TOKEN_SPECIAL)
		return Bad_Func;

	if (next->special == ')') {
		if (standard >= STANDARD_C23)
			return Proto;
		/* don't complain about those */
		if (!n || match_op(next->next, ';') || match_op(next->next, ','))
			return Empty;
		if (Wstrict_prototypes)
			warning(next->pos,
				"non-ANSI function declaration of function '%s'",
				show_ident(*n));
		return Empty;
	}

	if (next->special == SPECIAL_ELLIPSIS) {
		if (standard < STANDARD_C23)
			warning(next->pos,
				"variadic functions must have one named argument");
		return Proto;
	}

	return Bad_Func;
}

static void apply_tail_ptr_f_mods(struct symbol *ptr, unsigned long f_mods)
{
	if (!f_mods)
		return;
	if (is_deferred_typeof(ptr->ctype.base_type)) {
		sym_extra_or(ptr, deferred_f_modifiers, f_mods);
		ptr->had_deferred_f = 1;
	} else {
		ptr->ctype.modifiers |= f_mods;
	}
}

static struct token *skip_nested_parens(struct token *token)
{
	int depth = 0;

	while (!eof_token(token)) {
		if (match_op(token, '('))
			depth++;
		else if (match_op(token, ')')) {
			if (--depth <= 0)
				return token->next;
		}
		token = token->next;
	}
	return token;
}

static bool ptr_targets_fn(const struct symbol *ptr,
			   const struct symbol *paren_base)
{
	struct symbol *b;

	if (!ptr || ptr->type != SYM_PTR)
		return false;
	b = ptr->ctype.base_type;
	if (!b)
		return false;
	if (b == paren_base)
		return true;
	if (b->type == SYM_NODE && !b->ident && b->ctype.base_type)
		b = b->ctype.base_type;
	return b->type == SYM_FN || is_deferred_typeof(b);
}

static struct token *declarator_rec(struct token *token, struct decl_state *ctx,
				    struct symbol *paren_base);

static struct token *direct_declarator(struct token *token, struct decl_state *ctx,
				       struct symbol *paren_base,
				       unsigned long ptr_f_mods,
				       struct symbol *tail_ptr,
				       bool tail_can_fn)
{
	struct ctype *ctype = &ctx->ctype;
	struct symbol *ctype_owner = NULL;
	struct token *next;
	struct ident **p = ctx->ident;
	unsigned int elem_td_align = ctx->typedef_alignment;
	unsigned char elem_td_locked = ctx->typedef_align_locked;
	unsigned long inner_f_mods = 0;
	bool nested_fn = false;

	if (ctx->ident && token_type(token) == TOKEN_IDENT) {
		*ctx->ident = token->ident;
		token = token->next;
		if (match_c23_attribute(token)) {
			struct decl_state attr = { };
			token = handle_attributes(token, &attr);
			ctx->ident_modifiers |= (attr.ctype.modifiers & MOD_DECLARE) |
						attr.f_modifiers;
			if (attr.cleanup)
				ctx->cleanup = attr.cleanup;
			if (attr.packed)
				ctx->packed = attr.packed;
			if (attr.mode)
				ctx->mode = attr.mode;
			if (attr.forced)
				ctx->forced = 1;
			if (attr.transparent_union)
				ctx->transparent_union = attr.transparent_union;
			if (attr.designated_init)
				ctx->designated_init = attr.designated_init;
			if (attr.explicit_alignment > ctx->explicit_alignment)
				ctx->explicit_alignment = attr.explicit_alignment;
			if (attr.has_aligned) {
				ctx->has_aligned = 1;
				ctx->typedef_mods &= ~MOD_ALIGNED;
			}
			if (attr.ctype.alignment > ctx->ctype.alignment)
				ctx->ctype.alignment = attr.ctype.alignment;
			attr.ctype.modifiers &= ~MOD_DECLARE;
			apply_ctype(token->pos, &ctx->ctype, &attr.ctype);
			if (ctx->packed)
				ctx->ctype.alignment = ctx->explicit_alignment ? : 1;
		}
		if (match_op(token, '('))
			ctx->f_modifiers |= ptr_f_mods;
		else if (tail_ptr && tail_can_fn)
			apply_tail_ptr_f_mods(tail_ptr, ptr_f_mods);
		else
			ctx->f_modifiers |= ptr_f_mods;
	} else if (match_op(token, '(') &&
	    is_nested(token, &next, ctx->prefer_abstract)) {
		struct symbol *base_type = ctype->base_type;
		struct symbol *inner_paren_base =
			match_op(skip_nested_parens(token), '(') ? base_type :
			(base_type == paren_base ? paren_base : NULL);
		struct ctype *first_fn_parent = NULL;
		struct symbol *first_fn_parent_sym = NULL;
		struct ctype *last_fn_parent = NULL;
		struct symbol *last_added = NULL;
		struct symbol *prev_owner = NULL;
		unsigned long saved_f_mods = ctx->f_modifiers;
		unsigned long saved_inner_f = ctx->inner_f_modifiers;
		unsigned long local_inner_f = 0;
		bool saw_ptr = false;

		if (token->next != next) {
			ctx->f_modifiers = 0;
			next = handle_attributes(token->next, ctx);
			local_inner_f = ctx->f_modifiers;
			ctx->f_modifiers = saved_f_mods;
		}
		ctx->inner_f_modifiers = 0;
		token = declarator_rec(next, ctx, inner_paren_base);
		local_inner_f |= ctx->inner_f_modifiers;
		ctx->inner_f_modifiers = saved_inner_f;
		token = expect(token, ')', "in nested declarator");
		while (ctype->base_type != base_type) {
			last_added = ctype->base_type;
			ctype_owner = last_added;
			if (last_added->type == SYM_FN) {
				nested_fn = true;
				if (!first_fn_parent) {
					first_fn_parent = ctype;
					first_fn_parent_sym = prev_owner;
				}
				last_fn_parent = ctype;
			}
			if (last_added->type == SYM_PTR)
				saw_ptr = true;
			prev_owner = last_added;
			ctype = &last_added->ctype;
		}
		if (match_op(token, '('))
			inner_f_mods = local_inner_f;
		else if (last_added && last_added->type == SYM_FN && last_fn_parent)
			last_fn_parent->modifiers |= local_inner_f;
		else
			ctx->inner_f_modifiers |= local_inner_f;
		if (!nested_fn && !saw_ptr)
			ctx->f_modifiers |= local_inner_f;
		if (ptr_f_mods) {
			if (tail_can_fn && base_type &&
			    base_type->type == SYM_PTR &&
			    (nested_fn || !match_op(token, '('))) {
				apply_tail_ptr_f_mods(base_type, ptr_f_mods);
				if (is_deferred_typeof(base_type->ctype.base_type)) {
					if (nested_fn && first_fn_parent) {
						if (first_fn_parent_sym)
							sym_extra_or(first_fn_parent_sym,
								     deferred_f_fallback_mods,
								     ptr_f_mods);
						else
							ctx->deferred_f_fallback_mods |=
								ptr_f_mods;
					} else {
						ctx->deferred_f_fallback_mods |=
							ptr_f_mods;
					}
				}
			} else if (nested_fn && first_fn_parent) {
				first_fn_parent->modifiers |= ptr_f_mods;
			} else if (tail_can_fn && tail_ptr &&
				 !match_op(token, '(')) {
				apply_tail_ptr_f_mods(tail_ptr, ptr_f_mods);
				if (is_deferred_typeof(tail_ptr->ctype.base_type))
					ctx->deferred_f_fallback_mods |=
						ptr_f_mods;
			} else {
				ctx->f_modifiers |= ptr_f_mods;
			}
		}
		p = NULL;
	} else {
		if (tail_can_fn && tail_ptr && !match_op(token, '('))
			apply_tail_ptr_f_mods(tail_ptr, ptr_f_mods);
		else
			ctx->f_modifiers |= ptr_f_mods;
	}

	if (match_op(token, '(')) {
		enum kind kind = which_func(token, p, ctx->prefer_abstract);
		unsigned int ret_td_align = 0;
		unsigned char ret_td_locked = 0;
		struct symbol *fn, *walk;
		if (ctype == &ctx->ctype) {
			ret_td_align = ctx->typedef_alignment;
			ret_td_locked = ctx->typedef_align_locked;
			clear_ctx_transient_alignment(ctx);
		} else if (ctype_owner) {
			ret_td_align = ctype_owner->typedef_alignment;
			ret_td_locked = ctype_owner->typedef_align_locked;
			ctype_owner->typedef_alignment = 0;
			ctype_owner->typedef_align_locked = 0;
		}
		fn = alloc_declarator_symbol(token->pos, ctype, ctype_owner,
					     SYM_FN, MOD_FUN_ATTR);
		inherit_target_typedef_alignment(fn, fn->ctype.base_type,
						 ret_td_align, ret_td_locked);
		/*
		 * Function attributes apply to the declared function. If the
		 * nested declarator declares a function, e.g. 'f' in
		 * 'void (*f(void))(void)', do not also apply these to the
		 * pointer to function that is returned by that function.
		 * Attributes placed immediately inside '(' before '*' apply
		 * to the outer function type instead.
		 */
		if (!nested_fn) {
			ctype->modifiers |= ctx->f_modifiers;
			if (ctx->deferred_f_fallback_mods && ctype_owner) {
				sym_extra_or(ctype_owner, deferred_f_fallback_mods,
					     ctx->deferred_f_fallback_mods);
				ctx->deferred_f_fallback_mods = 0;
			}
		}
		ctype->modifiers |= inner_f_mods;
		for (walk = fn->ctype.base_type; walk && walk->type == SYM_PTR; walk = walk->ctype.base_type) {
			if (walk->ctype.contexts) {
				concat_ptr_list((struct ptr_list *)walk->ctype.contexts,
						(struct ptr_list **)&ctype->contexts);
				walk->ctype.contexts = NULL;
			}
		}
		token = token->next;
		if (kind == K_R) {
			fn->no_proto = 1;
			token = identifier_list(token, fn);
		} else if (kind == Proto) {
			token = parameter_type_list(token, fn);
		} else if (kind == Empty) {
			fn->no_proto = 1;
		}
		token = expect(token, ')', "in function declarator");
		fn->endpos = token->pos;
		if (match_c23_attribute(token)) {
			struct decl_state attr = { };
			while (match_c23_attribute(token))
				token = c23_attribute_specifier(token, &attr);
			reject_bitwise_modifier(token->pos, &attr.ctype.modifiers);
			ctype->modifiers |= attr.f_modifiers;
			apply_ctype(token->pos, ctype, &attr.ctype);
		}
		return token;
	}

	bool saw_array = false;
	struct symbol *innermost_array = NULL;
	while (match_op(token, '[') && !match_c23_attribute(token)) {
		struct symbol *array;
		if (ctype_owner &&
		    (ctype_owner->type == SYM_ARRAY ||
		     ctype_owner->type == SYM_PTR)) {
			ctype_owner->typedef_alignment = 0;
			ctype_owner->typedef_align_locked = 0;
			if (ctype_owner->type == SYM_ARRAY &&
			    !ctype_owner->packed &&
			    !ctype_owner->has_aligned &&
			    !ctype_owner->has_alignas)
				ctype_owner->ctype.alignment = 0;
		}
		array = alloc_declarator_symbol(token->pos, ctype, ctype_owner,
						SYM_ARRAY, 0);
		token = abstract_array_declarator(token->next, array);
		token = expect(token, ']', "in abstract_array_declarator");
		array->endpos = token->pos;
		ctype = &array->ctype;
		ctype_owner = array;
		innermost_array = array;
		saw_array = true;
		if (match_c23_attribute(token)) {
			struct decl_state attr = { };

			while (match_c23_attribute(token))
				token = c23_attribute_specifier(token, &attr);
			if (attr.has_aligned) {
				array->has_aligned = 1;
				if (attr.explicit_alignment >
				    array->explicit_alignment)
					array->explicit_alignment =
						attr.explicit_alignment;
			}
			attr.ctype.alignment = 0;
			attr.ctype.modifiers &= ~MOD_DECLARE;
			reject_bitwise_modifier(token->pos, &attr.ctype.modifiers);
			apply_ctype(token->pos, ctype, &attr.ctype);
		}
	}
	if (saw_array) {
		if (elem_td_align) {
			innermost_array->typedef_alignment = elem_td_align;
			innermost_array->typedef_align_locked = elem_td_locked;
			if (elem_td_align > ctype->alignment)
				ctype->alignment = elem_td_align;
		}
		clear_ctx_transient_alignment(ctx);
	}
	return token;
}

static void apply_decl_alignment(struct symbol *decl, const struct decl_state *ctx,
				 bool is_member)
{
	unsigned int align;

	decl->packed = ctx->packed;
	decl->has_aligned = ctx->has_aligned;
	decl->has_alignas = ctx->has_alignas;
	decl->is_member = is_member;
	decl->explicit_alignment = ctx->explicit_alignment;
	decl->typedef_alignment = ctx->typedef_alignment;
	decl->typedef_align_locked = ctx->typedef_align_locked;
	align = node_init_alignment(decl);
	if (node_allows_reduced_align(decl))
		decl->ctype.alignment = align;
	else if (align > decl->ctype.alignment)
		decl->ctype.alignment = align;
}

static struct symbol *unwrap_anon_typedef_node(struct symbol *type)
{
	int depth = 0;

	while (type && type->type == SYM_NODE && !type->ident && depth++ < 64)
		type = type->ctype.base_type;
	return type;
}

static struct token *pointer(struct token *token, struct decl_state *ctx,
			     struct symbol *paren_base,
			     unsigned long *ptr_f_mods,
			     struct symbol **tail_ptr_out,
			     bool *tail_can_fn_out)
{
	unsigned long outer_f_mods = ctx->f_modifiers;
	unsigned long outer_deferred_fallback = ctx->deferred_f_fallback_mods;
	unsigned long tail_f_mods = 0;
	struct symbol *tail_ptr = NULL;
	bool tail_can_fn = false;

	while (match_op(token,'*')) {
		struct symbol *ptr = alloc_symbol(token->pos, SYM_PTR);
		bool can_fn;

		ptr->ctype.modifiers = ctx->ctype.modifiers;
		reject_bitwise_modifier(token->pos, &ptr->ctype.modifiers);
		ptr->ctype.base_type = ctx->ctype.base_type;
		ptr->ctype.as = ctx->ctype.as;
		ptr->ctype.contexts = ctx->ctype.contexts;
		if (ctx->ctype.base_type &&
		    unwrap_anon_typedef_node(ctx->ctype.base_type)->type != SYM_FN) {
			ptr->typedef_alignment = ctx->typedef_alignment;
			ptr->typedef_align_locked = ctx->typedef_align_locked;
		}
		can_fn = ptr_targets_fn(ptr, paren_base);
		ctx->ctype.modifiers = 0;
		ctx->ctype.base_type = ptr;
		ctx->ctype.as = NULL;
		ctx->ctype.contexts = NULL;
		ctx->ctype.alignment = 0;
		ctx->explicit_alignment = 0;
		ctx->typedef_alignment = 0;
		ctx->typedef_align_locked = 0;
		ctx->has_aligned = 0;
		ctx->has_alignas = 0;
		ctx->f_modifiers = 0;

		token = handle_qualifiers(token->next, ctx);
		reject_bitwise_modifier(token->pos, &ctx->ctype.modifiers);
		ctx->ctype.base_type->endpos = token->pos;
		if (match_op(token, '*')) {
			if (can_fn) {
				apply_tail_ptr_f_mods(ptr, ctx->f_modifiers);
				if (is_deferred_typeof(ptr->ctype.base_type))
					outer_deferred_fallback |=
						ctx->f_modifiers;
			} else {
				outer_f_mods |= ctx->f_modifiers;
			}
		} else {
			tail_f_mods = ctx->f_modifiers;
			tail_can_fn = can_fn;
		}
		tail_ptr = ptr;
	}
	ctx->f_modifiers = outer_f_mods;
	ctx->deferred_f_fallback_mods = outer_deferred_fallback;
	*ptr_f_mods = tail_f_mods;
	*tail_ptr_out = tail_ptr;
	*tail_can_fn_out = tail_can_fn;
	return token;
}

static struct token *declarator_rec(struct token *token, struct decl_state *ctx,
				    struct symbol *paren_base)
{
	unsigned long ptr_f_mods = 0;
	struct symbol *tail_ptr = NULL;
	bool tail_can_fn = false;

	token = pointer(token, ctx, paren_base, &ptr_f_mods, &tail_ptr,
			&tail_can_fn);
	return direct_declarator(token, ctx, paren_base, ptr_f_mods, tail_ptr,
				 tail_can_fn);
}

static struct token *declarator(struct token *token, struct decl_state *ctx)
{
	return declarator_rec(token, ctx, NULL);
}

static struct token *handle_bitfield(struct token *token, struct decl_state *ctx)
{
	struct ctype *ctype = &ctx->ctype;
	struct expression *expr;
	struct symbol *bitfield;
	unsigned int saved = context_dependent_exprs;
	long long width;
	bool deferred_typeof;

	apply_bitwise(token->pos, ctx);
	deferred_typeof = needs_deferred_typeof_mode(ctype->base_type);

	if (!deferred_typeof && ctype->base_type != &int_type &&
	    !is_int_type(ctype->base_type)) {
		sparse_error(token->pos, "invalid bitfield specifier for type %s.",
			show_typename(ctype->base_type));
		// Parse this to recover gracefully.
		token = conditional_expression(token->next, &expr);
		context_dependent_exprs = saved;
		return token;
	}

	bitfield = alloc_indirect_symbol(token->pos, ctype, SYM_BITFIELD);
	if (ctx->has_alignas)
		sparse_error(token->pos, "alignment specified for bitfield '%s'",
			show_ident(*ctx->ident));
	token = conditional_expression(token->next, &expr);
	width = const_nonneg_expression_value(expr);
	context_dependent_exprs = saved;
	bitfield->bit_size = width;

	if (width < 0 || width > INT_MAX || (*ctx->ident && width == 0)) {
		sparse_error(token->pos, "bitfield '%s' has invalid width (%lld)",
			show_ident(*ctx->ident), width);
		width = -1;
	} else if (*ctx->ident && !deferred_typeof) {
		struct symbol *base_type = bitfield->ctype.base_type;
		struct symbol *bitfield_type = base_type == &int_type ? bitfield : base_type;
		int is_signed = !(bitfield_type->ctype.modifiers & MOD_UNSIGNED);
		if (Wone_bit_signed_bitfield && width == 1 && is_signed) {
			// Valid values are either {-1;0} or {0}, depending on integer
			// representation.  The latter makes for very efficient code...
			sparse_error(token->pos, "dubious one-bit signed bitfield");
		}
		if (Wdefault_bitfield_sign &&
		    bitfield_type->type != SYM_ENUM &&
		    !is_bitint_type(bitfield_type) &&
		    !(bitfield_type->ctype.modifiers & MOD_EXPLICITLY_SIGNED) &&
		    is_signed) {
			// The sign of bitfields is unspecified by default.
			warning(token->pos, "dubious bitfield without explicit `signed' or `unsigned'");
		}
	}
	bitfield->bit_size = width;
	bitfield->endpos = token->pos;
	bitfield->ident = *ctx->ident;
	if (deferred_typeof && !in_preamble(bitfield)) {
		bitfield->deferred_typeof_check = 1;
		defer_check_duplicates(bitfield);
	}
	return token;
}

static void queue_deferred_typeof_checks(struct symbol *sym);

static struct symbol *clone_ptr_chain(struct symbol *decl, struct symbol *base)
{
	struct symbol *ptr = alloc_symbol(decl->pos, SYM_PTR);
	struct symbol *cur = decl->ctype.base_type;
	struct symbol **dst = &decl->ctype.base_type;

	sym_copy(ptr, base);
	ptr->examined = 0;
	ptr->examined_once = 0;
	while (cur && cur != base && cur->type == SYM_NODE) {
		struct symbol *n = alloc_symbol(decl->pos, SYM_NODE);

		sym_copy(n, cur);
		n->examined = 0;
		n->examined_once = 0;
		*dst = n;
		dst = &n->ctype.base_type;
		cur = cur->ctype.base_type;
	}
	*dst = ptr;
	return ptr;
}

static void apply_fn_ptr_modifiers(struct symbol *decl, unsigned long f_modifiers)
{
	struct symbol *base, *target;

	if (!decl)
		return;
	f_modifiers |= decl->ctype.modifiers & MOD_FUN_ATTR;
	if (!f_modifiers)
		return;
	base = decl->ctype.base_type;
	if (!base)
		return;
	if (is_deferred_typeof(base)) {
		sym_extra_or(decl, deferred_f_modifiers, f_modifiers);
		return;
	}
	while (base && base->type == SYM_NODE)
		base = base->ctype.base_type;
	if (!base || base->type != SYM_PTR || !base->ctype.base_type)
		return;
	target = unwrap_anon_typedef_node(base->ctype.base_type);
	if (target && target->type == SYM_FN) {
		struct symbol *ptr = clone_ptr_chain(decl, base);

		ptr->ctype.modifiers |= f_modifiers;
	} else if (target && is_deferred_typeof(target)) {
		struct symbol *ptr = clone_ptr_chain(decl, base);

		sym_extra_or(ptr, deferred_f_modifiers, f_modifiers);
	}
}

static struct token *declaration_list(struct token *token, struct symbol_list **list)
{
	struct decl_state ctx = {.prefer_abstract = 0};
	struct ctype saved;
	struct symbol_list *saved_type_accessed;
	unsigned long mod, saved_f_modifiers, saved_deferred_f_fallback_mods;
	struct symbol_op *saved_mode;
	unsigned int saved_explicit_alignment, saved_td_align;
	unsigned char saved_packed, saved_has_aligned, saved_has_alignas;
	unsigned char saved_td_align_locked;
	unsigned int ctx_exprs = context_dependent_exprs;
	bool spec_ctx_dep;
	struct symbol *saved_td_source, *saved_td_base;

	token = declaration_specifiers(token, &ctx);
	spec_ctx_dep = ctx_exprs != context_dependent_exprs;
	if (ctx.opaque_fixed_enum)
		sparse_error(ctx.opaque_fixed_enum_pos,
			     "'enum' underlying type may not be specified here");
	mod = decl_modifiers(&ctx);
	saved = ctx.ctype;
	saved_td_source = ctx.td_source;
	saved_td_base = ctx.td_base;
	saved_type_accessed = ctx.type_accessed_syms;
	saved_packed = ctx.packed;
	saved_has_aligned = ctx.has_aligned;
	saved_has_alignas = ctx.has_alignas;
	saved_explicit_alignment = ctx.explicit_alignment;
	saved_td_align = ctx.typedef_alignment;
	saved_td_align_locked = ctx.typedef_align_locked;
	saved_f_modifiers = ctx.f_modifiers;
	saved_deferred_f_fallback_mods = ctx.deferred_f_fallback_mods;
	saved_mode = ctx.mode;
	for (;;) {
		struct symbol *decl = alloc_symbol(token->pos, SYM_NODE);
		ctx.cleanup = NULL;
		ctx.ident_modifiers = 0;
		ctx.packed = saved_packed;
		ctx.has_aligned = saved_has_aligned;
		ctx.has_alignas = saved_has_alignas;
		ctx.explicit_alignment = saved_explicit_alignment;
		ctx.typedef_alignment = saved_td_align;
		ctx.typedef_align_locked = saved_td_align_locked;
		ctx.f_modifiers = saved_f_modifiers;
		ctx.deferred_f_fallback_mods = saved_deferred_f_fallback_mods;
		ctx.mode = saved_mode;
		ctx.type_accessed_syms = saved_type_accessed;
		ctx.ident = &decl->ident;

		ctx_exprs = context_dependent_exprs;
		token = declarator(token, &ctx);
		if (match_op(token, ':'))
			token = handle_bitfield(token, &ctx);

		token = handle_attributes(token, &ctx);
		decl->context_dependent = spec_ctx_dep ||
					  ctx_exprs != context_dependent_exprs;
		ctx.ctype.modifiers |= ctx.ident_modifiers;
		apply_modifiers(token->pos, &ctx);
		apply_bitwise(token->pos, &ctx);

		decl->ctype = ctx.ctype;
		decl->ctype.modifiers |= mod;
		attach_typedef_user(decl, ctx.td_source, ctx.td_base);
		attach_fn_typedef_deps(decl);
		if (ctx.type_accessed_syms)
			concat_symbol_list(ctx.type_accessed_syms,
					   &sym_ensure_extra(decl)->type_accessed_syms);
		if (ctx.cleanup)
			sparse_error(decl->pos, "cleanup attribute may only be applied to local variables");
		apply_decl_alignment(decl, &ctx, true);
		sym_extra_or(decl, deferred_f_fallback_mods, ctx.deferred_f_fallback_mods);
		apply_fn_ptr_modifiers(decl, ctx.f_modifiers);
		decl->endpos = token->pos;
		if (!decl->context_dependent && !in_preamble(decl))
			queue_deferred_typeof_checks(decl);
		if (ctx.has_auto) {
			sparse_error(
				decl->pos,
				"struct or union member '%s' cannot be declared auto",
				show_ident(decl->ident));
			if (ctx.autotype)
				decl->ctype.base_type = &bad_ctype;
		}
		if (ctx.is_constexpr)
			sparse_error(
				decl->pos,
				"struct or union member '%s' cannot be declared constexpr",
				show_ident(decl->ident));
		if (decl->ctype.modifiers & MOD_TLS)
			sparse_error(
				decl->pos,
				"struct or union member '%s' cannot be thread-local",
				show_ident(decl->ident));
		add_symbol(list, decl);
		if (!match_op(token, ','))
			break;
		token = token->next;
		ctx.ctype = saved;
		ctx.td_source = saved_td_source;
		ctx.td_base = saved_td_base;
	}
	free_ptr_list(&saved_type_accessed);
	return token;
}

static struct token *struct_declaration_list(struct token *token, struct symbol_list **list)
{
	while (!match_op(token, '}')) {
		if (match_ident(token, &_Static_assert_ident) ||
		    (standard >= STANDARD_C23 &&
		     match_ident(token, &static_assert_ident))) {
			token = parse_static_assert(token, NULL);
			continue;
		}
		if (!match_op(token, ';'))
			token = declaration_list(token, list);
		if (!match_op(token, ';')) {
			sparse_error(token->pos, "expected ; at end of declaration");
			break;
		}
		token = token->next;
	}
	return token;
}

static struct token *parameter_declaration(struct token *token, struct symbol *sym)
{
	sym->is_param = 1;
	struct decl_state ctx = {.prefer_abstract = 1};
	unsigned int ctx_exprs = context_dependent_exprs;

	token = declaration_specifiers(token, &ctx);
	if (ctx.opaque_fixed_enum)
		sparse_error(ctx.opaque_fixed_enum_pos,
			     "'enum' underlying type may not be specified here");
	ctx.ident = &sym->ident;
	token = declarator(token, &ctx);
	token = handle_attributes(token, &ctx);
	if (ctx_exprs != context_dependent_exprs)
		sym->context_dependent = 1;
	ctx.ctype.modifiers |= ctx.ident_modifiers;
	apply_modifiers(token->pos, &ctx);
	apply_bitwise(token->pos, &ctx);
	sym->ctype = ctx.ctype;
	sym->ctype.modifiers |= decl_modifiers(&ctx);
	attach_typedef_user(sym, ctx.td_source, ctx.td_base);
	attach_fn_typedef_deps(sym);
	if (ctx.type_accessed_syms) {
		concat_symbol_list(ctx.type_accessed_syms,
				   &sym_ensure_extra(sym)->type_accessed_syms);
		free_ptr_list(&ctx.type_accessed_syms);
	}
	apply_decl_alignment(sym, &ctx, false);
	sym_extra_or(sym, deferred_f_fallback_mods, ctx.deferred_f_fallback_mods);
	apply_fn_ptr_modifiers(sym, ctx.f_modifiers);
	sym->endpos = token->pos;
	sym->forced_arg = ctx.forced;
	if (ctx.cleanup)
		sparse_error(sym->pos, "cleanup attribute may only be applied to local variables");
	if (ctx.has_auto || ctx.autotype) {
		sparse_error(sym->pos,
			     "parameter '%s' cannot be declared %s",
			     show_ident(sym->ident),
			     ctx.has_auto ? "auto" : "__auto_type");
		if (ctx.autotype)
			sym->ctype.base_type = &bad_ctype;
	}
	if (ctx.is_constexpr)
		sparse_error(sym->pos,
			     "parameter '%s' cannot be declared constexpr",
			     show_ident(sym->ident));
	if (ctx.has_alignas)
		sparse_error(sym->pos,
			     "alignment specified for parameter '%s'",
			     show_ident(sym->ident));
	if (sym->ctype.modifiers & MOD_TLS)
		sparse_error(sym->pos,
			     "parameter '%s' cannot be thread-local",
			     show_ident(sym->ident));
	return token;
}

void check_typename_storage(struct symbol *sym)
{
	struct symbol **basep;
	unsigned long class;
	if (!sym)
		return;
	basep = typename_base_slot(sym);
	if (*basep == &autotype_ctype) {
		sparse_error(sym->pos, "'%s' in type name",
			     sym->c23_auto ? "auto" : "__auto_type");
		sym->ctype.base_type = &bad_ctype;
		return;
	}
	if (sym->has_alignas)
		sparse_error(sym->pos, "alignment specified for type name");
	if (sym->ctype.modifiers & MOD_CONSTEXPR)
		sparse_error(sym->pos, "constexpr in typename");
	class = sym->ctype.modifiers & (MOD_STORAGE | MOD_TLS);
	if (class)
		warning(sym->pos, "storage class in typename (%s%s)",
			modifier_string(class), show_typename(sym));
}

static struct token *parse_typename_td(struct token *token, struct symbol **p,
				       int *forced, struct symbol **td_source,
				       struct symbol **td_base)
{
	struct decl_state ctx = { .prefer_abstract = 1 };
	struct symbol *sym = alloc_symbol(token->pos, SYM_NODE);
	unsigned long mod;
	*p = sym;
	token = declaration_specifiers(token, &ctx);
	mod = decl_modifiers(&ctx);
	if (ctx.opaque_fixed_enum)
		sparse_error(ctx.opaque_fixed_enum_pos,
			     "'enum' underlying type may not be specified here");
	token = declarator(token, &ctx);
	token = handle_attributes(token, &ctx);
	ctx.ctype.modifiers |= ctx.ident_modifiers;
	apply_modifiers(token->pos, &ctx);
	apply_bitwise(token->pos, &ctx);
	sym->ctype = ctx.ctype;
	apply_typeof_target(sym, &ctx);
	if (ctx.type_accessed_syms) {
		concat_symbol_list(ctx.type_accessed_syms,
				   &sym_ensure_extra(sym)->type_accessed_syms);
		free_ptr_list(&ctx.type_accessed_syms);
	}
	apply_decl_alignment(sym, &ctx, false);
	if (sym->has_aligned && !sym->has_alignas) {
		sym->typedef_alignment = sym->explicit_alignment;
		sym->typedef_align_locked = 1;
	}
	sym->c23_auto = ctx.autotype && ctx.has_auto;
	sym->endpos = token->pos;
	if (ctx.storage_class == MOD_USERTYPE)
		sym->explicit_typedef = 1;
	if (ctx.is_constexpr) {
		apply_constexpr_const(sym);
		sym->ctype.modifiers |= MOD_CONSTEXPR;
	}
	sym->ctype.modifiers |= mod | decl_modifiers(&ctx);
	{
		struct symbol *ubase =
			unwrap_anon_typedef_node(sym->ctype.base_type);

		if (ubase && ubase->type == SYM_FN)
			sym->ctype.modifiers |= ctx.f_modifiers;
		else
			apply_fn_ptr_modifiers(sym, ctx.f_modifiers);
		sym_extra_or(sym, deferred_f_fallback_mods, ctx.deferred_f_fallback_mods);
	}
	attach_typedef_user(sym, ctx.td_source, ctx.td_base);
	attach_fn_typedef_deps(sym);
	if (td_source)
		*td_source = ctx.td_source;
	if (td_base)
		*td_base = ctx.td_base;
	if (forced)
		*forced = ctx.forced;
	return token;
}

struct token *typename(struct token *token, struct symbol **p, int *forced)
{
	return parse_typename_td(token, p, forced, NULL, NULL);
}

static struct token *expression_statement(struct token *token, struct expression **tree)
{
	token = parse_expression(token, tree);
	return expect(token, ';', "at end of statement");
}

static struct token *parse_asm_operands(struct token *token, struct statement *stmt,
	struct asm_operand_list **inout)
{
	/* Allow empty operands */
	if (match_op(token->next, ':') || match_op(token->next, ')'))
		return token->next;
	do {
		struct asm_operand *op = __alloc_asm_operand(0);
		if (match_op(token->next, '[') &&
		    token_type(token->next->next) == TOKEN_IDENT &&
		    match_op(token->next->next->next, ']')) {
			op->name = token->next->next->ident;
			token = token->next->next->next;
		}
		token = token->next;
		token = string_expression(token, &op->constraint, "asm constraint");
		token = parens_expression(token, &op->expr, "in asm parameter");
		add_ptr_list(inout, op);
	} while (match_op(token, ','));
	return token;
}

static struct token *parse_asm_clobbers(struct token *token, struct statement *stmt,
	struct expression_list **clobbers)
{
	struct expression *expr;

	do {
		token = primary_expression(token->next, &expr);
		if (expr)
			add_expression(clobbers, expr);
	} while (match_op(token, ','));
	return token;
}

static struct token *parse_asm_labels(struct token *token, struct statement *stmt,
		        struct symbol_list **labels)
{
	struct symbol *label;

	do {
		token = token->next; /* skip ':' and ',' */
		if (token_type(token) != TOKEN_IDENT)
			return token;
		label = label_symbol(token, 1);
		add_symbol(labels, label);
		token = token->next;
	} while (match_op(token, ','));
	return token;
}

static struct token *parse_asm_statement(struct token *token, struct statement *stmt)
{
	unsigned long mods = 0;

	token = token->next;
	stmt->type = STMT_ASM;
	while (token_type(token) == TOKEN_IDENT) {
		struct symbol *s = lookup_keyword(token->ident, NS_TYPEDEF);
		if (s && s->op->asm_modifier)
			s->op->asm_modifier(token, &mods, s->ctype.modifiers);
		else if (token->ident == &goto_ident)
			asm_modifier(token, &mods, MOD_ASM_GOTO);
		token = token->next;
	}
	token = expect(token, '(', "after asm");
	token = string_expression(token, &stmt->asm_string, "inline asm");
	if (match_op(token, ':'))
		token = parse_asm_operands(token, stmt, &stmt->asm_outputs);
	if (match_op(token, ':'))
		token = parse_asm_operands(token, stmt, &stmt->asm_inputs);
	if (match_op(token, ':'))
		token = parse_asm_clobbers(token, stmt, &stmt->asm_clobbers);
	if (match_op(token, ':') && (mods & MOD_ASM_GOTO))
		token = parse_asm_labels(token, stmt, &stmt->asm_labels);
	token = expect(token, ')', "after asm");
	return expect(token, ';', "at end of asm-statement");
}

static struct token *parse_static_assert(struct token *token, struct symbol_list **unused)
{
	struct expression *cond = NULL, *message = NULL;
	unsigned int saved = context_dependent_exprs;

	token = expect(token->next, '(', "after _Static_assert");
	token = constant_expression(token, &cond);
	if (!cond)
		sparse_error(token->pos, "Expected constant expression");
	if (match_op(token, ',')) {
		token = token->next;
		token = string_expression(token, &message, "_Static_assert()");
		if (!message)
			cond = NULL;
	}
	token = expect(token, ')', "after diagnostic message in _Static_assert");
	token = expect(token, ';', "after _Static_assert()");

	if (cond) {
		struct expression *eval_cond = cond;

		if (inline_fn_body_depth || first_file_stream == INT_MAX) {
			struct expression *probe = clone_probe_expr_readonly(cond);
			if (probe)
				eval_cond = probe;
		}
		if (!const_expression_value(eval_cond) &&
		    eval_cond->type == EXPR_VALUE) {
			const char *sep = "", *msg = "";

			if (message) {
				sep = ": ";
				msg = show_string(message->string);
			}
			sparse_error(cond->pos, "static assertion failed%s%s", sep, msg);
		}
	}

	context_dependent_exprs = saved;
	return token;
}

/* Make a statement out of an expression */
static struct statement *make_statement(struct expression *expr)
{
	struct statement *stmt;

	if (!expr)
		return NULL;
	stmt = alloc_statement(expr->pos, STMT_EXPRESSION);
	stmt->expression = expr;
	return stmt;
}

/*
 * All iterators have two symbols associated with them:
 * the "continue" and "break" symbols, which are targets
 * for continue and break statements respectively.
 *
 * They are in a special name-space, but they follow
 * all the normal visibility rules, so nested iterators
 * automatically work right.
 */
static void start_iterator(struct statement *stmt)
{
	struct symbol *cont, *brk;

	start_block_scope();
	cont = alloc_symbol(stmt->pos, SYM_NODE);
	bind_symbol(cont, &continue_ident, NS_ITERATOR);
	brk = alloc_symbol(stmt->pos, SYM_NODE);
	bind_symbol(brk, &break_ident, NS_ITERATOR);

	stmt->type = STMT_ITERATOR;
	stmt->iterator_break = brk;
	stmt->iterator_continue = cont;
	fn_local_symbol(brk);
	fn_local_symbol(cont);
}

static void end_iterator(struct statement *stmt)
{
	end_block_scope();
}

static struct statement *start_function(struct symbol *sym)
{
	struct symbol *ret;
	struct statement *stmt = alloc_statement(sym->pos, STMT_COMPOUND);

	start_function_scope();
	block_scope->fn = sym;
	ret = alloc_symbol(sym->pos, SYM_NODE);
	ret->ctype = sym->ctype.base_type->ctype;
	ret->ctype.modifiers &= ~(MOD_STORAGE | MOD_QUALIFIER | MOD_TLS | MOD_ACCESS | MOD_NOCAST | MOD_NODEREF);
	ret->ctype.modifiers |= (MOD_AUTO | MOD_REGISTER);
	bind_symbol(ret, &return_ident, NS_ITERATOR);
	stmt->ret = ret;
	fn_local_symbol(ret);

	// Currently parsed symbol for __func__/__FUNCTION__/__PRETTY_FUNCTION__
	current_fn = sym;

	return stmt;
}

static void end_function(struct symbol *sym)
{
	current_fn = NULL;
	end_function_scope();
}

/*
 * A "switch()" statement, like an iterator, has a
 * the "break" symbol associated with it. It works
 * exactly like the iterator break - it's the target
 * for any break-statements in scope, and means that
 * "break" handling doesn't even need to know whether
 * it's breaking out of an iterator or a switch.
 *
 * In addition, the "case" symbol is a marker for the
 * case/default statements to find the switch statement
 * that they are associated with.
 */
static void start_switch(struct statement *stmt)
{
	struct symbol *brk, *switch_case;

	start_block_scope();
	brk = alloc_symbol(stmt->pos, SYM_NODE);
	bind_symbol(brk, &break_ident, NS_ITERATOR);

	switch_case = alloc_symbol(stmt->pos, SYM_NODE);
	bind_symbol(switch_case, &case_ident, NS_ITERATOR);
	switch_case->stmt = stmt;
	switch_case->label_scope = label_scope;

	stmt->type = STMT_SWITCH;
	stmt->switch_break = brk;
	stmt->switch_case = switch_case;

	fn_local_symbol(brk);
	fn_local_symbol(switch_case);
}

static void end_switch(struct statement *stmt)
{
	if (!stmt->switch_case->symbol_list)
		warning(stmt->pos, "switch with no cases");
	end_block_scope();
}

static void add_case_statement(struct statement *stmt)
{
	struct symbol *target = lookup_symbol(&case_ident, NS_ITERATOR);
	struct symbol *sym;

	if (!target) {
		sparse_error(stmt->pos, "not in switch scope");
		stmt->type = STMT_NONE;
		return;
	}
	if (target->label_scope != label_scope) {
		sparse_error(stmt->pos, "switch jumps into statement expression");
		info(target->pos, "   switch starts here");
		stmt->type = STMT_NONE;
		if (current_fn)
			current_fn->bogus_linear = 1;
		return;
	}
	sym = alloc_symbol(stmt->pos, SYM_NODE);
	add_symbol(&target->symbol_list, sym);
	sym->stmt = stmt;
	stmt->case_label = sym;
	fn_local_symbol(sym);
}

static struct token *parse_return_statement(struct token *token, struct statement *stmt)
{
	struct symbol *target = lookup_symbol(&return_ident, NS_ITERATOR);

	if (!target)
		error_die(token->pos, "internal error: return without a function target");
	stmt->type = STMT_RETURN;
	stmt->ret_target = target;
	return expression_statement(token->next, &stmt->ret_value);
}

static void validate_for_loop_decl(struct symbol *sym)
{
	unsigned long storage = sym->ctype.modifiers & MOD_STORAGE;

	/*
	 * A function declaration through typeof(), e.g. 'typeof(f) g;', only
	 * gets MOD_EXTERN once its type has been examined. Hence also check
	 * the declared type, and record deferred typeof() declarations to
	 * re-check after examine_node_type() runs.
	 */
	if ((storage & ~(MOD_AUTO | MOD_REGISTER)) ||
	    is_function_type_decl(sym)) {
		const char *name = show_ident(sym->ident);
		sparse_error(sym->pos, "non-local var '%s' in for-loop initializer", name);
		sym->ctype.modifiers &= ~MOD_STORAGE;
	} else if (is_deferred_typeof(sym->ctype.base_type)) {
		sym->for_loop_decl = 1;
	}
}

static struct token *parse_for_statement(struct token *token, struct statement *stmt)
{
	struct symbol_list *syms;
	struct expression *e1, *e2, *e3;
	struct statement *iterator;

	start_iterator(stmt);
	token = expect(token->next, '(', "after 'for'");

	syms = NULL;
	e1 = NULL;
	/* C99 variable declaration? */
	struct token *next = skip_gnu_and_c23_attributes(token);
	if (lookup_type(next)) {
		token = external_declaration(token, &syms, validate_for_loop_decl);
	} else {
		token = parse_expression(token, &e1);
		token = expect(token, ';', "in 'for'");
	}
	token = parse_expression(token, &e2);
	token = expect(token, ';', "in 'for'");
	token = parse_expression(token, &e3);
	token = expect(token, ')', "in 'for'");
	token = statement(token, &iterator);

	stmt->iterator_syms = syms;
	stmt->iterator_pre_statement = make_statement(e1);
	stmt->iterator_pre_condition = e2;
	stmt->iterator_post_statement = make_statement(e3);
	stmt->iterator_post_condition = NULL;
	stmt->iterator_statement = iterator;
	end_iterator(stmt);

	return token;
}

static struct token *parse_while_statement(struct token *token, struct statement *stmt)
{
	struct expression *expr;
	struct statement *iterator;

	start_iterator(stmt);
	token = parens_expression(token->next, &expr, "after 'while'");
	token = statement(token, &iterator);

	stmt->iterator_pre_condition = expr;
	stmt->iterator_post_condition = NULL;
	stmt->iterator_statement = iterator;
	end_iterator(stmt);

	return token;
}

static struct token *parse_do_statement(struct token *token, struct statement *stmt)
{
	struct expression *expr;
	struct statement *iterator;

	start_iterator(stmt);
	token = statement(token->next, &iterator);
	if (token_type(token) == TOKEN_IDENT && token->ident == &while_ident)
		token = token->next;
	else
		sparse_error(token->pos, "expected 'while' after 'do'");
	token = parens_expression(token, &expr, "after 'do-while'");

	stmt->iterator_post_condition = expr;
	stmt->iterator_statement = iterator;
	end_iterator(stmt);

	if (iterator && iterator->type != STMT_COMPOUND && Wdo_while)
		warning(iterator->pos, "do-while statement is not a compound statement");

	return expect(token, ';', "after statement");
}

static struct token *parse_if_statement(struct token *token, struct statement *stmt)
{
	stmt->type = STMT_IF;
	token = parens_expression(token->next, &stmt->if_conditional, "after if");
	token = statement(token, &stmt->if_true);
	if (token_type(token) != TOKEN_IDENT)
		return token;
	if (token->ident != &else_ident)
		return token;
	return statement(token->next, &stmt->if_false);
}

static struct token *parse_loop_iterator(struct token *token, struct statement *stmt)
{
	struct symbol *target = lookup_symbol(token->ident, NS_ITERATOR);
	stmt->type = STMT_GOTO;
	stmt->goto_label = target;
	if (!target)
		sparse_error(stmt->pos, "break/continue not in iterator scope");
	return expect(token->next, ';', "at end of statement");
}

static struct token *parse_switch_statement(struct token *token, struct statement *stmt)
{
	stmt->type = STMT_SWITCH;
	start_switch(stmt);
	token = parens_expression(token->next, &stmt->switch_expression, "after 'switch'");
	token = statement(token, &stmt->switch_statement);
	end_switch(stmt);
	return token;
}

static void warn_label_usage(struct position def, struct position use, struct ident *ident)
{
	const char *id = show_ident(ident);
	sparse_error(use, "label '%s' used outside statement expression", id);
	info(def, "   label '%s' defined here", id);
	if (current_fn)
		current_fn->bogus_linear = 1;
}

void check_label_usage(struct symbol *label, struct position use_pos)
{
	struct statement *def = label->stmt;

	if (def) {
		if (!is_in_scope(def->label_scope, label_scope))
			warn_label_usage(def->pos, use_pos, label->ident);
	} else if (!label->label_scope) {
		label->label_scope = label_scope;
		label->label_pos = use_pos;
	}
}

static struct token *parse_goto_statement(struct token *token, struct statement *stmt)
{
	stmt->type = STMT_GOTO;
	token = token->next;
	if (match_op(token, '*')) {
		token = parse_expression(token->next, &stmt->goto_expression);
		add_statement(&function_computed_goto_list, stmt);
	} else if (token_type(token) == TOKEN_IDENT) {
		struct symbol *label = label_symbol(token, 1);
		stmt->goto_label = label;
		check_label_usage(label, stmt->pos);
		token = token->next;
	} else {
		sparse_error(token->pos, "Expected identifier or goto expression");
	}
	return expect(token, ';', "at end of statement");
}

static struct token *parse_context_statement(struct token *token, struct statement *stmt)
{
	stmt->type = STMT_CONTEXT;
	token = token->next;
	token = expect(token, '(', "after __context__ statement");
	token = assignment_expression(token, &stmt->expression);
	if (!stmt->expression)
		unexpected(token, "expression expected after '('");
	if (match_op(token, ',')) {
		token = token->next;
		stmt->context = stmt->expression;
		token = assignment_expression(token, &stmt->expression);
		if (!stmt->expression)
			unexpected(token, "expression expected after ','");
	}
	token = expect(token, ')', "at end of __context__ statement");
	return expect(token, ';', "at end of statement");
}

static struct token *parse_range_statement(struct token *token, struct statement *stmt)
{
	stmt->type = STMT_RANGE;
	token = token->next;
	token = expect(token, '(', "after __range__ statement");
	token = assignment_expression(token, &stmt->range_expression);
	token = expect(token, ',', "after range expression");
	token = assignment_expression(token, &stmt->range_low);
	token = expect(token, ',', "after low range");
	token = assignment_expression(token, &stmt->range_high);
	token = expect(token, ')', "after range statement");
	return expect(token, ';', "after range statement");
}

static struct token *handle_label_attributes(struct token *token,
					     struct symbol *label)
{
	struct decl_state ctx = { };

	/*
	 * Standard C23 [[...]] attributes after a label belong to the
	 * following declaration or statement, not the label itself.
	 */
	while (match_attribute(token))
		token = attribute_specifier(token->next, NULL, &ctx);
	label->label_modifiers |= ctx.ctype.modifiers;
	return token;
}

static bool is_label_token(struct token *token)
{
	struct token *p = skip_c23_attributes(token);
	struct symbol *s;

	if (token_type(p) != TOKEN_IDENT)
		return false;
	if (p->ident == &case_ident || p->ident == &default_ident)
		return true;
	s = lookup_keyword(p->ident, NS_KEYWORD);
	if (s && s->op->statement)
		return false;
	if (p->ident->reserved)
		return false;
	return match_op(p->next, ':');
}

static struct token *parse_one_label(struct token *token,
				     struct statement **stmtp,
				     bool *is_case)
{
	struct token *label = skip_c23_attributes(token);
	struct decl_state attr_state = { };
	struct statement *stmt;

	*stmtp = NULL;
	*is_case = false;
	while (match_c23_attribute(token))
		token = c23_attribute_specifier(token, &attr_state);
	if (token != label)
		token = label;
	if (token_type(token) != TOKEN_IDENT)
		return token;

	if (token->ident == &case_ident) {
		stmt = alloc_statement(token->pos, STMT_CASE);
		token = parse_expression(token->next, &stmt->case_expression);
		if (match_op(token, SPECIAL_ELLIPSIS))
			token = parse_expression(token->next, &stmt->case_to);
		token = expect(token, ':', "after default/case");
		add_case_statement(stmt);
		if (stmt->type == STMT_NONE) {
			*stmtp = NULL;
			*is_case = false;
			return token;
		}
		*stmtp = stmt;
		*is_case = true;
		return token;
	}
	if (token->ident == &default_ident) {
		stmt = alloc_statement(token->pos, STMT_CASE);
		token = expect(token->next, ':', "after default/case");
		add_case_statement(stmt);
		if (stmt->type == STMT_NONE) {
			*stmtp = NULL;
			*is_case = false;
			return token;
		}
		*stmtp = stmt;
		*is_case = true;
		return token;
	}

	{
		struct position pos = token->pos;
		struct symbol *s = label_symbol(token, 0);
		s->label_modifiers |= attr_state.ctype.modifiers;
		token = handle_label_attributes(token->next->next, s);
		if (s->stmt) {
			sparse_error(pos, "label '%s' redefined",
				     show_ident(s->ident));
			return token;
		}
		stmt = alloc_statement(pos, STMT_LABEL);
		stmt->label_identifier = s;
		stmt->label_scope = label_scope;
		if (s->label_scope) {
			if (!is_in_scope(label_scope, s->label_scope))
				warn_label_usage(stmt->pos, s->label_pos,
						 s->ident);
		}
		s->stmt = stmt;
		*stmtp = stmt;
		return token;
	}
}

static struct token *statement(struct token *token, struct statement **tree)
{
	struct statement *stmt;

	if (is_label_token(token)) {
		struct statement *lbl = NULL;
		bool is_case = false;

		token = parse_one_label(token, &lbl, &is_case);
		if (!lbl)
			return statement(token, tree);
		*tree = lbl;
		tree = is_case ? &lbl->case_statement : &lbl->label_statement;
		if (match_op(token, '}')) {
			sparse_error(token->pos,
				     is_case ? "statement expected after case label" :
					       "statement expected after label");
			*tree = alloc_statement(token->pos, STMT_NONE);
			return token;
		}
		return statement(token, tree);
	}

	if (match_attribute(token) || match_c23_attribute(token)) {
		struct token *next = skip_gnu_and_c23_attributes(token);
		if (lookup_type(next)) {
			struct statement *saved_decl_stmt = current_decl_stmt;

			sparse_error(token->pos, "declaration is not a statement");
			stmt = alloc_statement(token->pos, STMT_DECLARATION);
			*tree = stmt;
			start_block_scope();
			current_decl_stmt = stmt;
			token = external_declaration(token, &stmt->declaration, NULL);
			current_decl_stmt = saved_decl_stmt;
			end_block_scope();
			return token;
		}
		struct decl_state attr_state = {};
		token = handle_attributes(token, &attr_state);
		if (match_op(token, ';')) {
			stmt = alloc_statement(token->pos, STMT_NONE);
			*tree = stmt;
			return token->next;
		}
		return statement(token, tree);
	}
	stmt = alloc_statement(token->pos, STMT_NONE);
	*tree = stmt;
	if (token_type(token) == TOKEN_IDENT) {
		struct symbol *s = lookup_keyword(token->ident, NS_KEYWORD);
		if (s && s->op->statement)
			return s->op->statement(token, stmt);
	}

	if (match_op(token, '{')) {
		token = compound_statement(token->next, stmt);
		return expect(token, '}', "at end of compound statement");
	}

	if (match_ident(token, &_Static_assert_ident) ||
	    (standard >= STANDARD_C23 &&
	     match_ident(token, &static_assert_ident))) {
		sparse_error(token->pos, "declaration is not a statement");
		stmt->type = STMT_NONE;
		return parse_static_assert(token, NULL);
	}

	if (lookup_type(token)) {
		struct statement *saved_decl_stmt = current_decl_stmt;

		sparse_error(token->pos, "declaration is not a statement");
		stmt->type = STMT_DECLARATION;
		start_block_scope();
		current_decl_stmt = stmt;
		token = external_declaration(token, &stmt->declaration, NULL);
		current_decl_stmt = saved_decl_stmt;
		end_block_scope();
		return token;
	}

	stmt->type = STMT_EXPRESSION;
	return expression_statement(token, &stmt->expression);
}

/* gcc extension - __label__ ident-list; in the beginning of compound stmt */
static struct token *label_statement(struct token *token)
{
	while (token_type(token) == TOKEN_IDENT) {
		struct symbol *sym = alloc_symbol(token->pos, SYM_LABEL);
		/* it's block-scope, but we want label namespace */
		bind_symbol_with_scope(sym, token->ident, NS_LABEL, block_scope);
		fn_local_symbol(sym);
		token = token->next;
		if (!match_op(token, ','))
			break;
		token = token->next;
	}
	return expect(token, ';', "at end of label declaration");
}

static struct token * statement_list(struct token *token, struct statement_list **list)
{
	int seen_statement = 0;
	while (token_type(token) == TOKEN_IDENT &&
	       token->ident == &__label___ident)
		token = label_statement(token->next);
	for (;;) {
		struct statement * stmt;
		struct statement *label_head = NULL;
		struct statement **label_tail = &label_head;
		bool last_is_case = false;
		struct token *next;

		while (is_label_token(token)) {
			struct statement *lbl = NULL;
			bool is_case = false;

			token = parse_one_label(token, &lbl, &is_case);
			if (!lbl)
				continue;
			*label_tail = lbl;
			label_tail = is_case ? &lbl->case_statement :
					       &lbl->label_statement;
			last_is_case = is_case;
		}
		if (label_head) {
			if (eof_token(token) || match_op(token, '}')) {
				if (standard < STANDARD_C23)
					warning(token->pos,
						last_is_case ? "statement expected after case label" :
							       "statement expected after label");
				*label_tail = alloc_statement(token->pos, STMT_NONE);
				add_statement(list, label_head);
				break;
			}
			next = skip_gnu_and_c23_attributes(token);
			if (match_ident(token, &_Static_assert_ident) ||
			    (standard >= STANDARD_C23 &&
			     match_ident(token, &static_assert_ident)) ||
			    lookup_type(next)) {
				if (standard < STANDARD_C23 && Wpedantic)
					warning(token->pos,
						"a label can only be part of a statement and a declaration is not a statement");
				*label_tail = alloc_statement(token->pos, STMT_NONE);
				add_statement(list, label_head);
			} else {
				seen_statement = Wdeclarationafterstatement;
				token = statement(token, label_tail);
				add_statement(list, label_head);
				continue;
			}
		}

		if (eof_token(token))
			break;
		if (match_op(token, '}'))
			break;
		if (match_ident(token, &_Static_assert_ident) ||
		    (standard >= STANDARD_C23 &&
		     match_ident(token, &static_assert_ident))) {
			token = parse_static_assert(token, NULL);
			continue;
		}
		next = skip_gnu_and_c23_attributes(token);
		if (lookup_type(next)) {
			struct statement *saved_decl_stmt = current_decl_stmt;

			if (seen_statement) {
				warning(token->pos, "mixing declarations and code");
				seen_statement = 0;
			}
			stmt = alloc_statement(token->pos, STMT_DECLARATION);
			current_decl_stmt = stmt;
			token = external_declaration(token, &stmt->declaration, NULL);
			current_decl_stmt = saved_decl_stmt;
		} else {
			seen_statement = Wdeclarationafterstatement;
			token = statement(token, &stmt);
		}
		add_statement(list, stmt);
	}
	return token;
}

static struct token *identifier_list(struct token *token, struct symbol *fn)
{
	struct symbol_list **list = &fn->arguments;
	fn->kr_args = 1;
	for (;;) {
		struct symbol *sym = alloc_symbol(token->pos, SYM_NODE);
		sym->ident = token->ident;
		token = token->next;
		sym->endpos = token->pos;
		sym->ctype.base_type = &incomplete_ctype;
		add_symbol(list, sym);
		if (!match_op(token, ',') ||
		    token_type(token->next) != TOKEN_IDENT ||
		    lookup_type(token->next))
			break;
		token = token->next;
	}
	return token;
}

static struct token *parameter_type_list(struct token *token, struct symbol *fn)
{
	struct symbol_list **list = &fn->arguments;
	struct symbol *arg;

	if (match_op(token, ')'))
		return token;

	/*
	 * The scope of a parameter starts after its declarator and ends at
	 * the end of the function declarator (C11 6.2.1p4 and p7). Hence, a
	 * parameter can be referred to in the declaration of the parameters
	 * that follow it, e.g. 'void f(int n, char buf[n]);'.
	 */
	start_prototype_scope();
	for (;;) {
		struct symbol *sym;

		if (match_op(token, SPECIAL_ELLIPSIS)) {
			fn->variadic = 1;
			token = token->next;
			break;
		}

		sym = alloc_symbol(token->pos, SYM_NODE);
		token = parameter_declaration(token, sym);
		if (sym->ctype.base_type == &void_ctype) {
			/* Special case: sole unnamed unqualified (void) */
			if (!*list && !sym->ident && match_op(token, ')') &&
			    !(sym->ctype.modifiers & (MOD_QUALIFIER | MOD_STORAGE | MOD_ATOMIC)))
				break;
			sparse_error(sym->pos, "'void' must be the only parameter");
			sym->ctype.base_type = &bad_ctype;
		}
		add_symbol(list, sym);
		if (sym->ident && !sym->ident->reserved)
			bind_symbol_with_scope(sym, sym->ident, NS_SYMBOL,
					       prototype_scope);
		if (!match_op(token, ','))
			break;
		token = token->next;
	}
	{
		struct symbol *s;

		FOR_EACH_PTR(prototype_scope->symbols, s) {
			if (s->namespace == NS_STRUCT || s->enum_member)
				add_symbol(&sym_ensure_extra(fn)->proto_syms, s);
		} END_FOR_EACH_PTR(s);
	}
	end_prototype_scope();
	/* The parameters and prototype tags of a function definition are bound again. */
	FOR_EACH_PTR(*list, arg) {
		arg->bound = 0;
	} END_FOR_EACH_PTR(arg);
	FOR_EACH_PTR(sym_extra_get(fn, proto_syms), arg) {
		arg->bound = 0;
	} END_FOR_EACH_PTR(arg);
	return token;
}

struct token *compound_statement(struct token *token, struct statement *stmt)
{
	struct statement *saved_decl_stmt = current_decl_stmt;

	stmt->type = STMT_COMPOUND;
	current_decl_stmt = NULL;
	start_block_scope();
	token = statement_list(token, &stmt->stmts);
	end_block_scope();
	current_decl_stmt = saved_decl_stmt;
	return token;
}

static struct expression *identifier_expression(struct token *token)
{
	struct expression *expr = alloc_expression(token->pos, EXPR_IDENTIFIER);
	expr->expr_ident = token->ident;
	return expr;
}

static struct expression *index_expression(struct expression *from, struct expression *to)
{
	struct expression *efrom, *eto;
	long long idx_from, idx_to;
	struct expression *expr = alloc_expression(from->pos, EXPR_INDEX);

	idx_from = const_nonneg_expression_value_eval(from, &efrom);
	idx_to = idx_from;
	if (to) {
		idx_to = const_nonneg_expression_value_eval(to, &eto);
		if (expr_value_lt(eto, efrom, idx_to, idx_from) || idx_from < 0)
			warning(from->pos, "nonsense array initializer index range");
	}
	if (idx_from < 0 || idx_to < 0)
		expr->idx_neg = 1;
	if (idx_from > INT_MAX || idx_to > INT_MAX)
		expr->idx_huge = 1;
	expr->idx_from = idx_from;
	expr->idx_to = idx_to;
	return expr;
}

static struct token *single_initializer(struct expression **ep, struct token *token)
{
	int expect_equal = 0;
	struct token *next = token->next;
	struct expression **tail = ep;
	int nested;

	*ep = NULL; 

	if ((token_type(token) == TOKEN_IDENT) && match_op(next, ':')) {
		struct expression *expr = identifier_expression(token);
		if (Wold_initializer)
			warning(token->pos, "obsolete struct initializer, use C99 syntax");
		token = initializer(&expr->ident_expression, next->next);
		if (expr->ident_expression)
			*ep = expr;
		return token;
	}

	for (tail = ep, nested = 0; ; nested++, next = token->next) {
		if (match_op(token, '.') && (token_type(next) == TOKEN_IDENT)) {
			struct expression *expr = identifier_expression(next);
			*tail = expr;
			tail = &expr->ident_expression;
			expect_equal = 1;
			token = next->next;
		} else if (match_op(token, '[')) {
			struct expression *from = NULL, *to = NULL, *expr = NULL;
			unsigned int saved = context_dependent_exprs;

			token = constant_expression(token->next, &from);
			if (from) {
				if (match_op(token, SPECIAL_ELLIPSIS))
					token = constant_expression(token->next, &to);
				expr = index_expression(from, to);
			}
			context_dependent_exprs = saved;
			if (!from) {
				sparse_error(token->pos, "Expected constant expression");
				break;
			}
			*tail = expr;
			tail = &expr->idx_expression;
			token = expect(token, ']', "at end of initializer index");
			if (nested)
				expect_equal = 1;
		} else {
			break;
		}
	}
	if (nested && !expect_equal) {
		if (!match_op(token, '='))
			warning(token->pos, "obsolete array initializer, use C99 syntax");
		else
			expect_equal = 1;
	}
	if (expect_equal)
		token = expect(token, '=', "at end of initializer index");

	token = initializer(tail, token);
	if (!*tail)
		*ep = NULL;
	return token;
}

static struct token *initializer_list(struct expression_list **list, struct token *token)
{
	struct expression *expr;

	for (;;) {
		token = single_initializer(&expr, token);
		if (!expr)
			break;
		add_expression(list, expr);
		if (!match_op(token, ','))
			break;
		token = token->next;
	}
	return token;
}

struct token *initializer(struct expression **tree, struct token *token)
{
	if (match_op(token, '{')) {
		struct expression *expr = alloc_expression(token->pos, EXPR_INITIALIZER);
		*tree = expr;
		if (!Wuniversal_initializer) {
			struct token *next = token->next;
			// '{ 0 }' is equivalent to '{ }' except for some
			// warnings, like using 0 to initialize a null-pointer.
			if (match_token_zero(next)) {
				if (match_op(next->next, '}'))
					expr->zero_init = 1;
			}
		}

		token = initializer_list(&expr->expr_list, token->next);
		if (ptr_list_empty((struct ptr_list *)expr->expr_list)) {
			if (standard < STANDARD_C23 && Wpedantic)
				warning(expr->pos,
					"ISO C forbids empty initializer braces before C23");
		}
		return expect(token, '}', "at end of initializer");
	}
	return assignment_expression(token, tree);
}

static void declare_argument(struct symbol *sym, struct symbol *fn)
{
	sym->is_param = 1;
	if (sym->ctype.base_type == &incomplete_ctype) {
		sym->ctype.base_type = &int_ctype;

		if (Wimplicit_int) {
			if (sym->ident)
				sparse_error(sym->pos, "missing type declaration for parameter '%s'",
					show_ident(sym->ident));
			else
				sparse_error(sym->pos, "missing type declaration for parameter");
		}
	}
	if (!sym->ident) {
		bool deferred_void = !fn->variadic &&
			symbol_list_size(fn->arguments) == 1 &&
			is_deferred_typeof(sym->ctype.base_type) &&
			!(sym->ctype.modifiers &
			  (MOD_QUALIFIER | MOD_STORAGE | MOD_ATOMIC));

		if (standard < STANDARD_C23 &&
		    sym->ctype.base_type != &bad_ctype && !deferred_void)
			sparse_error(sym->pos,
				     "omitting parameter name in function definition is a C23 feature");
		return;
	}
	bind_symbol(sym, sym->ident, NS_SYMBOL);
}

static bool allow_cross_tu_inline_redef(struct symbol *prev_def,
					struct symbol *decl)
{
	if (!in_earlier_translation_unit(prev_def))
		return false;
	if ((prev_def->ctype.modifiers & MOD_STATIC) &&
	    (decl->ctype.modifiers & MOD_STATIC))
		return true;
	return is_inline_only_def(prev_def) || is_inline_only_def(decl);
}

static bool preserve_earlier_tu_non_inline_def(struct symbol *prev,
					       struct symbol *decl)
{
	return in_preamble(prev) && prev->definition &&
	       in_earlier_translation_unit(prev->definition) &&
	       !is_inline_only_def(prev->definition) &&
	       is_inline_only_def(decl);
}

static bool is_extern_def_trigger(const struct symbol *sym)
{
	return (sym->ctype.modifiers & MOD_TOPLEVEL) &&
	       !(sym->ctype.modifiers & MOD_STATIC) &&
	       (!(sym->ctype.modifiers & MOD_INLINE) || sym->explicit_extern);
}

static bool promotes_inline_extern_def(const struct symbol *def,
				       const struct symbol *decl)
{
	if (is_gnu_inline_extern_def(decl))
		return true;
	return !def->explicit_extern && is_extern_def_trigger(decl);
}

static void check_earlier_tu_extern_def_conflict(struct symbol *report_sym,
						 struct symbol *def,
						 struct symbol *exclude_def)
{
	struct symbol *p;

	if (!report_sym->ident)
		return;
	for (p = report_sym->ident->symbols; p; p = p->next_id) {
		if (p->namespace != NS_SYMBOL || p->scope != global_scope ||
		    !in_earlier_translation_unit(p))
			continue;
		if (p->extern_def) {
			warning(report_sym->pos,
				"multiple definitions for function '%s'",
				show_ident(report_sym->ident));
			info(p->pos, " the previous one is here");
			return;
		}
		if (p->definition && p->definition != exclude_def &&
		    !allow_cross_tu_inline_redef(p->definition, def)) {
			warning(report_sym->pos,
				"multiple definitions for function '%s'",
				show_ident(report_sym->ident));
			info(p->definition->pos, " the previous one is here");
			return;
		}
	}
}

void check_inline_extern_def_promotion(struct symbol *decl)
{
	struct symbol *def = decl->definition;
	struct symbol *p;

	if (!def || !is_extern_inline(def) ||
	    !promotes_inline_extern_def(def, decl) ||
	    in_earlier_translation_unit(def) || def->extern_def ||
	    decl->extern_def)
		return;

	if (!in_preamble(def) || in_preamble(decl)) {
		def->extern_def = 1;
		if (!in_preamble(decl) && decl->scope == file_scope)
			rebind_scope(decl, global_scope);
		check_earlier_tu_extern_def_conflict(def, def, def);
		queue_promoted_inline_def(def);
		if (def->evaluated && def->explicit_extern &&
		    (def->ctype.modifiers & (MOD_GNU_INLINE | MOD_INLINE)) ==
		    (MOD_GNU_INLINE | MOD_INLINE))
			check_duplicates(def);
	} else {
		bool already_extern = false;

		for (p = decl->same_symbol; p; p = p->same_symbol) {
			if (!in_earlier_translation_unit(p) &&
			    !in_preamble(p) && p->extern_def) {
				already_extern = true;
				break;
			}
		}
		if (!already_extern) {
			decl->extern_def = 1;
			if (decl->scope == file_scope)
				rebind_scope(decl, global_scope);
			check_earlier_tu_extern_def_conflict(decl, decl, def);
			queue_promoted_inline_def(def);
		}
	}
}

static struct token *parse_function_body(struct token *token, struct symbol *decl,
	struct symbol_list **list)
{
	struct symbol_list **old_symbol_list;
	struct symbol_list *old_computed_target_list;
	struct statement_list *old_computed_goto_list;
	struct symbol *old_fn;
	struct scope *old_fn_scope;
	struct symbol *base_type = decl->ctype.base_type;
	struct statement *stmt, **p;
	struct symbol *prev;
	struct symbol *arg;

	old_symbol_list = function_symbol_list;
	old_computed_target_list = function_computed_target_list;
	old_computed_goto_list = function_computed_goto_list;
	old_fn = current_fn;
	old_fn_scope = function_scope;
	if (decl->ctype.modifiers & MOD_INLINE) {
		function_symbol_list = &decl->inline_symbol_list;
		p = &base_type->inline_stmt;
	} else {
		function_symbol_list = &decl->symbol_list;
		p = &base_type->stmt;
	}
	function_computed_target_list = NULL;
	function_computed_goto_list = NULL;

	if (decl->ctype.modifiers & MOD_TOPLEVEL) {
		if ((decl->ctype.modifiers & (MOD_EXTERN | MOD_INLINE | MOD_STATIC)) ==
		    MOD_EXTERN) {
			if (Wexternal_function_has_definition)
				warning(decl->pos, "function '%s' with external linkage has definition", show_ident(decl->ident));
		}
		if (!(decl->ctype.modifiers & MOD_STATIC)) {
			decl->ctype.modifiers |= MOD_EXTERN;
			if (!in_preamble(decl) && is_extern_inline(decl) &&
			    !is_gnu_inline_extern_def(decl))
				rebind_scope(decl, file_scope);
		}
	} else {
		if (decl->ctype.modifiers & MOD_STATIC) {
			sparse_error(decl->pos, "invalid storage class for function '%s'",
				     show_ident(decl->ident));
			decl->ctype.modifiers &= ~MOD_STATIC;
		}
		if (decl->ctype.modifiers & MOD_EXTERN) {
			sparse_error(decl->pos, "nested function '%s' declared 'extern'",
				     show_ident(decl->ident));
			decl->ctype.modifiers &= ~MOD_EXTERN;
		}
	}

	check_declaration(decl);

	stmt = start_function(decl);
	*p = stmt;
	base_type->defined_gen = tag_def_gen;

	FOR_EACH_PTR (base_type->arguments, arg) {
		declare_argument(arg, base_type);
	} END_FOR_EACH_PTR(arg);
	FOR_EACH_PTR (sym_extra_get(base_type, proto_syms), arg) {
		if (!arg->bound)
			bind_symbol(arg, arg->ident, arg->namespace);
	} END_FOR_EACH_PTR(arg);

	if (decl->ctype.modifiers & MOD_INLINE)
		inline_fn_body_depth++;
	token = statement_list(token->next, &stmt->stmts);
	if (decl->ctype.modifiers & MOD_INLINE)
		inline_fn_body_depth--;
	end_function(decl);
	current_fn = old_fn;
	function_scope = old_fn_scope;

	if (!(decl->ctype.modifiers & MOD_INLINE))
		add_symbol(list, decl);
	decl->definition = decl;
	set_block_extern_definition(decl);
	if (is_gnu_inline_extern_def(decl)) {
		decl->extern_def = 1;
	} else if (is_extern_inline(decl)) {
		for (prev = decl->same_symbol; prev; prev = prev->same_symbol) {
			if (!in_earlier_translation_unit(prev) &&
			    promotes_inline_extern_def(decl, prev)) {
				decl->extern_def = 1;
				break;
			}
		}
		if (!decl->extern_def) {
			for (prev = decl->same_symbol; prev;
			     prev = prev->same_symbol) {
				if (!in_earlier_translation_unit(prev) &&
				    is_deferred_typeof(prev->ctype.base_type)) {
					defer_check_duplicates(decl);
					break;
				}
			}
		}
	}
	prev = decl->same_symbol;
	if (prev && prev->definition &&
	    !allow_cross_tu_inline_redef(prev->definition, decl)) {
		warning(decl->pos, "multiple definitions for function '%s'",
			show_ident(decl->ident));
		info(prev->definition->pos, " the previous one is here");
	} else {
		if (decl->extern_def) {
			check_earlier_tu_extern_def_conflict(decl, decl, decl);
			queue_promoted_inline_def(decl);
		}
		while (prev) {
			if ((decl->ctype.modifiers & MOD_TOPLEVEL) &&
			    (prev->ctype.modifiers & MOD_TOPLEVEL) &&
			    !in_preamble(prev) &&
			    !in_earlier_translation_unit(prev)) {
				if (decl->extern_def &&
				    (prev->explicit_extern ||
				     is_gnu_inline_extern_def(prev)) &&
				    (prev->ctype.modifiers & MOD_INLINE))
					rebind_scope(prev, global_scope);
				else if (!decl->extern_def ||
					 (prev->ctype.modifiers & MOD_INLINE))
					rebind_scope(prev, decl->scope);
			}
			if (((decl->ctype.modifiers & MOD_TOPLEVEL) ||
			     !(prev->ctype.modifiers & MOD_TOPLEVEL)) &&
			    !in_earlier_translation_unit(prev) &&
			    !preserve_earlier_tu_non_inline_def(prev, decl) &&
			    !(in_preamble(prev) && !in_preamble(decl) &&
			      (decl->ctype.modifiers & MOD_STATIC) &&
			      !(prev->ctype.modifiers & MOD_INLINE)))
				prev->definition = decl;
			prev = prev->same_symbol;
		}
	}
	function_symbol_list = old_symbol_list;
	if (function_computed_goto_list) {
		if (!function_computed_target_list)
			warning(decl->pos, "function '%s' has computed goto but no targets?", show_ident(decl->ident));
		else {
			FOR_EACH_PTR(function_computed_goto_list, stmt) {
				stmt->target_list = function_computed_target_list;
			} END_FOR_EACH_PTR(stmt);
		}
	}
	function_computed_target_list = old_computed_target_list;
	function_computed_goto_list = old_computed_goto_list;
	if (match_op(token, '}'))
		decl->endpos = token->pos;
	return expect(token, '}', "at end of function");
}

static void apply_k_r_types(struct symbol_list *argtypes, struct symbol *fn)
{
	struct symbol_list *real_args = fn->ctype.base_type->arguments;
	struct symbol *arg;

	FOR_EACH_PTR(real_args, arg) {
		struct symbol *type;

		/* This is quadratic in the number of arguments. We _really_ don't care */
		FOR_EACH_PTR(argtypes, type) {
			if (type->ident == arg->ident)
				goto match;
		} END_FOR_EACH_PTR(type);
		if (Wimplicit_int) {
			warning(arg->pos, "missing type declaration for parameter '%s'",
				show_ident(arg->ident));
		}
		type = alloc_symbol(arg->pos, SYM_NODE);
		type->ident = arg->ident;
		type->ctype.base_type = &int_ctype;
match:
		type->used = 1;
		arg->ctype = type->ctype;
		arg->packed = type->packed;
		arg->has_aligned = type->has_aligned;
		arg->has_alignas = type->has_alignas;
		arg->explicit_alignment = type->explicit_alignment;
		arg->typedef_alignment = type->typedef_alignment;
		arg->typedef_align_locked = type->typedef_align_locked;
		sym_extra_or(arg, deferred_f_modifiers, sym_extra_get(type, deferred_f_modifiers));
		sym_extra_or(arg, deferred_f_fallback_mods, sym_extra_get(type, deferred_f_fallback_mods));
		if (sym_extra_get(type, type_accessed_syms))
			concat_symbol_list(sym_extra_get(type, type_accessed_syms),
					   &sym_ensure_extra(arg)->type_accessed_syms);
		arg->context_dependent |= type->context_dependent;
		fn->context_dependent |= type->context_dependent;
	} END_FOR_EACH_PTR(arg);

	FOR_EACH_PTR(argtypes, arg) {
		if (!arg->used)
			warning(arg->pos, "nonsensical parameter declaration '%s'", show_ident(arg->ident));
	} END_FOR_EACH_PTR(arg);

}

static struct token *parse_k_r_arguments(struct token *token, struct symbol *decl,
	struct symbol_list **list)
{
	struct symbol_list *args = NULL;

	if (standard >= STANDARD_C23)
		sparse_error(token->pos,
			     "old-style function definition is invalid in C23");
	else if (Wold_style_definition)
		warning(token->pos, "non-ANSI definition of function '%s'", show_ident(decl->ident));

	do {
		token = declaration_list(token, &args);
		if (!match_op(token, ';')) {
			sparse_error(token->pos, "expected ';' at end of parameter declaration");
			break;
		}
		token = token->next;
	} while (lookup_type(token));

	apply_k_r_types(args, decl);
	if (!decl->context_dependent && !in_preamble(decl))
		queue_deferred_typeof_checks(decl);

	if (!match_op(token, '{')) {
		sparse_error(token->pos, "expected function body");
		return token;
	}
	return parse_function_body(token, decl, list);
}

static struct token *toplevel_asm_declaration(struct token *token, struct symbol_list **list)
{
	struct symbol *anon = alloc_symbol(token->pos, SYM_NODE);
	struct symbol *fn = alloc_symbol(token->pos, SYM_FN);
	struct statement *stmt;

	anon->ctype.base_type = fn;
	stmt = alloc_statement(token->pos, STMT_NONE);
	fn->stmt = stmt;

	token = parse_asm_statement(token, stmt);

	// FIXME: add_symbol(list, anon);
	return token;
}

static enum ast_walk_action deferred_typeof_type_cb(struct ast_walker *w,
						    struct symbol *sym,
						    int depth)
{
	if (sym->type == SYM_TYPEOF || sym->type == SYM_TYPEOF_UNQUAL ||
	    sym->typeof_resolved)
		return AST_WALK_STOP;
	if (!sym_visit_insert(w->data, sym))
		return AST_WALK_SKIP;
	switch (sym->type) {
	case SYM_ARRAY:
		if (first_file_stream == INT_MAX && sym->array_size)
			return AST_WALK_STOP;
		return AST_WALK_CONTINUE;
	case SYM_ENUM:
		return AST_WALK_SKIP;
	default:
		return AST_WALK_CONTINUE;
	}
}

static bool sym_contains_deferred_typeof_rec(struct symbol *sym,
					     struct sym_visit_set *visited,
					     int depth)
{
	struct ast_walker w = {
		.type = deferred_typeof_type_cb,
		.flags = AST_WALK_TYPEDEF_SOURCE,
		/* Keep deferred checks deferred if nesting exceeds cap. */
		.max_depth = 256,
		.data = visited,
	};

	return ast_walk_type(&w, sym, depth) == AST_WALK_STOP;
}

static bool sym_contains_deferred_typeof(struct symbol *sym)
{
	struct sym_visit_set visited;
	bool found;

	sym_visit_init(&visited);
	found = sym_contains_deferred_typeof_rec(sym, &visited, 0);
	sym_visit_free(&visited);
	return found;
}

static bool chain_has_deferred_typeof(struct symbol *decl)
{
	struct sym_visit_set visited;
	struct symbol *p;
	bool found = false;

	sym_visit_init(&visited);
	for (p = decl; p; p = p->same_symbol) {
		if (p != decl && in_earlier_translation_unit(p))
			continue;
		if (sym_contains_deferred_typeof_rec(p, &visited, 0)) {
			found = true;
			break;
		}
	}
	sym_visit_free(&visited);
	return found;
}

static bool typedef_redecl_is_deferred(struct symbol *decl)
{
	struct symbol *p;

	if (decl->typedef_user_chain || chain_has_deferred_typeof(decl) ||
	    (in_preamble(decl) &&
	     type_uses_tu_undef_enum(decl->ctype.base_type, 0)))
		return true;
	for (p = decl->same_symbol; p && !in_earlier_translation_unit(p);
	     p = p->same_symbol) {
		if (p->namespace == NS_TYPEDEF &&
		    (p->deferred_typeof_check ||
		     p->typedef_user_chain ||
		     chain_has_deferred_typeof(p) ||
		     (in_preamble(p) &&
		      type_uses_tu_undef_enum(p->ctype.base_type, 0))))
			return true;
	}
	return false;
}

static void push_deferred_typeof_sym(struct symbol ***stack, size_t *nr,
				     size_t *cap, struct symbol *sym)
{
	if (!sym)
		return;
	if (*nr == *cap) {
		size_t new_cap = *cap ? *cap * 2 : 16;
		struct symbol **new_stack;

		if (new_cap <= *cap || new_cap > SIZE_MAX / sizeof(*new_stack))
			die("out of memory");
		new_stack = realloc(*stack, new_cap * sizeof(*new_stack));
		if (!new_stack)
			die("out of memory");
		*stack = new_stack;
		*cap = new_cap;
	}
	(*stack)[(*nr)++] = sym;
}

static void defer_typeof_check_sym(struct symbol *sym)
{
	if (current_decl_stmt && !toplevel(block_scope)) {
		struct symbol_list **list = current_defer_is_member ?
			&current_decl_stmt->deferred_member_checks :
			&current_decl_stmt->deferred_checks;
		struct symbol *s;

		FOR_EACH_PTR(*list, s) {
			if (s == sym)
				return;
		} END_FOR_EACH_PTR(s);
		add_symbol(list, sym);
		return;
	}
	if (!sym->deferred_typeof_check) {
		sym->deferred_typeof_check = 1;
		defer_check_duplicates(sym);
	}
}

static void queue_deferred_typeof_checks(struct symbol *sym)
{
	struct sym_visit_set visited;
	struct symbol **stack = NULL;
	size_t nr = 0, cap = 0;
	bool saved_is_member;
	bool live_file_decl;

	if (!sym)
		return;
	saved_is_member = current_defer_is_member;
	current_defer_is_member = sym->is_member;
	live_file_decl = sym->type == SYM_NODE &&
			 ((sym->namespace == NS_SYMBOL && !sym->is_member &&
			   toplevel(sym->scope)) ||
			  (sym->is_member && toplevel(block_scope)));
	sym_visit_init(&visited);
	push_deferred_typeof_sym(&stack, &nr, &cap, sym);
	while (nr > 0) {
		struct symbol *cur = stack[--nr];
		struct symbol *arg;

		if (!cur || !sym_visit_insert(&visited, cur))
			continue;
		switch (cur->type) {
		case SYM_NODE:
		case SYM_PTR:
		case SYM_ARRAY:
			push_deferred_typeof_sym(&stack, &nr, &cap,
						 cur->ctype.base_type);
			break;
		case SYM_BITFIELD:
			if (!cur->deferred_typeof_check)
				push_deferred_typeof_sym(&stack, &nr, &cap,
							 cur->ctype.base_type);
			break;
		case SYM_RESTRICT:
			if (needs_deferred_typeof_mode(cur->ctype.base_type)) {
				if (live_file_decl)
					cur->live_file_decl = 1;
				defer_typeof_check_sym(cur);
			}
			push_deferred_typeof_sym(&stack, &nr, &cap,
						 cur->ctype.base_type);
			break;
		case SYM_TYPEOF:
		case SYM_TYPEOF_UNQUAL:
			if (sym_extra_get(cur, typeof_mode)) {
				if (live_file_decl)
					cur->live_file_decl = 1;
				defer_typeof_check_sym(cur);
			}
			if (!cur->initializer)
				push_deferred_typeof_sym(&stack, &nr, &cap,
							 cur->ctype.base_type);
			break;
		case SYM_FN: {
			bool has_typeof = false;

			push_deferred_typeof_sym(&stack, &nr, &cap,
						 cur->ctype.base_type);
			FOR_EACH_PTR(cur->arguments, arg) {
				if (has_deferred_typeof_param(arg->ctype.base_type))
					has_typeof = true;
				push_deferred_typeof_sym(&stack, &nr, &cap,
							 arg);
			} END_FOR_EACH_PTR(arg);
			if (has_typeof) {
				if (live_file_decl)
					cur->live_file_decl = 1;
				defer_typeof_check_sym(cur);
			}
			break;
		}
		default:
			break;
		}
	}
	free(stack);
	sym_visit_free(&visited);
	current_defer_is_member = saved_is_member;
}

static bool attach_fn_typedef_deps_rec(struct symbol *owner, struct symbol *sym,
				       struct sym_visit_set *visited,
				       int depth)
{
	struct symbol *arg;
	bool found = false;

	if (!sym || depth > 256 || !sym_visit_insert(visited, sym))
		return false;
	switch (sym->type) {
	case SYM_NODE:
	case SYM_PTR:
	case SYM_ARRAY:
	case SYM_RESTRICT:
	case SYM_FOULED:
	case SYM_BITFIELD:
		return attach_fn_typedef_deps_rec(owner, sym->ctype.base_type,
						  visited, depth + 1);
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		if (!sym->initializer)
			return attach_fn_typedef_deps_rec(owner,
							  sym->ctype.base_type,
							  visited, depth + 1);
		return false;
	case SYM_FN:
		if (attach_fn_typedef_deps_rec(owner, sym->ctype.base_type,
					       visited, depth + 1))
			found = true;
		FOR_EACH_PTR(sym->arguments, arg) {
			if (arg && (sym_extra_get(arg, typedef_source) ||
				    arg->typedef_user_chain)) {
				add_unique_typedef_user(arg, owner);
				found = true;
			}
			if (attach_fn_typedef_deps_rec(owner, arg, visited,
						       depth + 1))
				found = true;
		} END_FOR_EACH_PTR(arg);
		return found;
	default:
		return false;
	}
}

static void attach_fn_typedef_deps(struct symbol *decl)
{
	struct sym_visit_set visited;

	if (!decl || in_preamble(decl))
		return;
	sym_visit_init(&visited);
	if (attach_fn_typedef_deps_rec(decl, decl, &visited, 0) &&
	    (decl->namespace == NS_TYPEDEF || decl->is_param))
		decl->typedef_user_chain = 1;
	sym_visit_free(&visited);
}

static void check_declarator_type(struct symbol *decl, struct decl_state *ctx,
				  struct ident *ident, bool is_typedef)
{
	struct symbol *base_type = decl->ctype.base_type;

	if (is_typedef) {
		if (base_type && !base_type->ident) {
			switch (base_type->type) {
			case SYM_STRUCT:
			case SYM_UNION:
			case SYM_ENUM:
				base_type->ident = ident;
				if (base_type->ctype.base_type &&
				    base_type->ctype.base_type->type == SYM_RESTRICT &&
				    !base_type->ctype.base_type->ident)
					base_type->ctype.base_type->ident = ident;
				break;
			case SYM_RESTRICT:
				base_type->ident = ident;
				break;
			default:
				break;
			}
		}
		return;
	}
	base_type = unwrap_anon_typedef_node(base_type);
	if (!base_type || base_type->type != SYM_FN)
		return;
	if (sym_extra_get(decl, cleanup)) {
		sparse_error(decl->pos, "cleanup attribute may only be applied to local variables");
		sym_extra_set(decl, cleanup, NULL);
	}
	if (ctx->is_constexpr)
		sparse_error(decl->pos,
			     "function '%s' cannot be declared constexpr",
			     show_ident(decl->ident));
	if (base_type->ctype.base_type == &autotype_ctype) {
		sparse_error(decl->pos, "'%s()' has %s return type",
			     show_ident(decl->ident),
			     ctx->has_auto ? "auto" : "__auto_type");
		base_type->ctype.base_type = &int_ctype;
	}
	if (base_type->ctype.base_type == &incomplete_ctype) {
		warning(decl->pos, "'%s()' has implicit return type",
			show_ident(decl->ident));
		base_type->ctype.base_type = &int_ctype;
	}
	/* apply attributes placed after the declarator */
	decl->ctype.modifiers |= ctx->f_modifiers;
}

static void check_nondef_declarator(struct symbol *decl, struct decl_state *ctx,
				    struct token *token, bool is_typedef)
{
	struct symbol *base_type = unwrap_anon_typedef_node(decl->ctype.base_type);

	if (!is_typedef && base_type && base_type->type == SYM_FN) {
		if (standard >= STANDARD_C23 && base_type->kr_args)
			sparse_error(decl->pos,
				     "identifier list not in function definition");
		/* Function declarations are automatically extern unless specifically static */
		if (!(decl->ctype.modifiers & (MOD_STATIC | MOD_AUTO)))
			decl->ctype.modifiers |= MOD_EXTERN;
	} else if (!is_typedef && is_function_type_decl(decl)) {
		/* E.g. 'typeof(f) g;' also declares a function. */
		decl->ctype.modifiers |= ctx->f_modifiers;
		if (!(decl->ctype.modifiers & (MOD_STATIC | MOD_AUTO)) &&
		    !match_op(token, '='))
			decl->ctype.modifiers |= MOD_EXTERN;
	} else if (!is_typedef && base_type == &void_ctype &&
		   !(decl->ctype.modifiers & MOD_EXTERN)) {
		sparse_error(token->pos, "void declaration");
	}
	if (base_type == &incomplete_ctype) {
		warning(decl->pos, "'%s' has implicit type", show_ident(decl->ident));
		decl->ctype.base_type = &int_ctype;
	}
}

static struct token *finish_declarator(struct token *token, struct symbol *decl,
				       struct decl_state *ctx,
				       unsigned long mod, bool spec_ctx_dep,
				       bool leading_attrs)
{
	unsigned int ctx_exprs = context_dependent_exprs;

	if (leading_attrs)
		token = handle_attributes(token, ctx);
	token = declarator(token, ctx);
	token = handle_asm_name(token, ctx);
	token = handle_attributes(token, ctx);
	/*
	 * Only consider the declaration specifiers and the declarator of
	 * this symbol here. Other declarators and initializers of the same
	 * declaration do not affect the type of this symbol, except for
	 * __auto_type / C23 auto and constexpr initializers handled below.
	 */
	decl->context_dependent = spec_ctx_dep ||
				  ctx_exprs != context_dependent_exprs;
	ctx->ctype.modifiers |= ctx->ident_modifiers;
	apply_modifiers(token->pos, ctx);
	apply_bitwise(token->pos, ctx);

	decl->ctype = ctx->ctype;
	decl->ctype.modifiers |= mod;
	apply_typeof_target(decl, ctx);
	if (ctx->type_accessed_syms)
		concat_symbol_list(ctx->type_accessed_syms,
				   &sym_ensure_extra(decl)->type_accessed_syms);
	if (ctx->storage_class & MOD_EXTERN)
		decl->explicit_extern = 1;
	sym_extra_set(decl, cleanup, ctx->cleanup);
	apply_decl_alignment(decl, ctx, false);
	decl->c23_auto = ctx->autotype && ctx->has_auto;
	if (ctx->deferred_f_fallback_mods) {
		struct symbol *base = decl->ctype.base_type;

		while (base && base->type == SYM_NODE)
			base = base->ctype.base_type;
		if (base && base->type == SYM_FN) {
			sym_extra_or(decl, deferred_f_fallback_mods,
				     ctx->deferred_f_fallback_mods);
		} else if (base && base->type == SYM_PTR) {
			struct symbol *target = base->ctype.base_type;

			while (target && target->type == SYM_NODE)
				target = target->ctype.base_type;
			if (target && target->type == SYM_FN) {
				sym_extra_or(base, deferred_f_fallback_mods,
					     ctx->deferred_f_fallback_mods);
				if (decl->namespace != NS_TYPEDEF)
					sym_extra_or(decl, deferred_f_fallback_mods,
						     ctx->deferred_f_fallback_mods);
			}
		}
	}
	apply_fn_ptr_modifiers(decl, ctx->f_modifiers);
	decl->defined_gen = tag_def_gen;
	decl->endpos = token->pos;
	return token;
}

struct token *external_declaration(struct token *token, struct symbol_list **list,
		validate_decl_t validate_decl)
{
	struct ident *ident = NULL;
	struct symbol *decl, *saved_td_source, *saved_td_base;
	struct decl_state ctx = { .ident = &ident };
	struct ctype saved;
	struct symbol_list *saved_type_accessed;
	struct expression *saved_cleanup;
	struct symbol *base_type;
	unsigned long mod, saved_f_modifiers, saved_deferred_f_fallback_mods;
	struct symbol_op *saved_mode;
	unsigned int saved_explicit_alignment, saved_td_align;
	unsigned char saved_packed, saved_has_aligned, saved_has_alignas;
	unsigned char saved_td_align_locked;
	int is_typedef;
	bool delay_bind = false;
	unsigned int ctx_exprs = context_dependent_exprs;
	bool spec_ctx_dep;

	/* Top-level inline asm or static assertion? */
	if (token_type(token) == TOKEN_IDENT) {
		struct symbol *s = lookup_keyword(token->ident, NS_KEYWORD);
		if (s && s->op->toplevel)
			return s->op->toplevel(token, list);
	}

	/* Parse declaration-specifiers, if any */
	token = declaration_specifiers(token, &ctx);
	spec_ctx_dep = ctx_exprs != context_dependent_exprs;
	mod = decl_modifiers(&ctx);
	decl = alloc_symbol(token->pos, SYM_NODE);
	/* Just a type declaration? */
	if (match_op(token, ';')) {
		if (ctx.opaque_fixed_enum &&
		    (ctx.storage_class || (mod & ~MOD_UNUSED) ||
		     (ctx.ctype.modifiers & ~MOD_BITWISE) ||
		     ctx.has_auto || ctx.is_constexpr))
			sparse_error(
				ctx.opaque_fixed_enum_pos,
				"'enum' underlying type may not be specified here");
		if (ctx.autotype)
			sparse_error(token->pos, "%s in empty declaration",
				     ctx.has_auto ? "auto" : "__auto_type");
		if (ctx.is_constexpr)
			sparse_error(token->pos,
				     "constexpr in empty declaration");
		apply_modifiers(token->pos, &ctx);
		if (!ctx.storage_class && !(mod & ~MOD_UNUSED) &&
		    ctx.has_enum_spec && ctx.ctype.base_type &&
		    ctx.ctype.base_type->type == SYM_RESTRICT) {
			struct symbol *esym =
				ctx.ctype.base_type->ctype.base_type;

			if (!(input_stream_tu_gen > 0 && esym &&
			      (in_preamble(esym) ||
			       in_earlier_translation_unit(esym)) &&
			      esym->defined)) {
				if (!apply_enum_tag_bitwise(esym,
							    !esym ||
							    !esym->enum_mix_bitwise) &&
				    esym &&
				    (!esym->ctype.base_type ||
				     esym->ctype.base_type == &incomplete_ctype)) {
					if (!enum_bitwise_active(esym)) {
						esym->enum_bitwise = 1;
						sym_extra_set(esym, enum_bitwise_tu_gen,
							      input_stream_tu_gen);
					}
				}
			}
		}
		free_ptr_list(&ctx.type_accessed_syms);
		return token->next;
	}
	if (ctx.opaque_fixed_enum)
		sparse_error(ctx.opaque_fixed_enum_pos,
			     "'enum' underlying type may not be specified here");

	saved_packed = ctx.packed;
	saved_has_aligned = ctx.has_aligned;
	saved_has_alignas = ctx.has_alignas;
	saved_explicit_alignment = ctx.explicit_alignment;
	saved_td_align = ctx.typedef_alignment;
	saved_td_align_locked = ctx.typedef_align_locked;
	saved_f_modifiers = ctx.f_modifiers;
	saved_deferred_f_fallback_mods = ctx.deferred_f_fallback_mods;
	saved_mode = ctx.mode;
	saved = ctx.ctype;
	saved_td_source = ctx.td_source;
	saved_td_base = ctx.td_base;
	saved_type_accessed = ctx.type_accessed_syms;
	saved_cleanup = ctx.cleanup;
	token = finish_declarator(token, decl, &ctx, mod, spec_ctx_dep, false);

	/* Just a type declaration? */
	if (!ident) {
		warning(token->pos, "missing identifier in declaration");
		free_ptr_list(&saved_type_accessed);
		return expect(token, ';', "at the end of type declaration");
	}

	/* type define declaration? */
	is_typedef = ctx.storage_class == MOD_USERTYPE;

	/* Typedefs don't have meaningful storage */
	if (is_typedef) {
		decl->ctype.modifiers |= MOD_USERTYPE;
		if (decl->has_aligned && !decl->has_alignas)
			decl->typedef_align_locked = 1;
	}

	base_type = unwrap_anon_typedef_node(decl->ctype.base_type);
	if (ctx.is_constexpr && !is_typedef &&
	    (!base_type || base_type->type != SYM_FN))
		apply_constexpr_const(decl);

	if (!is_typedef && ctx.autotype && !ctx.has_auto &&
	    base_type == &autotype_ctype) {
		struct symbol *prev = lookup_symbol(ident, NS_SYMBOL | NS_TYPEDEF);
		if (prev && is_outer_scope(prev->scope))
			delay_bind = true;
	}
	if (!delay_bind) {
		bind_symbol(decl, ident, is_typedef ? NS_TYPEDEF: NS_SYMBOL);
		attach_typedef_user(decl, ctx.td_source, ctx.td_base);
		attach_fn_typedef_deps(decl);
	}

	check_declarator_type(decl, &ctx, ident, is_typedef);
	if (!is_typedef && base_type && base_type->type == SYM_FN) {
		/* K&R argument declaration? */
		if (lookup_type(token) || match_op(token, '{')) {
			if (decl->ctype.base_type != base_type)
				decl->ctype.base_type = base_type;
			if (ctx.has_alignas)
				sparse_error(decl->pos,
					     "alignment specified for function '%s'",
					     show_ident(decl->ident));
			if (decl->ctype.modifiers & MOD_TLS)
				sparse_error(decl->pos,
					     "function '%s' cannot be thread-local",
					     show_ident(decl->ident));
		}
		if (lookup_type(token)) {
			if (!decl->context_dependent && !in_preamble(decl))
				queue_deferred_typeof_checks(decl);
			free_ptr_list(&saved_type_accessed);
			return parse_k_r_arguments(token, decl, list);
		}
		if (match_op(token, '{')) {
			if (!decl->context_dependent && !in_preamble(decl))
				queue_deferred_typeof_checks(decl);
			if (standard >= STANDARD_C23 && base_type->kr_args)
				sparse_error(decl->pos,
					     "old-style function definition is invalid in C23");
			/*
			 * A function definition with an empty parameter
			 * list is a K&R-style definition of a function
			 * without parameters. Compare it with a prototype
			 * in the same way as other K&R-style definitions.
			 */
			if (base_type->no_proto)
				base_type->kr_args = 1;
			free_ptr_list(&saved_type_accessed);
			return parse_function_body(token, decl, list);
		}
	}
	check_nondef_declarator(decl, &ctx, token, is_typedef);

	for (;;) {
		if (!is_typedef && parse_uneval_depth && !toplevel(block_scope))
			decl->uneval_decl = 1;
		if (!is_typedef && match_op(token, '=')) {
			struct token *next = token->next;
			struct statement *saved_decl_stmt = current_decl_stmt;
			bool mark_underspec = decl->c23_auto || ctx.is_constexpr;
			unsigned int init_ctx_exprs = context_dependent_exprs;
			if (mark_underspec)
				decl->underspecified = 1;
			current_decl_stmt = NULL;
			token = initializer(&decl->initializer, next);
			current_decl_stmt = saved_decl_stmt;
			if (mark_underspec)
				decl->underspecified = 0;
			if ((decl->ctype.base_type == &autotype_ctype ||
			     ctx.is_constexpr) &&
			    init_ctx_exprs != context_dependent_exprs)
				decl->context_dependent = 1;
			if (token == next)
				sparse_error(token->pos, "expression expected before '%s'", show_token(token));
		}
		if (delay_bind) {
			bind_symbol(decl, ident, is_typedef ? NS_TYPEDEF : NS_SYMBOL);
			attach_typedef_user(decl, ctx.td_source, ctx.td_base);
			attach_fn_typedef_deps(decl);
			delay_bind = false;
		}
		if (!is_typedef) {
			if (!ctx.autotype && (ctx.storage_class & MOD_AUTO) &&
			    toplevel(block_scope))
				sparse_error(
					decl->pos,
					"file-scope declaration of '%s' specifies 'auto'",
					show_ident(decl->ident));
			if (validate_decl)
				validate_decl(decl);

			if (decl->initializer && decl->ctype.modifiers & MOD_EXTERN) {
				warning(decl->pos, "symbol with external linkage has initializer");
				decl->ctype.modifiers &= ~MOD_EXTERN;
			}

			/*
			 * Evaluate context-dependent block-scope extern
			 * declarations with their enclosing function body
			 * so type compatibility is checked once in context.
			 */
			if (!(decl->ctype.modifiers &
			      (MOD_EXTERN | MOD_INLINE)) ||
			    (!toplevel(block_scope) &&
			     (decl->context_dependent ||
			      type_is_context_dependent(decl)))) {
				add_symbol(list, decl);
				fn_local_symbol(decl);
			}
		} else if (sym_extra_get(decl, cleanup)) {
			sparse_error(decl->pos, "cleanup attribute may only be applied to local variables");
			sym_extra_set(decl, cleanup, NULL);
		}
		if (!is_typedef && should_bind_in_file_scope(decl))
			rebind_scope(decl, file_scope);
		check_declaration(decl);
		if (decl->same_symbol) {
			decl->definition = decl->same_symbol->definition;
			decl->op = decl->same_symbol->op;
			if (!is_typedef)
				check_inline_extern_def_promotion(decl);
			/*
			 * Typedefs and declarations that are not definitions
			 * are not added to the symbol list. Hence,
			 * evaluate_symbol_list() does not check these against
			 * earlier declarations. Check typedefs here and other
			 * declarations after parsing has finished, such that
			 * no types are examined before these are complete.
			 */
			if (is_typedef) {
				if (typedef_redecl_is_deferred(decl)) {
					if (!in_preamble(decl) ||
					    (!decl->context_dependent &&
					     toplevel(block_scope))) {
						decl->deferred_typeof_check =
							!in_preamble(decl);
						defer_check_duplicates(decl);
					}
				} else {
					// TODO: handle -std=c89 --pedantic
					check_duplicates(decl);
				}
			} else if ((decl->ctype.modifiers & (MOD_EXTERN | MOD_INLINE)) &&
				   !decl->context_dependent) {
				defer_check_duplicates(decl);
			}
		} else if (!is_typedef &&
			   (decl->ctype.modifiers & (MOD_EXTERN | MOD_INLINE)) &&
			   !decl->context_dependent &&
			   has_pending_block_extern(decl)) {
			defer_check_duplicates(decl);
		}
		if (!is_typedef && decl->ident && !decl->initializer &&
		    !decl->uneval_decl && !toplevel(block_scope) &&
		    !(decl->ctype.modifiers &
		      (MOD_STATIC | MOD_AUTO | MOD_EXTERN)) &&
		    is_deferred_typeof(decl->ctype.base_type))
			add_pending_block_extern(decl);
		if (!decl->context_dependent && !in_preamble(decl)) {
			queue_deferred_typeof_checks(decl);
			if (!is_typedef && decl->ident &&
			    is_deferred_typeof(decl->ctype.base_type) &&
			    ((toplevel(block_scope) &&
			      (decl->ctype.modifiers &
			       (MOD_EXTERN | MOD_INLINE))) ||
			     (!toplevel(block_scope) &&
			      ((decl->ctype.modifiers &
				(MOD_CONSTEXPR | MOD_TLS)) ||
			       decl->has_alignas ||
			       (current_fn &&
				(current_fn->ctype.modifiers & MOD_INLINE) &&
				!(decl->ctype.modifiers & MOD_EXTERN)))))) {
				if (toplevel(block_scope))
					decl->live_file_decl = 1;
				decl->deferred_typeof_check = 1;
				defer_check_duplicates(decl);
			}
		}
		if (!is_typedef && should_bind_in_file_scope(decl))
			rebind_scope(decl, file_scope);

		if (!is_typedef && (decl->c23_auto || ctx.is_constexpr)) {
			struct symbol *ubase =
				unwrap_anon_typedef_node(decl->ctype.base_type);

			if (!ubase || ubase->type != SYM_FN) {
				struct symbol *prev;
				for (prev = decl->next_id; prev; prev = prev->next_id) {
					if (prev->namespace != decl->namespace ||
					    prev->builtin ||
					    in_earlier_translation_unit(prev))
						continue;
					if (prev->scope == decl->scope ||
					    (toplevel(decl->scope) &&
					     toplevel(prev->scope))) {
						sparse_error(
							decl->pos,
							"underspecified declaration of '%s', which is already declared in this scope",
							show_ident(decl->ident));
						break;
					}
				}
			}
		}

		if (ctx.autotype) {
			const char *msg = NULL;
			struct expression *init = decl->initializer;
			while (init && init->type == EXPR_PREOP && init->op == '(')
				init = init->unop;
			if (is_typedef)
				msg = "cannot be used with typedef";
			else if (decl->ctype.base_type != &autotype_ctype)
				msg = "on non-identifier";
			else if (match_op(token, ','))
				msg = "on declaration list";
			else if (!decl->initializer)
				msg = "without initializer";
			else if (decl->initializer->type == EXPR_INITIALIZER) {
				msg = "requires a scalar initializer expression";
				decl->initializer = NULL;
			} else if (!ctx.has_auto && init &&
				   init->type == EXPR_SYMBOL &&
				   init->symbol == decl)
				msg = "on self-init var";
			if (msg) {
				sparse_error(decl->pos, "%s %s",
					     ctx.has_auto ? "auto" :
							    "__auto_type",
					     msg);
				decl->ctype.base_type = &bad_ctype;
			}
		}

		{
			struct symbol *ubase =
				unwrap_anon_typedef_node(decl->ctype.base_type);

			if (ctx.is_constexpr) {
				if (is_typedef)
					sparse_error(
						decl->pos,
						"constexpr cannot be used with typedef");
				else if (ctx.storage_class & MOD_EXTERN)
					sparse_error(
						decl->pos,
						"constexpr cannot be used with extern");
				else if ((ctx.storage_class & MOD_REGISTER) &&
					 toplevel(block_scope))
					sparse_error(
						decl->pos,
						"constexpr register variable '%s' at file scope",
						show_ident(decl->ident));
				else if (decl->ctype.modifiers & MOD_TLS)
					sparse_error(
						decl->pos,
						"constexpr cannot be used with thread_local");
				else if (!decl->initializer &&
					 (!ubase ||
					  (ubase->type != SYM_FN &&
					   !is_deferred_typeof(ubase))))
					sparse_error(
						decl->pos,
						"constexpr variable '%s' without initializer",
						show_ident(decl->ident));
			}

			if (ctx.has_alignas) {
				if (is_typedef)
					sparse_error(decl->pos,
						     "alignment specified for typedef '%s'",
						     show_ident(decl->ident));
				else if (ubase && ubase->type == SYM_FN)
					sparse_error(decl->pos,
						     "alignment specified for function '%s'",
						     show_ident(decl->ident));
				else if (decl->ctype.modifiers & MOD_REGISTER)
					sparse_error(decl->pos,
						     "alignment specified for 'register' object '%s'",
						     show_ident(decl->ident));
			}

			if (!is_typedef && (decl->ctype.modifiers & MOD_TLS)) {
				if (ubase && ubase->type == SYM_FN)
					sparse_error(decl->pos,
						     "function '%s' cannot be thread-local",
						     show_ident(decl->ident));
				else if (!is_deferred_typeof(ubase) &&
					 !(decl->ctype.modifiers &
					   (MOD_TOPLEVEL | MOD_STATIC | MOD_EXTERN)))
					sparse_error(decl->pos,
						     "thread-local variable '%s' at block scope must be 'static' or 'extern'",
						     show_ident(decl->ident));
			}
		}

		if (!match_op(token, ','))
			break;

		token = token->next;
		ident = NULL;
		decl = alloc_symbol(token->pos, SYM_NODE);
		ctx.packed = saved_packed;
		ctx.has_aligned = saved_has_aligned;
		ctx.has_alignas = saved_has_alignas;
		ctx.explicit_alignment = saved_explicit_alignment;
		ctx.typedef_alignment = saved_td_align;
		ctx.typedef_align_locked = saved_td_align_locked;
		ctx.f_modifiers = saved_f_modifiers;
		ctx.deferred_f_fallback_mods = saved_deferred_f_fallback_mods;
		ctx.mode = saved_mode;
		ctx.ctype = saved;
		ctx.td_source = saved_td_source;
		ctx.td_base = saved_td_base;
		ctx.type_accessed_syms = saved_type_accessed;
		ctx.cleanup = saved_cleanup;
		ctx.ident_modifiers = 0;
		token = finish_declarator(token, decl, &ctx, mod,
					  spec_ctx_dep, true);
		if (!ident) {
			sparse_error(token->pos, "expected identifier name in type definition");
			free_ptr_list(&saved_type_accessed);
			return token;
		}

		if (is_typedef) {
			decl->ctype.modifiers |= MOD_USERTYPE;
			if (decl->has_aligned && !decl->has_alignas)
				decl->typedef_align_locked = 1;
		}

		base_type = unwrap_anon_typedef_node(decl->ctype.base_type);
		if (ctx.is_constexpr && !is_typedef &&
		    (!base_type || base_type->type != SYM_FN))
			apply_constexpr_const(decl);

		bind_symbol(decl, ident, is_typedef ? NS_TYPEDEF: NS_SYMBOL);
		attach_typedef_user(decl, ctx.td_source, ctx.td_base);
		attach_fn_typedef_deps(decl);

		check_declarator_type(decl, &ctx, ident, is_typedef);
		check_nondef_declarator(decl, &ctx, token, is_typedef);
	}
	free_ptr_list(&saved_type_accessed);
	return expect(token, ';', "at end of declaration");
}
