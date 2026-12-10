/*
 * Parse and linearize the tree for testing.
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
#include "linearize.h"
#include "evaluate.h"

/*
 * Preamble static inline functions of which showing the body has been
 * postponed until the first translation unit has been processed.
 */
static struct symbol_list *deferred_preamble_fns;

static void clean_up_symbols(struct symbol_list *list)
{
	struct symbol *sym;

	FOR_EACH_PTR(list, sym) {
		struct entrypoint *ep;

		start_symbol_expansion();
		expand_symbol(sym);
		ep = linearize_symbol(sym);
		if (ep && defer_preamble_static_fn(ep)) {
			add_symbol(&deferred_preamble_fns, sym);
			continue;
		}
		if (ep)
			delete_ptr_list_entry((struct ptr_list **)
					      &deferred_preamble_fns, sym, -1);
		if (!(fdump_ir & PASS_FINAL))
			continue;
		if (ep)
			show_entry(ep);
	} END_FOR_EACH_PTR(sym);
}

/*
 * Instantiate and show the postponed preamble static inline functions that
 * have not been instantiated again by the first translation unit.
 */
static void show_deferred_preamble_fns(void)
{
	do {
		struct symbol_list *fns = deferred_preamble_fns;
		struct symbol *sym;

		deferred_preamble_fns = NULL;
		FOR_EACH_PTR(fns, sym) {
			struct entrypoint *ep;

			start_symbol_expansion();
			reuninline_preamble_symbol(sym);
			expand_symbol(sym);
			ep = linearize_symbol(sym);
			if (ep && (fdump_ir & PASS_FINAL))
				show_entry(ep);
		} END_FOR_EACH_PTR(sym);
		free_ptr_list(&fns);

		while (translation_unit_used_list) {
			struct symbol_list *late = translation_unit_used_list;

			translation_unit_used_list = NULL;
			clean_up_symbols(late);
			free_ptr_list(&late);
		}
	} while (deferred_preamble_fns);
}

int main(int argc, char **argv)
{
	struct string_list *filelist = NULL;
	char *file;

	clean_up_symbols(sparse_initialize(argc, argv, &filelist));
	FOR_EACH_PTR(filelist, file) {
		clean_up_symbols(sparse(file));
		translation_unit_used_list = NULL;
		show_deferred_preamble_fns();
	} END_FOR_EACH_PTR(file);
	translation_unit_used_list = NULL;
	show_deferred_preamble_fns();

	report_stats();
	return 0;
}
