/*
 * Example trivial client program that uses the sparse library
 * and x86 backend.
 *
 * Copyright (C) 2003 Transmeta Corp.
 *               2003 Linus Torvalds
 * Copyright 2003 Jeff Garzik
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
 */
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>

#include "lib.h"
#include "allocate.h"
#include "token.h"
#include "parse.h"
#include "symbol.h"
#include "expression.h"
#include "evaluate.h"
#include "compile.h"

static void emit_tu_symbol(struct symbol *sym, struct symbol_list **emitted)
{
	if (emitted) {
		if (lookup_ptr_list_entry((struct ptr_list *)*emitted, sym))
			return;
		add_symbol(emitted, sym);
	}
	emit_one_symbol(sym);
}

static void clean_up_symbols(struct symbol_list *list,
			     struct symbol_list **emitted)
{
	struct symbol *sym;

	FOR_EACH_PTR(list, sym) {
		if (emitted &&
		    lookup_ptr_list_entry((struct ptr_list *)*emitted, sym))
			continue;
		if (emitted)
			add_symbol(emitted, sym);
		start_symbol_expansion();
		expand_symbol(sym);
		emit_one_symbol(sym);
	} END_FOR_EACH_PTR(sym);
}

static bool is_function_symbol(struct symbol *sym)
{
	struct symbol *type = sym->ctype.base_type;

	return type && type->type == SYM_FN;
}

/*
 * Expand the functions of the -include preamble once, before the first
 * translation unit is parsed.
 */
static void expand_preamble_functions(struct symbol_list *list)
{
	struct symbol *sym;

	FOR_EACH_PTR(list, sym) {
		if (!is_function_symbol(sym))
			continue;
		start_symbol_expansion();
		expand_symbol(sym);
	} END_FOR_EACH_PTR(sym);
}

/*
 * Emit the functions with external linkage defined in the -include preamble
 * with the first translation unit only. Referenced static preamble functions
 * are emitted per translation unit by emit_unit_end().
 */
static void clean_up_preamble_functions(struct symbol_list *preamble,
					struct symbol_list *list,
					bool first_unit,
					struct symbol_list **emitted)
{
	struct symbol *sym;

	if (!first_unit)
		return;
	FOR_EACH_PTR(preamble, sym) {
		struct symbol *base;

		if (!is_function_symbol(sym))
			continue;
		if (sym->ctype.modifiers & MOD_STATIC)
			continue;
		if (lookup_ptr_list_entry((struct ptr_list *)list, sym))
			continue;
		base = sym->ctype.base_type;
		if (sym->ctype.modifiers & MOD_INLINE) {
			if (!is_inline_only_in_current_tu(sym))
				access_symbol(sym);
			if (!base || !base->stmt ||
			    is_inline_only_in_current_tu(sym))
				continue;
		} else {
			if (base && base->stmt)
				track_preamble_static_access(sym, true);
			if (is_inline_only_in_current_tu(sym))
				continue;
		}
		emit_tu_symbol(sym, emitted);
	} END_FOR_EACH_PTR(sym);
}

/*
 * Each translation unit has its own instance of the static objects and its
 * own tentative definitions of the objects with external linkage that are
 * declared in the -include preamble. The initialized objects with external
 * linkage of the preamble are only emitted with the first translation unit.
 * Emit the preamble objects after the translation unit has been parsed such
 * that the declarations in the translation unit that complete or define
 * preamble objects are known.
 */
static void clean_up_preamble_objects(struct symbol_list *list,
				      bool first_unit,
				      struct symbol_list **emitted)
{
	unsigned long mod;
	struct symbol *sym;

	FOR_EACH_PTR(list, sym) {
		if (is_function_symbol(sym))
			continue;
		mod = sym->ctype.modifiers;
		if (!first_unit && !(mod & MOD_STATIC) &&
		    (sym->initializer || (mod & MOD_EXTERN)))
			continue;
		track_preamble_static_access(sym, true);
		start_symbol_expansion();
		expand_symbol(sym);
		emit_tu_symbol(sym, emitted);
	} END_FOR_EACH_PTR(sym);
}

int main(int argc, char **argv)
{
	char *file;
	struct string_list *filelist = NULL;
	struct symbol_list *preamble;
	bool first_unit = true;

	bits_in_bool = 8;

	preamble = sparse_initialize(argc, argv, &filelist);
	if (ptr_list_empty((struct ptr_list *)filelist)) {
		clean_up_symbols(preamble, NULL);
		emit_unit_end();
		emit_program_end();
		return 0;
	}
	set_multi_unit(ptr_list_size((struct ptr_list *)filelist) > 1);
	expand_preamble_functions(preamble);
	FOR_EACH_PTR(filelist, file) {
		struct symbol_list *list;
		struct symbol_list *emitted = NULL;
		const char *basename = strrchr(file, '/');
		basename = basename ?  basename+1 : file;

		list = sparse(file);

		// Do type evaluation and simplification
		emit_unit_begin(basename);
		translation_unit_used_list = NULL;
		clean_up_preamble_functions(preamble, list, first_unit,
					    &emitted);
		clean_up_preamble_objects(preamble, first_unit, &emitted);
		clean_up_symbols(list, &emitted);
		do {
			struct symbol_list *late;

			if (translation_unit_replayed_list)
				evaluate_late_replayed_symbols();
			late = translation_unit_used_list;
			if (!late)
				break;
			translation_unit_used_list = NULL;
			clean_up_symbols(late, &emitted);
			free_ptr_list(&late);
		} while (translation_unit_used_list ||
			 translation_unit_replayed_list);
		free_ptr_list(&emitted);
		emit_unit_end();
		first_unit = false;
	} END_FOR_EACH_PTR(file);
	emit_program_end();

#if 0
	// And show the allocation statistics
	show_ident_alloc();
	show_token_alloc();
	show_symbol_alloc();
	show_expression_alloc();
	show_statement_alloc();
	show_string_alloc();
	show_bytes_alloc();
#endif
	return 0;
}
