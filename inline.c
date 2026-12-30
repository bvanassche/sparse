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

#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "lib.h"
#include "allocate.h"
#include "token.h"
#include "parse.h"
#include "scope.h"
#include "symbol.h"
#include "expression.h"
#include "evaluate.h"
#include <limits.h>

static void copy_statement(struct statement *src, struct statement *dst);
static void remap_cloned_same_symbol(struct symbol *newsym)
{
	struct symbol *prev = newsym->same_symbol;

	if (!prev)
		return;
	if (prev->replace)
		newsym->same_symbol = prev->replace;
	else if (!(prev->ctype.modifiers & (MOD_EXTERN | MOD_STATIC | MOD_TOPLEVEL)))
		newsym->same_symbol = NULL;
}

static struct statement *copy_one_statement(struct statement *stmt);
static struct expression *copy_expression(struct expression *expr);
static void collect_expr_local_symbols(struct expression *expr,
				       struct symbol_list **list);
static bool copy_allow_unreplaced;
static bool copy_suppress_unreplaced_warn;
static bool copy_allow_fn_sig;
static bool copy_tu0_snapshot;
static struct scope *current_copy_fn_scope;
static struct symbol_list *current_copied_types;
static bool copy_saw_reeval;
static unsigned int static_cl_tu_gen = ~0U;
static struct symbol_list *static_cl_orig;
static struct symbol_list *static_cl_clone;
static struct symbol_list *static_cl_tag_orig;
static struct symbol_list *static_cl_tag_clone;
static struct symbol_list *static_cl_tu0_orig;
static struct symbol_list *static_cl_tu0_clone;

static void reset_static_cl_caches(void)
{
	free_ptr_list(&static_cl_orig);
	free_ptr_list(&static_cl_clone);
	free_ptr_list(&static_cl_tag_orig);
	free_ptr_list(&static_cl_tag_clone);
	if (!input_stream_tu_gen) {
		free_ptr_list(&static_cl_tu0_orig);
		free_ptr_list(&static_cl_tu0_clone);
	}
	static_cl_tu_gen = input_stream_tu_gen;
}
static void set_replace(struct symbol *old, struct symbol *new);
static void unset_replace(struct symbol *sym);
static struct symbol *create_copy_symbol(struct symbol *orig);
static void unset_replace_list(struct symbol_list *list);
static void collect_stmt_local_symbols(struct statement *stmt, struct symbol_list **list);

static struct expression * dup_expression(struct expression *expr)
{
	struct expression *dup = alloc_expression(expr->pos, expr->type);
	*dup = *expr;
	return dup;
}

static struct statement * dup_statement(struct statement *stmt)
{
	struct statement *dup = alloc_statement(stmt->pos, stmt->type);
	*dup = *stmt;
	dup->cleanup_scope = NULL;
	return dup;
}

static void clone_symbol_fields(struct symbol *dst, const struct symbol *src)
{
	*dst = *src;
	dst->inline_clone = 1;
	if (src->type == SYM_NODE)
		dst->block_extern_origin = src->block_extern_origin ?
					   src->block_extern_origin :
					   (struct symbol *)src;
	dst->eval_dup_checked = 0;
	dst->suppressed_eval_warn = 0;
	dst->suppressed_eval_err = 0;
	dst->inline_arg = 0;
	dst->init_expanded = 0;
	dst->init_has_wide_cast = 0;
	dst->probe_initializer = NULL;
	dst->folded_initializer = NULL;
	dst->raw_initializer = NULL;
	dst->raw_type_expr = NULL;
	dst->expanding = 0;
	dst->init_cost = 0;
	dst->vla_freezes = NULL;
	dst->accessed_syms = NULL;
	dst->called_syms = NULL;
	dst->call_replayed_gen = 0;
	dst->type_accessed_syms = NULL;
	dst->probe_clean_tag_gen = 0;
	dst->typedef_users = NULL;
	dst->typedef_source = NULL;
	dst->preamble_raw_fn = NULL;
	dst->preamble_raw_node = NULL;
	dst->preamble_tu0_fn = NULL;
	dst->preamble_tu0_node = NULL;
	dst->fn_sig_tu_gen = 0;
	dst->fn_sig_tag_gen = 0;
	dst->preamble_tag_clone = 0;
	dst->replace = NULL;
	dst->pseudo = NULL;
	dst->cleanup_scope = NULL;
	dst->aux = NULL;
}

static void clone_local_symbol(struct symbol *dst, const struct symbol *src)
{
	clone_symbol_fields(dst, src);
	dst->type_accessed_syms = dup_symbol_list(src->type_accessed_syms);
	dst->bb_target = NULL;
}

static struct symbol_list **current_preamble_locals;

static struct symbol *find_mapped_symbol(struct symbol_list *keys,
					 struct symbol_list *vals,
					 const struct symbol *key);

static bool is_ctx_dep_block_extern(struct symbol *sym)
{
	return sym && !toplevel(sym->scope) &&
	       (sym->ctype.modifiers & MOD_EXTERN) &&
	       !(sym->ctype.modifiers & (MOD_STATIC | MOD_TOPLEVEL | MOD_INLINE)) &&
	       (sym->context_dependent || type_is_context_dependent(sym));
}

static struct symbol *copy_symbol(struct position pos, struct symbol *sym)
{
	if (!sym)
		return sym;
	if (suppress_errors && sym->replace)
		return sym->replace;
	if (sym->replace && is_ctx_dep_block_extern(sym))
		return sym->replace;
	if (!copy_allow_unreplaced && !suppress_errors &&
	    (sym->ctype.modifiers & (MOD_STATIC | MOD_TLS)) &&
	    in_preamble(sym) && static_cl_tu_gen == input_stream_tu_gen) {
		struct symbol *mapped = find_mapped_symbol(static_cl_orig,
							   static_cl_clone, sym);
		if (mapped)
			return mapped;
	}
	if ((sym->ctype.modifiers & (MOD_STATIC | MOD_EXTERN | MOD_TOPLEVEL | MOD_INLINE)) ||
	    (sym->ctype.base_type && sym->ctype.base_type->type == SYM_FN))
		return sym;
	if (!sym->replace) {
		if (!copy_allow_unreplaced && !copy_suppress_unreplaced_warn)
			warning(pos, "unreplaced symbol '%s'", show_ident(sym->ident));
		return sym;
	}
	return sym->replace;
}

static bool preamble_tag_dep_changed(struct symbol *orig,
				     unsigned int since_gen);

struct preamble_tag_cache_entry {
	struct symbol *orig;
	struct symbol *clone;
	unsigned int tu_gen;
	unsigned int tag_gen;
};

static struct preamble_tag_cache_entry *preamble_tag_cache;
static size_t preamble_tag_cache_nr;
static size_t preamble_tag_cache_cap;
static unsigned int preamble_tag_cache_tu_gen = ~0U;

struct tu0_enum_snapshot_entry {
	struct symbol *orig;
	struct symbol *snap;
};

static struct tu0_enum_snapshot_entry *tu0_enum_snapshots;
static size_t tu0_enum_snapshots_nr;
static size_t tu0_enum_snapshots_cap;

static void record_tu0_enum_snapshot(struct symbol *orig, struct symbol *snap)
{
	if (tu0_enum_snapshots_nr == tu0_enum_snapshots_cap) {
		size_t ncap = tu0_enum_snapshots_cap ?
			      tu0_enum_snapshots_cap * 2 : 8;

		if (ncap <= tu0_enum_snapshots_cap ||
		    ncap > SIZE_MAX / sizeof(*tu0_enum_snapshots))
			die("out of memory");
		tu0_enum_snapshots = realloc(tu0_enum_snapshots,
					     ncap * sizeof(*tu0_enum_snapshots));
		if (!tu0_enum_snapshots)
			die("out of memory");
		tu0_enum_snapshots_cap = ncap;
	}
	tu0_enum_snapshots[tu0_enum_snapshots_nr++] =
		(struct tu0_enum_snapshot_entry){
			.orig = orig,
			.snap = snap,
		};
}

static struct symbol *get_tu0_enum_snapshot(struct symbol *orig)
{
	struct symbol *snap;
	size_t i;

	if (!orig || orig->type != SYM_ENUM || !in_preamble(orig) ||
	    orig->defined || !orig->fixed_type)
		return orig;
	for (i = 0; i < tu0_enum_snapshots_nr; i++) {
		if (tu0_enum_snapshots[i].orig == orig)
			return tu0_enum_snapshots[i].snap;
	}
	snap = alloc_symbol(orig->pos, SYM_ENUM);
	clone_symbol_fields(snap, orig);
	snap->tag_origin = orig->tag_origin ? orig->tag_origin : orig;
	snap->type_accessed_syms = dup_symbol_list(orig->type_accessed_syms);
	snap->examined = 0;
	snap->examined_once = 0;
	snap->needs_reexam = 0;
	record_tu0_enum_snapshot(orig, snap);
	return snap;
}

static unsigned int copy_type_replace_hits;

static bool is_fn_local_tag(struct symbol *type);
static enum ast_walk_action tag_clone_type_cb(struct ast_walker *w,
					      struct symbol *s, int depth)
{
	if (!sym_visit_insert(w->data, s))
		return AST_WALK_SKIP;

	switch (s->type) {
	case SYM_BASETYPE:
		return AST_WALK_SKIP;
	case SYM_STRUCT:
	case SYM_UNION:
	case SYM_ENUM:
	case SYM_RESTRICT:
	case SYM_FOULED:
		if (!s->preamble_tag_clone)
			return AST_WALK_SKIP;
		return s->examined ? AST_WALK_STOP : AST_WALK_CONTINUE;
	case SYM_NODE:
		if (s->preamble_tag_clone &&
		    (s->examined || s->typeof_resolved ||
		     s->typeof_unqual_resolved))
			return AST_WALK_STOP;
		return AST_WALK_CONTINUE;
	case SYM_ARRAY:
		return (s->preamble_tag_clone && s->examined) ?
			AST_WALK_STOP : AST_WALK_CONTINUE;
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		if (s->preamble_tag_clone && s->examined)
			return AST_WALK_STOP;
		if (s->initializer)
			return ast_walk_expr(w, s->initializer, depth + 1) == AST_WALK_STOP ?
				AST_WALK_STOP : AST_WALK_SKIP;
		return AST_WALK_CONTINUE;
	default:
		return AST_WALK_CONTINUE;
	}
}

static enum ast_walk_action tag_clone_expr_cb(struct ast_walker *w,
					      struct expression *expr,
					      int depth)
{
	if (expr->type == EXPR_SYMBOL) {
		struct symbol *s = expr->symbol;

		if (!s)
			return AST_WALK_SKIP;
		if (ast_walk_type(w, s, depth + 1) == AST_WALK_STOP)
			return AST_WALK_STOP;
		if ((!s->ident || is_fn_local_tag(s)) &&
		    (ast_walk_expr(w, s->initializer, depth + 1) == AST_WALK_STOP ||
		     ast_walk_expr(w, s->raw_initializer, depth + 1) == AST_WALK_STOP))
			return AST_WALK_STOP;
		return AST_WALK_SKIP;
	}
	return AST_WALK_CONTINUE;
}

static enum ast_walk_action tag_clone_stmt_cb(struct ast_walker *w,
					      struct statement *stmt,
					      int depth)
{
	if (stmt->type == STMT_COMPOUND &&
	    ast_walk_type(w, stmt->ret, depth + 1) == AST_WALK_STOP)
		return AST_WALK_STOP;
	return AST_WALK_CONTINUE;
}

static bool preamble_tag_clone_examined_rec(struct symbol *s,
					    struct sym_visit_set *vis,
					    int depth)
{
	struct ast_walker w = {
		.expr = tag_clone_expr_cb,
		.stmt = tag_clone_stmt_cb,
		.type = tag_clone_type_cb,
		.flags = AST_WALK_RAW_ARGS | AST_WALK_SYM_RAW_INIT |
			 AST_WALK_DECAYED_ARRAY | AST_WALK_TYPE_EXPRS,
		.max_depth = 64,
		.data = vis,
	};

	return ast_walk_type(&w, s, depth) == AST_WALK_STOP &&
	       !w.hit_max_depth;
}

static bool preamble_tag_clone_examined(struct symbol *clone)
{
	struct sym_visit_set vis;
	bool res;

	if (!clone)
		return false;
	sym_visit_init(&vis);
	res = preamble_tag_clone_examined_rec(clone, &vis, 0);
	sym_visit_free(&vis);
	return res;
}

static struct symbol *find_preamble_tag_clone(struct symbol *orig)
{
	size_t i;

	if (preamble_tag_cache_tu_gen != input_stream_tu_gen) {
		preamble_tag_cache_nr = 0;
		preamble_tag_cache_tu_gen = input_stream_tu_gen;
		return NULL;
	}
	for (i = 0; i < preamble_tag_cache_nr; i++) {
		if ((preamble_tag_cache[i].orig == orig ||
		     preamble_tag_cache[i].clone == orig) &&
		    preamble_tag_cache[i].tu_gen == input_stream_tu_gen) {
			struct symbol *c = preamble_tag_cache[i].clone;
			struct symbol *o = preamble_tag_cache[i].orig;

			if (preamble_tag_cache[i].tag_gen == tag_def_gen) {
				if (o && c) {
					c->designated_init |= o->designated_init;
					c->transparent_union |= o->transparent_union;
				}
				return c;
			}
			if (!preamble_tag_dep_changed(o,
						      preamble_tag_cache[i].tag_gen) ||
			    !preamble_tag_clone_examined(c)) {
				preamble_tag_cache[i].tag_gen = tag_def_gen;
				if (o && c) {
					c->designated_init |= o->designated_init;
					c->transparent_union |= o->transparent_union;
				}
				return c;
			}
			preamble_tag_cache[i] =
				preamble_tag_cache[--preamble_tag_cache_nr];
			return NULL;
		}
	}
	return NULL;
}

struct symbol *find_preamble_tag_orig(struct symbol *clone)
{
	size_t i;

	if (!clone || preamble_tag_cache_tu_gen != input_stream_tu_gen)
		return NULL;
	for (i = 0; i < preamble_tag_cache_nr; i++) {
		if (preamble_tag_cache[i].clone == clone &&
		    preamble_tag_cache[i].tu_gen == input_stream_tu_gen)
			return preamble_tag_cache[i].orig;
	}
	return NULL;
}

bool preamble_tag_clone_up_to_date(struct symbol *orig)
{
	size_t i;

	if (!orig || preamble_tag_cache_tu_gen != input_stream_tu_gen)
		return false;
	for (i = 0; i < preamble_tag_cache_nr; i++) {
		if ((preamble_tag_cache[i].orig == orig ||
		     preamble_tag_cache[i].clone == orig) &&
		    preamble_tag_cache[i].tu_gen == input_stream_tu_gen) {
			struct symbol *o = preamble_tag_cache[i].orig;

			return preamble_tag_cache[i].tag_gen == tag_def_gen ||
			       !preamble_tag_dep_changed(o,
							 preamble_tag_cache[i].tag_gen);
		}
	}
	return false;
}

void sync_preamble_tag_clone_attr(struct symbol *orig)
{
	size_t i;

	if (!orig || preamble_tag_cache_tu_gen != input_stream_tu_gen)
		return;
	for (i = 0; i < preamble_tag_cache_nr; i++) {
		if ((preamble_tag_cache[i].orig == orig ||
		     preamble_tag_cache[i].clone == orig) &&
		    preamble_tag_cache[i].tu_gen == input_stream_tu_gen) {
			struct symbol *c = preamble_tag_cache[i].clone;
			struct symbol *o = preamble_tag_cache[i].orig;

			if (o && c) {
				c->designated_init |= o->designated_init;
				c->transparent_union |= o->transparent_union;
			}
			preamble_tag_cache[i].tag_gen = tag_def_gen;
			return;
		}
	}
}

static void record_preamble_tag_clone(struct symbol *orig, struct symbol *clone)
{
	if (clone)
		clone->preamble_tag_clone = 1;
	if (preamble_tag_cache_tu_gen != input_stream_tu_gen) {
		preamble_tag_cache_nr = 0;
		preamble_tag_cache_tu_gen = input_stream_tu_gen;
	}
	if (preamble_tag_cache_nr == preamble_tag_cache_cap) {
		size_t new_cap = preamble_tag_cache_cap ?
				 preamble_tag_cache_cap * 2 : 16;

		if (new_cap <= preamble_tag_cache_cap ||
		    new_cap > SIZE_MAX / sizeof(*preamble_tag_cache))
			die("out of memory");
		preamble_tag_cache = realloc(preamble_tag_cache,
					     new_cap * sizeof(*preamble_tag_cache));
		if (!preamble_tag_cache)
			die("out of memory");
		preamble_tag_cache_cap = new_cap;
	}
	preamble_tag_cache[preamble_tag_cache_nr++] =
		(struct preamble_tag_cache_entry){
			.orig = orig,
			.clone = clone,
			.tu_gen = input_stream_tu_gen,
			.tag_gen = tag_def_gen,
		};
}

static struct symbol *copy_type(struct symbol *type);

static struct symbol_list *copy_vla_freezes(struct symbol_list *src)
{
	struct symbol_list *dst = NULL;
	struct symbol *sym;

	FOR_EACH_PTR(src, sym) {
		struct symbol *c;

		if (sym->ctype.modifiers &
		    (MOD_STATIC | MOD_EXTERN | MOD_TOPLEVEL | MOD_INLINE)) {
			c = sym;
		} else if (sym->type != SYM_NODE) {
			/*
			 * Tags and derived types must be frozen themselves
			 * rather than a detached copy. copy_type() only
			 * returns a different symbol for function-local tags
			 * that are cloned for this copy.
			 */
			c = copy_type(sym);
		} else if (sym->replace) {
			c = sym->replace;
		} else {
			c = alloc_symbol(sym->pos, sym->type);
			clone_symbol_fields(c, sym);
			c->type_accessed_syms =
				dup_symbol_list(sym->type_accessed_syms);
			c->ctype.base_type = copy_type(sym->ctype.base_type);
		}
		add_symbol(&dst, c);
	} END_FOR_EACH_PTR(sym);
	return dst;
}

static bool is_fn_local_tag(struct symbol *type)
{
	struct scope *s;

	if (!current_copy_fn_scope || !type || !type->scope)
		return false;
	for (s = type->scope; s && s != s->next; s = s->next) {
		if (s->is_func_scope)
			return s == current_copy_fn_scope;
	}
	return false;
}

static bool is_unreplaced_local_decl(const struct symbol *s)
{
	return (s->ctype.modifiers &
		(MOD_STATIC | MOD_EXTERN | MOD_TOPLEVEL | MOD_INLINE)) ||
	       (s->ctype.base_type && s->ctype.base_type->type == SYM_FN);
}

static void pin_local_tags(struct symbol *type, int depth,
			   struct sym_visit_set *visited);
static enum ast_walk_action pin_local_tags_type_cb(struct ast_walker *w,
						   struct symbol *type,
						   int depth)
{
	switch (type->type) {
	case SYM_NODE:
		if (!sym_visit_insert(w->data, type))
			return AST_WALK_SKIP;
		if (type->ctype.base_type == &autotype_ctype || type->c23_auto)
			ast_walk_expr(w, type->initializer, depth + 1);
		if (is_fn_local_tag(type) && type->ctype.base_type &&
		    type->ctype.base_type->type == SYM_FN) {
			ast_walk_stmt(w, type->ctype.base_type->stmt,
				      depth + 1);
			ast_walk_stmt(w, type->ctype.base_type->inline_stmt,
				      depth + 1);
		}
		return AST_WALK_CONTINUE;
	case SYM_RESTRICT:
		if (is_fn_local_tag(type) && !type->replace) {
			type->replace = type;
			add_symbol(&current_copied_types, type);
		}
		return AST_WALK_CONTINUE;
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
	case SYM_FN:
		return sym_visit_insert(w->data, type) ?
			AST_WALK_CONTINUE : AST_WALK_SKIP;
	case SYM_STRUCT:
	case SYM_UNION:
		if (is_fn_local_tag(type) && !type->replace) {
			type->replace = type;
			add_symbol(&current_copied_types, type);
			return AST_WALK_CONTINUE;
		}
		return AST_WALK_SKIP;
	case SYM_ENUM:
		return AST_WALK_SKIP;
	default:
		return AST_WALK_CONTINUE;
	}
}

static enum ast_walk_action pin_local_tags_expr_cb(struct ast_walker *w,
						   struct expression *expr,
						   int depth)
{
	if (expr->type == EXPR_SYMBOL) {
		if (expr->symbol) {
			ast_walk_type(w, expr->symbol, depth + 1);
			if (expr->symbol->ctype.base_type == &autotype_ctype ||
			    expr->symbol->c23_auto)
				ast_walk_expr(w, expr->symbol->initializer,
					      depth + 1);
		}
		return AST_WALK_SKIP;
	}
	return AST_WALK_CONTINUE;
}

static void pin_local_tags_expr(struct expression *expr, int depth,
				struct sym_visit_set *visited)
{
	struct ast_walker w = {
		.expr = pin_local_tags_expr_cb,
		.type = pin_local_tags_type_cb,
		.flags = AST_WALK_RAW_ARGS | AST_WALK_SYM_CLEANUP |
			 AST_WALK_DEFERRED | AST_WALK_DECAYED_ARRAY |
			 AST_WALK_TYPE_EXPRS,
		.max_depth = 64,
		.data = visited,
	};

	ast_walk_expr(&w, expr, depth);
}

static void pin_local_tags(struct symbol *type, int depth,
			   struct sym_visit_set *visited)
{
	struct ast_walker w = {
		.expr = pin_local_tags_expr_cb,
		.type = pin_local_tags_type_cb,
		.flags = AST_WALK_RAW_ARGS | AST_WALK_SYM_CLEANUP |
			 AST_WALK_DEFERRED | AST_WALK_DECAYED_ARRAY |
			 AST_WALK_TYPE_EXPRS,
		.max_depth = 64,
		.data = visited,
	};

	ast_walk_type(&w, type, depth);
}

struct typeof_tu_ctx {
	bool check_tu_types;
	bool check_reexam;
	bool check_has_attr;
	bool check_only_changed;
	bool follow_callees;
	bool skip_fixed_enum;
	bool in_has_attr;
	unsigned int since_tag_gen;
	struct sym_visit_set vis;
	struct sym_visit_set has_attr_vis;
	struct sym_visit_set call_vis;
};

static bool sym_uses_typeof_rec(struct symbol *type, int depth,
				struct typeof_tu_ctx *ctx);
static bool stmt_uses_typeof_rec(struct statement *stmt, int depth,
				 struct typeof_tu_ctx *ctx);

static enum ast_walk_action typeof_type_cb(struct ast_walker *w,
					   struct symbol *type, int depth)
{
	struct typeof_tu_ctx *ctx = w->data;

	if (!sym_visit_insert(ctx->in_has_attr ? &ctx->has_attr_vis : &ctx->vis,
			      type))
		return AST_WALK_SKIP;
	if (ctx->check_tu_types && type->tu_collapsed_restrict)
		return AST_WALK_STOP;
	if (ctx->check_tu_types && !ctx->check_only_changed &&
	    (type == &autotype_ctype ||
	     (ctx->check_reexam && type->needs_reexam) ||
	     type->typeof_resolved || type->typeof_target ||
	     ast_walk_expr(w, type->raw_type_expr, depth + 1) == AST_WALK_STOP))
		return AST_WALK_STOP;
	if (ctx->follow_callees &&
	    ast_walk_expr(w, type->raw_type_expr, depth + 1) == AST_WALK_STOP)
		return AST_WALK_STOP;
	switch (type->type) {
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		if (!ctx->check_only_changed)
			return AST_WALK_STOP;
		if (type->initializer)
			return ast_walk_expr(w, type->initializer, depth + 1) == AST_WALK_STOP ?
				AST_WALK_STOP : AST_WALK_SKIP;
		return AST_WALK_CONTINUE;
	case SYM_STRUCT:
	case SYM_UNION:
		if (ctx->check_tu_types &&
		    ((!ctx->check_only_changed && !type->defined) ||
		     type->defined_gen > ctx->since_tag_gen ||
		     (ctx->in_has_attr && type->attr_gen > ctx->since_tag_gen)))
			return AST_WALK_STOP;
		return AST_WALK_CONTINUE;
	case SYM_ENUM:
		if (ctx->check_tu_types &&
		    ((!ctx->check_only_changed && !type->defined &&
		      !(ctx->skip_fixed_enum && type->fixed_type)) ||
		     type->defined_gen > ctx->since_tag_gen ||
		     (ctx->in_has_attr && type->attr_gen > ctx->since_tag_gen)))
			return AST_WALK_STOP;
		return AST_WALK_CONTINUE;
	default:
		return AST_WALK_CONTINUE;
	}
}

static enum ast_walk_action typeof_expr_cb(struct ast_walker *w,
					   struct expression *expr, int depth)
{
	struct typeof_tu_ctx *ctx = w->data;

	switch (expr->type) {
	case EXPR_VALUE:
		return ast_walk_type(w, expr->ctype, depth + 1) == AST_WALK_STOP ?
			AST_WALK_STOP : AST_WALK_SKIP;
	case EXPR_SYMBOL: {
		struct symbol *s = expr->symbol;

		if (!s)
			return AST_WALK_SKIP;
		if (!s->ident || is_fn_local_tag(s)) {
			if (!sym_visit_insert(&ctx->vis, s))
				return AST_WALK_SKIP;
			if (ast_walk_type(w, s->ctype.base_type, depth + 1) == AST_WALK_STOP ||
			    ast_walk_expr(w, s->initializer, depth + 1) == AST_WALK_STOP ||
			    ast_walk_expr(w, s->raw_initializer, depth + 1) == AST_WALK_STOP)
				return AST_WALK_STOP;
			return AST_WALK_SKIP;
		}
		if (ctx->check_only_changed) {
			struct symbol *def = current_tu_definition(s);

			if (!in_preamble(s) ||
			    s->defined_gen > ctx->since_tag_gen ||
			    (def && (!in_preamble(def) ||
				     def->defined_gen > ctx->since_tag_gen)))
				return AST_WALK_STOP;
		}
		if (ctx->check_tu_types || ctx->follow_callees) {
			struct symbol *prev;

			if (ast_walk_type(w, s->ctype.base_type, depth + 1) == AST_WALK_STOP ||
			    (s->preamble_raw_fn &&
			     ast_walk_type(w, s->preamble_raw_fn, depth + 1) == AST_WALK_STOP))
				return AST_WALK_STOP;
			for (prev = s->visible_same; prev;
			     prev = prev->visible_same) {
				if (!in_preamble(prev))
					continue;
				if (ast_walk_type(w, prev->ctype.base_type, depth + 1) == AST_WALK_STOP ||
				    (prev->preamble_raw_fn &&
				     ast_walk_type(w, prev->preamble_raw_fn, depth + 1) == AST_WALK_STOP))
					return AST_WALK_STOP;
			}
		}
		return AST_WALK_SKIP;
	}
	case EXPR_CALL:
		if (ast_walk_expr(w, expr->fn, depth + 1) == AST_WALK_STOP)
			return AST_WALK_STOP;
		if ((ctx->check_tu_types || ctx->follow_callees) && expr->fn) {
			struct expression *fn_expr = expr->fn;
			struct symbol *callee = NULL;

			while (fn_expr && fn_expr->type == EXPR_PREOP &&
			       (fn_expr->op == '*' || fn_expr->op == '&' ||
				fn_expr->op == '('))
				fn_expr = fn_expr->unop;
			if (fn_expr && fn_expr->type == EXPR_SYMBOL)
				callee = fn_expr->symbol;
			if (callee) {
				struct symbol *def = current_tu_definition(callee);
				struct symbol *target =
					(def && def->ctype.base_type &&
					 def->ctype.base_type->type == SYM_FN &&
					 def->ctype.base_type->inline_stmt) ?
					def : callee;

				if (sym_visit_insert(&ctx->call_vis, target)) {
					struct symbol *cfn = target->ctype.base_type;

					if (ast_walk_type(w, callee, depth + 1) == AST_WALK_STOP ||
					    (callee->preamble_raw_fn &&
					     ast_walk_type(w, callee->preamble_raw_fn, depth + 1) == AST_WALK_STOP) ||
					    (target != callee &&
					     (ast_walk_type(w, target, depth + 1) == AST_WALK_STOP ||
					      (target->preamble_raw_fn &&
					       ast_walk_type(w, target->preamble_raw_fn, depth + 1) == AST_WALK_STOP))) ||
					    (cfn && cfn->type == SYM_FN &&
					     cfn->inline_stmt &&
					     ast_walk_stmt(w, cfn->inline_stmt,
							   depth + 1) == AST_WALK_STOP))
						return AST_WALK_STOP;
				}
			}
		}
		{
			struct expression *e;

			FOR_EACH_PTR(expr->args, e) {
				if (ast_walk_expr(w, e, depth + 1) == AST_WALK_STOP)
					return AST_WALK_STOP;
			} END_FOR_EACH_PTR(e);
			FOR_EACH_PTR(expr->raw_args, e) {
				if (ast_walk_expr(w, e, depth + 1) == AST_WALK_STOP)
					return AST_WALK_STOP;
			} END_FOR_EACH_PTR(e);
		}
		return AST_WALK_SKIP;
	case EXPR_GENERIC:
		if (ctx->check_tu_types && !ctx->check_only_changed)
			return AST_WALK_STOP;
		return AST_WALK_CONTINUE;
	case EXPR_HAS_ATTRIBUTE: {
		bool saved_ha = ctx->in_has_attr;
		enum ast_walk_action res;

		if ((ctx->check_tu_types && !ctx->check_only_changed) ||
		    ctx->check_has_attr)
			return AST_WALK_STOP;
		ctx->in_has_attr = true;
		res = ast_walk_expr(w, expr->has_attr_expr, depth + 1);
		if (res != AST_WALK_STOP && !expr->has_attr_decl &&
		    ast_walk_type(w, expr->has_attr_sym, depth + 1) == AST_WALK_STOP)
			res = AST_WALK_STOP;
		ctx->in_has_attr = saved_ha;
		return res == AST_WALK_STOP ? AST_WALK_STOP : AST_WALK_SKIP;
	}
	default:
		return AST_WALK_CONTINUE;
	}
}

#define TYPEOF_WALK_FLAGS (AST_WALK_RAW_ARGS | AST_WALK_SYM_RAW_INIT | \
			   AST_WALK_SYM_CLEANUP | AST_WALK_SKIP_CTYPE | \
			   AST_WALK_DECAYED_ARRAY | AST_WALK_TYPEDEF_SOURCE | \
			   AST_WALK_TYPE_EXPRS)

static bool expr_uses_typeof_rec(struct expression *expr, int depth,
				 struct typeof_tu_ctx *ctx)
{
	struct ast_walker w = {
		.expr = typeof_expr_cb,
		.type = typeof_type_cb,
		.flags = TYPEOF_WALK_FLAGS,
		.max_depth = 64,
		.data = ctx,
	};

	return ast_walk_expr(&w, expr, depth) == AST_WALK_STOP &&
	       !w.hit_max_depth;
}

static bool sym_uses_typeof_rec(struct symbol *type, int depth,
				struct typeof_tu_ctx *ctx)
{
	struct ast_walker w = {
		.expr = typeof_expr_cb,
		.type = typeof_type_cb,
		.flags = TYPEOF_WALK_FLAGS,
		.max_depth = 64,
		.data = ctx,
	};

	return ast_walk_type(&w, type, depth) == AST_WALK_STOP &&
	       !w.hit_max_depth;
}

static bool stmt_uses_typeof_rec(struct statement *stmt, int depth,
				 struct typeof_tu_ctx *ctx)
{
	struct ast_walker w = {
		.expr = typeof_expr_cb,
		.type = typeof_type_cb,
		.flags = TYPEOF_WALK_FLAGS,
		.max_depth = 64,
		.data = ctx,
	};

	return ast_walk_stmt(&w, stmt, depth) == AST_WALK_STOP &&
	       !w.hit_max_depth;
}

bool fn_inline_uses_tu_types(struct symbol *sym, unsigned int since_tag_gen)
{
	struct symbol *fn = sym ? sym->ctype.base_type : NULL;
	struct typeof_tu_ctx ctx = {
		.check_tu_types = true,
		.check_reexam = true,
		.check_has_attr = true,
		.since_tag_gen = since_tag_gen,
	};
	bool res;

	if (!fn || fn->type != SYM_FN || !fn->inline_stmt)
		return false;
	sym_visit_init(&ctx.vis);
	sym_visit_init(&ctx.has_attr_vis);
	sym_visit_init(&ctx.call_vis);
	res = sym_uses_typeof_rec(fn, 0, &ctx) ||
	      (sym->preamble_raw_fn && sym->preamble_raw_fn != fn &&
	       sym_uses_typeof_rec(sym->preamble_raw_fn, 0, &ctx)) ||
	      stmt_uses_typeof_rec(fn->inline_stmt, 0, &ctx);
	if (!res) {
		const struct symbol *prev;

		for (prev = sym->visible_same; prev; prev = prev->visible_same) {
			struct symbol *pfn;

			if (!in_preamble(prev))
				continue;
			pfn = prev->preamble_raw_fn ? prev->preamble_raw_fn :
			      prev->ctype.base_type;
			if (pfn && sym_uses_typeof_rec(pfn, 0, &ctx)) {
				res = true;
				break;
			}
		}
	}
	sym_visit_free(&ctx.call_vis);
	sym_visit_free(&ctx.has_attr_vis);
	sym_visit_free(&ctx.vis);
	return res;
}

static void pin_unreplaced_in_stmt(struct statement *stmt, int depth,
				   struct sym_visit_set *scan_visited,
				   struct sym_visit_set *pin_visited,
				   struct symbol_list **preamble_cls);
static void pin_unreplaced_in_expr(struct expression *expr, int depth,
				   struct sym_visit_set *scan_visited,
				   struct sym_visit_set *pin_visited,
				   struct symbol_list **preamble_cls);

static bool is_preamble_typeof_static(struct symbol *s)
{
	struct typeof_tu_ctx ctx = {
		.check_tu_types = true,
		.check_has_attr = true,
		.follow_callees = true,
		.skip_fixed_enum = true,
		.since_tag_gen = preamble_tag_def_gen,
	};
	bool res;

	if (copy_allow_unreplaced || !s || !s->ident || !in_preamble(s) ||
	    !is_fn_local_tag(s))
		return false;
	if (!(s->ctype.modifiers & (MOD_STATIC | MOD_TLS)) ||
	    (s->ctype.modifiers & (MOD_EXTERN | MOD_TOPLEVEL | MOD_INLINE)) ||
	    (s->ctype.base_type && s->ctype.base_type->type == SYM_FN))
		return false;
	sym_visit_init(&ctx.vis);
	sym_visit_init(&ctx.has_attr_vis);
	sym_visit_init(&ctx.call_vis);
	res = sym_uses_typeof_rec(s->ctype.base_type, 0, &ctx) ||
	      expr_uses_typeof_rec(s->initializer, 0, &ctx) ||
	      expr_uses_typeof_rec(s->raw_initializer, 0, &ctx);
	sym_visit_free(&ctx.call_vis);
	sym_visit_free(&ctx.has_attr_vis);
	sym_visit_free(&ctx.vis);
	return res;
}

static void pin_unreplaced_in_type(struct symbol *type, int depth,
				   struct sym_visit_set *scan_visited,
				   struct sym_visit_set *pin_visited,
				   struct symbol_list **preamble_cls);

static void record_preamble_typeof_static(struct symbol *s,
					  int depth,
					  struct sym_visit_set *scan_visited,
					  struct sym_visit_set *pin_visited,
					  struct symbol_list **preamble_cls)
{
	if (!sym_visit_insert(scan_visited, s))
		return;
	if (current_preamble_locals &&
	    !lookup_ptr_list_entry((struct ptr_list *)*current_preamble_locals, s))
		add_symbol(current_preamble_locals, s);
	pin_unreplaced_in_type(s->ctype.base_type, depth + 1, scan_visited,
			       pin_visited, preamble_cls);
	pin_unreplaced_in_expr(s->initializer, depth + 1, scan_visited,
			       pin_visited, preamble_cls);
	pin_unreplaced_in_expr(s->raw_initializer, depth + 1, scan_visited,
			       pin_visited, preamble_cls);
}

struct pin_unreplaced_ctx {
	struct sym_visit_set *scan_visited;
	struct sym_visit_set *pin_visited;
	struct symbol_list **preamble_cls;
};

static enum ast_walk_action pin_unreplaced_type_cb(struct ast_walker *w,
						   struct symbol *type,
						   int depth)
{
	struct pin_unreplaced_ctx *ctx = w->data;

	if (!sym_visit_insert(ctx->scan_visited, type))
		return AST_WALK_SKIP;
	switch (type->type) {
	case SYM_STRUCT:
	case SYM_UNION:
		return is_fn_local_tag(type) ?
			AST_WALK_CONTINUE : AST_WALK_SKIP;
	case SYM_ENUM:
		return AST_WALK_SKIP;
	default:
		return AST_WALK_CONTINUE;
	}
}

static enum ast_walk_action pin_unreplaced_expr_cb(struct ast_walker *w,
						   struct expression *expr,
						   int depth)
{
	struct pin_unreplaced_ctx *ctx = w->data;

	switch (expr->type) {
	case EXPR_SYMBOL:
		if (expr->symbol && is_preamble_typeof_static(expr->symbol)) {
			record_preamble_typeof_static(expr->symbol, depth,
						      ctx->scan_visited,
						      ctx->pin_visited,
						      ctx->preamble_cls);
		} else if (expr->symbol && is_unreplaced_local_decl(expr->symbol) &&
			   is_fn_local_tag(expr->symbol)) {
			if (!sym_visit_insert(ctx->scan_visited, expr->symbol))
				return AST_WALK_SKIP;
			pin_local_tags(expr->symbol, 0, ctx->pin_visited);
			pin_local_tags_expr(expr->symbol->initializer, 0,
					    ctx->pin_visited);
		} else if (expr->symbol && !expr->symbol->ident &&
			   expr->symbol->initializer) {
			if (!sym_visit_insert(ctx->scan_visited, expr->symbol))
				return AST_WALK_SKIP;
			if (expr->symbol->ctype.modifiers &
			    (MOD_STATIC | MOD_TLS | MOD_EXTERN | MOD_TOPLEVEL)) {
				if (in_preamble(expr->symbol)) {
					if (ctx->preamble_cls)
						add_symbol(ctx->preamble_cls,
							   expr->symbol);
					ast_walk_expr(w, expr->symbol->initializer,
						      depth + 1);
					ast_walk_expr(w, expr->symbol->raw_initializer,
						      depth + 1);
				} else {
					pin_local_tags(expr->symbol, 0,
						       ctx->pin_visited);
					pin_local_tags_expr(expr->symbol->initializer,
							    0, ctx->pin_visited);
				}
			} else {
				ast_walk_type(w, expr->symbol->ctype.base_type,
					      depth + 1);
				ast_walk_expr(w, expr->symbol->initializer,
					      depth + 1);
				ast_walk_expr(w, expr->symbol->raw_initializer,
					      depth + 1);
			}
		}
		return AST_WALK_SKIP;
	case EXPR_CAST:
		if (expr->cast_expression &&
		    expr->cast_expression->type == EXPR_INITIALIZER &&
		    expr->cast_type &&
		    (expr->cast_type->ctype.modifiers & (MOD_STATIC | MOD_TLS))) {
			if (in_preamble(expr->cast_type)) {
				if (ctx->preamble_cls)
					add_symbol(ctx->preamble_cls,
						   expr->cast_type);
				ast_walk_expr(w, expr->cast_expression,
					      depth + 1);
			} else {
				pin_local_tags(expr->cast_type, 0,
					       ctx->pin_visited);
				pin_local_tags_expr(expr->cast_expression, 0,
						    ctx->pin_visited);
			}
			return AST_WALK_SKIP;
		}
		return AST_WALK_CONTINUE;
	default:
		return AST_WALK_CONTINUE;
	}
}

static void pin_unreplaced_sym_list(struct ast_walker *w,
				    struct symbol_list *list, int depth)
{
	struct pin_unreplaced_ctx *ctx = w->data;
	struct symbol *s;

	FOR_EACH_PTR(list, s) {
		if (is_preamble_typeof_static(s)) {
			record_preamble_typeof_static(s, depth,
						      ctx->scan_visited,
						      ctx->pin_visited,
						      ctx->preamble_cls);
		} else if (is_unreplaced_local_decl(s)) {
			pin_local_tags(s, 0, ctx->pin_visited);
			pin_local_tags_expr(s->initializer, 0, ctx->pin_visited);
		} else {
			ast_walk_type(w, s->ctype.base_type, depth + 1);
			ast_walk_expr(w, s->initializer, depth + 1);
			ast_walk_expr(w, s->cleanup, depth + 1);
		}
	} END_FOR_EACH_PTR(s);
}

static enum ast_walk_action pin_unreplaced_stmt_cb(struct ast_walker *w,
						   struct statement *stmt,
						   int depth)
{
	struct symbol *s;

	switch (stmt->type) {
	case STMT_DECLARATION:
		pin_unreplaced_sym_list(w, stmt->declaration, depth);
		FOR_EACH_PTR(stmt->deferred_checks, s) {
			ast_walk_type(w, s, depth + 1);
		} END_FOR_EACH_PTR(s);
		FOR_EACH_PTR(stmt->deferred_member_checks, s) {
			ast_walk_type(w, s, depth + 1);
		} END_FOR_EACH_PTR(s);
		return AST_WALK_SKIP;
	case STMT_ITERATOR:
		pin_unreplaced_sym_list(w, stmt->iterator_syms, depth);
		ast_walk_stmt(w, stmt->iterator_pre_statement, depth + 1);
		ast_walk_expr(w, stmt->iterator_pre_condition, depth + 1);
		ast_walk_stmt(w, stmt->iterator_statement, depth + 1);
		ast_walk_stmt(w, stmt->iterator_post_statement, depth + 1);
		ast_walk_expr(w, stmt->iterator_post_condition, depth + 1);
		return AST_WALK_SKIP;
	default:
		return AST_WALK_CONTINUE;
	}
}

#define PIN_UNREPLACED_FLAGS (AST_WALK_RAW_ARGS | AST_WALK_SKIP_CTYPE | \
			      AST_WALK_DECAYED_ARRAY | AST_WALK_TYPE_EXPRS)

static void pin_unreplaced_in_type(struct symbol *type, int depth,
				   struct sym_visit_set *scan_visited,
				   struct sym_visit_set *pin_visited,
				   struct symbol_list **preamble_cls)
{
	struct pin_unreplaced_ctx ctx = {
		.scan_visited = scan_visited,
		.pin_visited = pin_visited,
		.preamble_cls = preamble_cls,
	};
	struct ast_walker w = {
		.expr = pin_unreplaced_expr_cb,
		.stmt = pin_unreplaced_stmt_cb,
		.type = pin_unreplaced_type_cb,
		.flags = PIN_UNREPLACED_FLAGS,
		.max_depth = 64,
		.data = &ctx,
	};

	ast_walk_type(&w, type, depth);
}

static void pin_unreplaced_in_expr(struct expression *expr, int depth,
				   struct sym_visit_set *scan_visited,
				   struct sym_visit_set *pin_visited,
				   struct symbol_list **preamble_cls)
{
	struct pin_unreplaced_ctx ctx = {
		.scan_visited = scan_visited,
		.pin_visited = pin_visited,
		.preamble_cls = preamble_cls,
	};
	struct ast_walker w = {
		.expr = pin_unreplaced_expr_cb,
		.stmt = pin_unreplaced_stmt_cb,
		.type = pin_unreplaced_type_cb,
		.flags = PIN_UNREPLACED_FLAGS,
		.max_depth = 64,
		.data = &ctx,
	};

	ast_walk_expr(&w, expr, depth);
}

static void pin_unreplaced_in_stmt(struct statement *stmt, int depth,
				   struct sym_visit_set *scan_visited,
				   struct sym_visit_set *pin_visited,
				   struct symbol_list **preamble_cls)
{
	struct pin_unreplaced_ctx ctx = {
		.scan_visited = scan_visited,
		.pin_visited = pin_visited,
		.preamble_cls = preamble_cls,
	};
	struct ast_walker w = {
		.expr = pin_unreplaced_expr_cb,
		.stmt = pin_unreplaced_stmt_cb,
		.type = pin_unreplaced_type_cb,
		.flags = PIN_UNREPLACED_FLAGS,
		.max_depth = 64,
		.data = &ctx,
	};

	ast_walk_stmt(&w, stmt, depth);
}

static struct symbol *tu_shared_static_obj(struct symbol *orig, bool is_cl);
static struct symbol *copy_decayed_array_type(struct symbol *old_decayed);

static void record_tu_copied_tags(int before)
{
	struct symbol *s;
	int idx = 0;

	FOR_EACH_PTR(current_copied_types, s) {
		if (idx++ < before)
			continue;
		if ((s->type == SYM_STRUCT || s->type == SYM_UNION ||
		     s->type == SYM_RESTRICT) &&
		    is_fn_local_tag(s) && s->replace && s->replace != s &&
		    !lookup_ptr_list_entry((struct ptr_list *)static_cl_tag_orig, s)) {
			add_symbol(&static_cl_tag_orig, s);
			add_symbol(&static_cl_tag_clone, s->replace);
		}
	} END_FOR_EACH_PTR(s);
}

static void pin_unreplaced_local_tags(struct symbol *outer_sym,
				      struct symbol *outer_fn)
{
	struct symbol_list *preamble_cls = NULL;
	struct symbol_list *preamble_locals = NULL;
	struct symbol_list **saved_preamble_locals = current_preamble_locals;
	struct sym_visit_set visited;
	struct sym_visit_set scan_visited;
	struct symbol *s;

	if (!current_copy_fn_scope)
		return;
	current_preamble_locals = &preamble_locals;
	sym_visit_init(&visited);
	sym_visit_init(&scan_visited);
	sym_visit_insert(&visited, outer_sym);
	sym_visit_insert(&visited, outer_fn);
	sym_visit_insert(&scan_visited, outer_sym);
	sym_visit_insert(&scan_visited, outer_fn);
	FOR_EACH_PTR(outer_sym->inline_symbol_list, s) {
		if (is_preamble_typeof_static(s)) {
			record_preamble_typeof_static(s, -1, &scan_visited,
						      &visited, &preamble_cls);
		} else if (is_unreplaced_local_decl(s)) {
			pin_local_tags(s, 0, &visited);
			pin_local_tags_expr(s->initializer, 0, &visited);
		} else {
			pin_unreplaced_in_type(s->ctype.base_type, 0,
					       &scan_visited, &visited,
					       &preamble_cls);
		}
	} END_FOR_EACH_PTR(s);
	pin_unreplaced_in_stmt(outer_fn->inline_stmt, 0, &scan_visited, &visited,
			       &preamble_cls);
	current_preamble_locals = saved_preamble_locals;
	if (preamble_cls || preamble_locals) {
		if (suppress_errors) {
			struct symbol_list *priv_locals = NULL;

			FOR_EACH_PTR(preamble_locals, s) {
				struct symbol *clone = create_copy_symbol(s);

				add_symbol(&current_copied_types, s);
				clone->ctype.base_type = copy_type(s->ctype.base_type);
				clone->decayed_array =
					copy_decayed_array_type(s->decayed_array);
				clone->examined = 0;
				clone->evaluated = 0;
				add_symbol(&priv_locals, s);
			} END_FOR_EACH_PTR(s);
			FOR_EACH_PTR(priv_locals, s) {
				struct expression *init = s->raw_initializer ?
							  s->raw_initializer :
							  s->initializer;
				if (s->replace && init)
					s->replace->initializer =
						copy_expression(init);
			} END_FOR_EACH_PTR(s);
			free_ptr_list(&priv_locals);
			free_ptr_list(&preamble_cls);
			free_ptr_list(&preamble_locals);
		} else {
			struct symbol_list *new_locals = NULL;
			struct symbol *cl, *to, *tc;

			if (static_cl_tu_gen != input_stream_tu_gen)
				reset_static_cl_caches();
			PREPARE_PTR_LIST(static_cl_tag_clone, tc);
			FOR_EACH_PTR(static_cl_tag_orig, to) {
				if (to && tc && !to->replace) {
					set_replace(to, tc);
					add_symbol(&current_copied_types, to);
				}
				NEXT_PTR_LIST(tc);
			} END_FOR_EACH_PTR(to);
			FINISH_PTR_LIST(tc);

			FOR_EACH_PTR(preamble_locals, s) {
				int before = symbol_list_size(current_copied_types);
				struct symbol *clone = tu_shared_static_obj(s, false);

				record_tu_copied_tags(before);
				if (clone && !clone->evaluated)
					add_symbol(&new_locals, clone);
			} END_FOR_EACH_PTR(s);
			FOR_EACH_PTR(preamble_cls, cl) {
				int before = symbol_list_size(current_copied_types);

				tu_shared_static_obj(cl, true);
				record_tu_copied_tags(before);
			} END_FOR_EACH_PTR(cl);
			FOR_EACH_PTR(new_locals, s) {
				struct symbol *orig = find_mapped_symbol(static_cl_clone,
									 static_cl_orig, s);
				if (orig) {
					struct expression *init = orig->raw_initializer ?
								  orig->raw_initializer :
								  orig->initializer;
					int before = symbol_list_size(current_copied_types);

					s->initializer = copy_expression(init);
					record_tu_copied_tags(before);
					s->raw_initializer = orig->raw_initializer ?
						clone_probe_expr_replay(s->initializer) : NULL;
				}
			} END_FOR_EACH_PTR(s);
			free_ptr_list(&new_locals);
			free_ptr_list(&preamble_cls);
			free_ptr_list(&preamble_locals);
		}
	}
	sym_visit_free(&scan_visited);
	sym_visit_free(&visited);
}

static struct symbol *copy_decayed_array_type(struct symbol *old_decayed)
{
	struct symbol *new_decayed = copy_type(old_decayed);

	if (new_decayed && new_decayed != old_decayed) {
		if (old_decayed->vla_warned)
			new_decayed->vla_warned = 1;
		if (old_decayed->flex_array_warned)
			new_decayed->flex_array_warned = 1;
		if (old_decayed->examined && !sym_needs_reexam(old_decayed))
			new_decayed->examined = 1;
	}
	return new_decayed;
}

struct undef_enum_ctx {
	struct sym_visit_set *vis;
	bool follow_ptr;
};

static enum ast_walk_action undef_enum_type_cb(struct ast_walker *w,
					       struct symbol *type, int depth)
{
	struct undef_enum_ctx *ctx = w->data;

	switch (type->type) {
	case SYM_ENUM:
		return (in_preamble(type) && !type->defined &&
			type->fixed_type) ? AST_WALK_STOP : AST_WALK_SKIP;
	case SYM_PTR:
		return ctx->follow_ptr ? AST_WALK_CONTINUE : AST_WALK_SKIP;
	case SYM_FN:
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		return AST_WALK_SKIP;
	case SYM_STRUCT:
	case SYM_UNION:
		if (!type->defined || !type->symbol_list ||
		    !sym_visit_insert(ctx->vis, type))
			return AST_WALK_SKIP;
		return AST_WALK_CONTINUE;
	default:
		return AST_WALK_CONTINUE;
	}
}

static bool type_has_preamble_undef_enum_vis(struct symbol *type,
					     bool follow_ptr,
					     struct sym_visit_set *vis,
					     int depth)
{
	struct undef_enum_ctx ctx = { .vis = vis, .follow_ptr = follow_ptr };
	struct ast_walker w = {
		.type = undef_enum_type_cb,
		.max_depth = 32,
		.data = &ctx,
	};

	return ast_walk_type(&w, type, depth) == AST_WALK_STOP &&
	       !w.hit_max_depth;
}

static bool type_has_preamble_undef_enum_opt(struct symbol *type,
					     bool follow_ptr, int depth)
{
	struct sym_visit_set vis;
	bool res;

	sym_visit_init(&vis);
	res = type_has_preamble_undef_enum_vis(type, follow_ptr, &vis, depth);
	sym_visit_free(&vis);
	return res;
}

static bool type_has_preamble_undef_enum(struct symbol *type, int depth)
{
	return type_has_preamble_undef_enum_opt(type, copy_tu0_snapshot, depth);
}

static struct symbol *copy_type(struct symbol *type);

static struct symbol *get_tu0_restrict_snapshot(struct symbol *orig)
{
	struct symbol *base, *snap;
	size_t i;

	if (!orig || orig->type != SYM_RESTRICT || !in_preamble(orig) ||
	    !type_has_preamble_undef_enum(orig->ctype.base_type, 0))
		return orig;
	for (i = 0; i < tu0_enum_snapshots_nr; i++) {
		if (tu0_enum_snapshots[i].orig == orig)
			return tu0_enum_snapshots[i].snap;
	}
	base = copy_type(orig->ctype.base_type);
	if (base == orig->ctype.base_type)
		return orig;
	snap = alloc_symbol(orig->pos, SYM_RESTRICT);
	clone_symbol_fields(snap, orig);
	snap->ctype.base_type = base;
	snap->tag_origin = orig->tag_origin ? orig->tag_origin : orig;
	snap->type_accessed_syms = dup_symbol_list(orig->type_accessed_syms);
	snap->bit_size = 0;
	snap->ctype.alignment = node_init_alignment(snap);
	snap->examined = 0;
	snap->examined_once = 0;
	snap->needs_reexam = 0;
	clear_suppressed_type_warnings(snap);
	record_tu0_enum_snapshot(orig, snap);
	return snap;
}

static struct symbol *copy_type(struct symbol *type)
{
	if (!type)
		return NULL;
	switch (type->type) {
	case SYM_NODE: {
		struct symbol *base = copy_type(type->ctype.base_type);
		struct symbol *da = copy_decayed_array_type(type->decayed_array);
		struct symbol *n;
		bool clone_undef_enum = !copy_allow_unreplaced &&
					type_has_preamble_undef_enum(base, 0);
		bool clone_td_wrap = !copy_allow_unreplaced && !type->ident &&
				     type->typedef_source &&
				     in_preamble(type->typedef_source) &&
				     type->typedef_source->visible_same;
		if (base == type->ctype.base_type && da == type->decayed_array &&
		    !clone_undef_enum && !clone_td_wrap)
			return type;
		n = alloc_symbol(type->pos, SYM_NODE);
		*n = *type;
		n->accessed_syms = NULL;
		n->called_syms = NULL;
		n->call_replayed_gen = 0;
		n->ctype.base_type = base;
		n->decayed_array = da;
		n->type_accessed_syms = dup_symbol_list(type->type_accessed_syms);
		if (!copy_allow_unreplaced &&
		    (clone_undef_enum || clone_td_wrap ||
		     (base && (base->bit_size < 0 || !base->examined)))) {
			n->examined = 0;
			if (clone_undef_enum)
				n->ctype.alignment = node_init_alignment(n);
			clear_suppressed_type_warnings(n);
		}
		if (!copy_allow_unreplaced) {
			n->deferred_typeof_check = 0;
			if (!unevaluated_expr_depth)
				type->deferred_typeof_check = 0;
		}
		return n;
	}
	case SYM_ARRAY: {
		bool saved_reeval = copy_saw_reeval;
		struct symbol *elem = copy_type(type->ctype.base_type);
		struct expression *size = copy_expression(type->array_size);
		struct symbol *arr;
		bool clone_undef_enum = !copy_allow_unreplaced &&
					type_has_preamble_undef_enum(elem, 0);
		copy_saw_reeval = saved_reeval;
		if (elem == type->ctype.base_type && size == type->array_size &&
		    !type->array_size && !type->vla_freezes &&
		    !clone_undef_enum)
			return type;
		arr = alloc_symbol(type->pos, SYM_ARRAY);
		*arr = *type;
		arr->aux = NULL;
		arr->orig_array = type->orig_array ? type->orig_array : type;
		arr->accessed_syms = NULL;
		arr->called_syms = NULL;
		arr->call_replayed_gen = 0;
		arr->ctype.base_type = elem;
		arr->array_size = size;
		arr->vla_freezes = copy_vla_freezes(type->vla_freezes);
		arr->type_accessed_syms = dup_symbol_list(type->type_accessed_syms);
		if (!copy_allow_unreplaced &&
		    (type->array_size || elem != type->ctype.base_type ||
		     clone_undef_enum)) {
			arr->preamble_tag_clone = 1;
			arr->examined = 0;
			if (clone_undef_enum) {
				arr->bit_size = 0;
				arr->ctype.alignment = node_init_alignment(arr);
			}
			clear_suppressed_type_warnings(arr);
			arr->array_size_vla = 0;
			arr->array_size_probed = 0;
			arr->array_size_probed_error = 0;
		}
		return arr;
	}
	case SYM_PTR: {
		struct symbol *base = copy_type(type->ctype.base_type);
		struct symbol *ptr;
		if (base == type->ctype.base_type)
			return type;
		ptr = alloc_symbol(type->pos, SYM_PTR);
		*ptr = *type;
		ptr->aux = NULL;
		ptr->accessed_syms = NULL;
		ptr->called_syms = NULL;
		ptr->call_replayed_gen = 0;
		ptr->ctype.base_type = base;
		ptr->type_accessed_syms = dup_symbol_list(type->type_accessed_syms);
		if (!copy_allow_unreplaced && base && !base->examined) {
			ptr->examined = 0;
			clear_suppressed_type_warnings(ptr);
		}
		return ptr;
	}
	case SYM_BITFIELD: {
		struct symbol *base;
		struct symbol *bf;
		if (type->replace)
			return type->replace;
		base = copy_type(type->ctype.base_type);
		if (base == type->ctype.base_type)
			return type;
		bf = alloc_symbol(type->pos, SYM_BITFIELD);
		*bf = *type;
		bf->accessed_syms = NULL;
		bf->called_syms = NULL;
		bf->call_replayed_gen = 0;
		bf->ctype.base_type = base;
		bf->type_accessed_syms = dup_symbol_list(type->type_accessed_syms);
		if (!copy_allow_unreplaced) {
			bf->examined = 0;
			clear_suppressed_type_warnings(bf);
			bf->deferred_typeof_check = 0;
			if (!unevaluated_expr_depth)
				type->deferred_typeof_check = 0;
			set_replace(type, bf);
			add_symbol(&current_copied_types, type);
		}
		return bf;
	}
	case SYM_RESTRICT: {
		struct symbol *base, *r;
		bool fn_local = is_fn_local_tag(type);
		bool preamble_tu = false;

		if (copy_tu0_snapshot && !fn_local && in_preamble(type) &&
		    !preamble_type_has_typeof(type, 0))
			return get_tu0_restrict_snapshot(type);
		if (!fn_local) {
			if (copy_allow_unreplaced ||
			    (!input_stream_tu_gen && first_file_stream == INT_MAX) ||
			    !in_preamble(type) ||
			    !preamble_type_has_typeof(type, 0))
				return type;
			preamble_tu = true;
			if (!type->replace) {
				struct symbol *cached =
					find_preamble_tag_clone(type);
				if (cached)
					return cached;
			}
		}
		if (type->replace) {
			copy_type_replace_hits++;
			return type->replace;
		}
		if (!copy_allow_unreplaced) {
			unsigned int saved_hits = copy_type_replace_hits;
			size_t saved_cache_nr = preamble_tag_cache_nr;

			r = alloc_symbol(type->pos, SYM_RESTRICT);
			clone_symbol_fields(r, type);
			r->tag_origin = type->tag_origin ? type->tag_origin : type;
			r->type_accessed_syms = dup_symbol_list(type->type_accessed_syms);
			r->bit_size = 0;
			r->ctype.alignment = node_init_alignment(r);
			r->examined = 0;
			clear_suppressed_type_warnings(r);
			r->examined_once = 0;
			r->deferred_typeof_check = 0;
			set_replace(type, r);
			if (preamble_tu)
				record_preamble_tag_clone(type, r);
			base = copy_type(type->ctype.base_type);
			if (base == type->ctype.base_type &&
			    copy_type_replace_hits == saved_hits) {
				unset_replace(type);
				if (preamble_tu)
					preamble_tag_cache_nr = saved_cache_nr;
				return type;
			}
			if (!unevaluated_expr_depth)
				type->deferred_typeof_check = 0;
			add_symbol(&current_copied_types, type);
			r->ctype.base_type = base;
			return r;
		}
		base = copy_type(type->ctype.base_type);
		if (base == type->ctype.base_type)
			return type;
		r = alloc_symbol(type->pos, SYM_RESTRICT);
		clone_symbol_fields(r, type);
		r->tag_origin = type->tag_origin ? type->tag_origin : type;
		r->ctype.base_type = base;
		r->type_accessed_syms = dup_symbol_list(type->type_accessed_syms);
		return r;
	}
	case SYM_FOULED: {
		struct symbol *base = copy_type(type->ctype.base_type);
		struct symbol *rbase, *f;

		if (!base || base == type->ctype.base_type)
			return type;
		if (!base->examined)
			return get_lazy_fouled(base) ?: type;
		rbase = base;
		while (rbase && rbase->type == SYM_NODE)
			rbase = rbase->ctype.base_type;
		if (rbase && rbase->type == SYM_ENUM &&
		    rbase->ctype.base_type &&
		    rbase->ctype.base_type->type == SYM_RESTRICT &&
		    rbase->ctype.base_type->enum_tag_restrict)
			rbase = rbase->ctype.base_type;
		else
			rbase = base;
		f = befoul(rbase);
		if (!f && !is_bitint_type(rbase) && rbase->bit_size < bits_in_int) {
			create_fouled(rbase);
			f = befoul(rbase);
		}
		return f ? f : base;
	}
	case SYM_ENUM: {
		struct symbol *base, *ne;
		bool fn_local = is_fn_local_tag(type);
		bool preamble_tu = false;

		if (copy_tu0_snapshot && !fn_local && in_preamble(type) &&
		    !type->defined && type->fixed_type)
			return get_tu0_enum_snapshot(type);
		if (!fn_local) {
			if (copy_allow_unreplaced ||
			    (!input_stream_tu_gen && first_file_stream == INT_MAX) ||
			    !in_preamble(type) || !type->defined ||
			    !preamble_type_has_typeof(type, 0))
				return type;
			preamble_tu = true;
			if (!type->replace) {
				struct symbol *cached =
					find_preamble_tag_clone(type);
				if (cached)
					return cached;
			}
		}
		if (type->replace) {
			copy_type_replace_hits++;
			return type->replace;
		}
		if (!copy_allow_unreplaced) {
			unsigned int saved_hits = copy_type_replace_hits;
			size_t saved_cache_nr = preamble_tag_cache_nr;

			ne = alloc_symbol(type->pos, SYM_ENUM);
			clone_symbol_fields(ne, type);
			ne->tag_origin = type->tag_origin ? type->tag_origin :
					 type;
			ne->type_accessed_syms =
				dup_symbol_list(type->type_accessed_syms);
			ne->bit_size = 0;
			ne->ctype.alignment = node_init_alignment(ne);
			ne->examined = 0;
			clear_suppressed_type_warnings(ne);
			ne->examined_once = 0;
			set_replace(type, ne);
			if (preamble_tu)
				record_preamble_tag_clone(type, ne);
			base = copy_type(type->ctype.base_type);
			if (base == type->ctype.base_type &&
			    copy_type_replace_hits == saved_hits) {
				unset_replace(type);
				if (preamble_tu)
					preamble_tag_cache_nr = saved_cache_nr;
				return type;
			}
			add_symbol(&current_copied_types, type);
			ne->ctype.base_type = base;
			return ne;
		}
		base = copy_type(type->ctype.base_type);
		if (base == type->ctype.base_type)
			return type;
		ne = alloc_symbol(type->pos, SYM_ENUM);
		clone_symbol_fields(ne, type);
		ne->tag_origin = type->tag_origin ? type->tag_origin : type;
		ne->ctype.base_type = base;
		ne->type_accessed_syms =
			dup_symbol_list(type->type_accessed_syms);
		return ne;
	}
	case SYM_STRUCT:
	case SYM_UNION: {
		struct symbol *ns, *m, *last = NULL;
		bool fn_local = is_fn_local_tag(type);
		bool tu0_undef_enum = copy_tu0_snapshot &&
				      type_has_preamble_undef_enum_opt(type, true, 0);
		bool preamble_tu = !fn_local && !copy_allow_unreplaced &&
				   (input_stream_tu_gen > 0 ||
				    first_file_stream != INT_MAX) &&
				   in_preamble(type) && type->defined &&
				   type->symbol_list &&
				   (preamble_type_has_typeof(type, 0) ||
				    tu0_undef_enum);

		if (copy_allow_unreplaced || !type->defined ||
		    !type->symbol_list || (!fn_local && !preamble_tu))
			return type;
		if (type->replace)
			return type->replace;
		if (preamble_tu && !copy_tu0_snapshot) {
			struct symbol *cached = find_preamble_tag_clone(type);
			if (cached)
				return cached;
		}
		ns = alloc_symbol(type->pos, type->type);
		clone_symbol_fields(ns, type);
		ns->symbol_list = NULL;
		ns->type_accessed_syms = dup_symbol_list(type->type_accessed_syms);
		ns->bit_size = 0;
		ns->ctype.alignment = type->packed ?
				      (type->explicit_alignment ? : 1) :
				      type->explicit_alignment;
		ns->examined = 0;
		clear_suppressed_type_warnings(ns);
		ns->examined_once = 0;
		ns->needs_reexam = 0;
		ns->layout_frozen = 0;
		ns->flex_array_warned = 0;
		set_replace(type, ns);
		add_symbol(&current_copied_types, type);
		if (preamble_tu && !copy_tu0_snapshot)
			record_preamble_tag_clone(type, ns);
		FOR_EACH_PTR(type->symbol_list, m) {
			struct symbol *nm = alloc_symbol(m->pos, m->type);
			clone_symbol_fields(nm, m);
			nm->ctype.base_type = copy_type(m->ctype.base_type);
			nm->type_accessed_syms = dup_symbol_list(m->type_accessed_syms);
			nm->bit_size = 0;
			nm->ctype.alignment = node_init_alignment(m);
			nm->examined = 0;
			clear_suppressed_type_warnings(nm);
			nm->examined_once = 0;
			nm->needs_reexam = 0;
			nm->offset = 0;
			nm->next_subobject = NULL;
			if (type->type == SYM_STRUCT &&
			    (nm->ident || !nm->ctype.base_type ||
			     nm->ctype.base_type->type != SYM_BITFIELD)) {
				if (last)
					last->next_subobject = nm;
				last = nm;
			}
			add_symbol(&ns->symbol_list, nm);
		} END_FOR_EACH_PTR(m);
		return ns;
	}
	case SYM_FN: {
		struct symbol *ret;
		struct symbol_list *new_args = NULL;
		struct symbol_list *proto_replaced = NULL;
		struct symbol *arg;
		bool changed = false;

		if ((type->stmt || type->inline_stmt) && !copy_allow_fn_sig)
			return type;
		if (type->replace)
			return type->replace;

		FOR_EACH_PTR(type->arguments, arg) {
			struct symbol *new_base = copy_type(arg->ctype.base_type);
			struct symbol *new_decayed =
				copy_decayed_array_type(arg->decayed_array);
			if (copy_allow_fn_sig ||
			    new_base != arg->ctype.base_type ||
			    new_decayed != arg->decayed_array) {
				struct symbol *na = alloc_symbol(arg->pos, arg->type);
				clone_symbol_fields(na, arg);
				na->ctype.base_type = new_base;
				na->decayed_array = new_decayed;
				na->type_accessed_syms = dup_symbol_list(arg->type_accessed_syms);
				if (!copy_allow_unreplaced) {
					na->examined = 0;
					clear_suppressed_type_warnings(na);
					na->evaluated = 0;
				}
				add_symbol(&new_args, na);
				changed = true;
				if (arg->ident && !arg->replace) {
					set_replace(arg, na);
					add_symbol(&proto_replaced, arg);
				}
			} else {
				add_symbol(&new_args, arg);
				if (arg->ident && !arg->replace) {
					arg->replace = arg;
					add_symbol(&proto_replaced, arg);
				}
			}
		} END_FOR_EACH_PTR(arg);

		ret = copy_type(type->ctype.base_type);
		if (ret != type->ctype.base_type)
			changed = true;

		unset_replace_list(proto_replaced);
		free_ptr_list(&proto_replaced);

		if (!changed && !copy_allow_fn_sig) {
			free_ptr_list(&new_args);
			return type;
		}
		{
			struct symbol *nfn = alloc_symbol(type->pos, SYM_FN);
			clone_symbol_fields(nfn, type);
			nfn->ctype.base_type = ret;
			nfn->arguments = new_args;
			nfn->type_accessed_syms = dup_symbol_list(type->type_accessed_syms);
			if (!copy_allow_unreplaced) {
				nfn->examined = 0;
				clear_suppressed_type_warnings(nfn);
				nfn->evaluated = 0;
				nfn->deferred_typeof_check = 0;
				nfn->kr_proto = NULL;
				if (!unevaluated_expr_depth)
					type->deferred_typeof_check = 0;
				set_replace(type, nfn);
				add_symbol(&current_copied_types, type);
			}
			return nfn;
		}
	}
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL: {
		bool saved_reeval = copy_saw_reeval;
		struct expression *init;
		struct symbol *base;
		struct symbol *t;
		if (type->replace)
			return type->replace;
		init = copy_expression(type->initializer);
		base = copy_type(type->ctype.base_type);
		copy_saw_reeval = saved_reeval;
		if (copy_allow_unreplaced &&
		    init == type->initializer && base == type->ctype.base_type)
			return type;
		t = alloc_symbol(type->pos, type->type);
		*t = *type;
		t->accessed_syms = NULL;
		t->called_syms = NULL;
		t->call_replayed_gen = 0;
		t->initializer = init;
		t->ctype.base_type = base;
		t->type_accessed_syms = dup_symbol_list(type->type_accessed_syms);
		if (!copy_allow_unreplaced) {
			t->preamble_tag_clone = 1;
			t->examined = 0;
			clear_suppressed_type_warnings(t);
			t->deferred_typeof_check = 0;
			if (!unevaluated_expr_depth)
				type->deferred_typeof_check = 0;
			set_replace(type, t);
			add_symbol(&current_copied_types, type);
		}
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

static void reset_cl_eval_state(struct symbol *sym, const struct symbol *orig)
{
	sym->evaluated = 0;
	sym->uneval_decl = 0;
	sym->examined = 0;
	sym->examined_once = 0;
	sym->needs_reexam = 0;
	sym->layout_frozen = 0;
	sym->bit_size = 0;
	sym->ctype.alignment = node_init_alignment(orig);
}

static struct symbol *find_mapped_symbol(struct symbol_list *keys,
					 struct symbol_list *vals,
					 const struct symbol *key)
{
	struct symbol *k;
	unsigned int idx = 0;

	FOR_EACH_PTR(keys, k) {
		if (k == key)
			return ptr_list_nth(vals, idx);
		idx++;
	} END_FOR_EACH_PTR(k);
	return NULL;
}

static struct symbol *tu_shared_static_obj(struct symbol *orig, bool is_cl)
{
	struct symbol *c;

	if (copy_allow_unreplaced || !in_preamble(orig))
		return orig;

	if (static_cl_tu_gen != input_stream_tu_gen)
		reset_static_cl_caches();

	c = find_mapped_symbol(static_cl_orig, static_cl_clone, orig);
	if (c)
		return c;

	FOR_EACH_PTR(static_cl_clone, c) {
		if (c == orig)
			return orig;
	} END_FOR_EACH_PTR(c);

	{
		struct symbol *clone;

		if (is_cl) {
			struct symbol *sym = copy_type(orig);

			clone = alloc_symbol(sym->pos, sym->type);
			clone_symbol_fields(clone, sym);
			clone->type_accessed_syms =
				dup_symbol_list(sym->type_accessed_syms);
			clone->vla_freezes = copy_vla_freezes(sym->vla_freezes);
		} else {
			clone = alloc_symbol(orig->pos, orig->type);
			clone_symbol_fields(clone, orig);
			clone->ctype.base_type =
				copy_type(orig->ctype.base_type);
			clone->decayed_array =
				copy_decayed_array_type(orig->decayed_array);
			clone->type_accessed_syms =
				dup_symbol_list(orig->type_accessed_syms);
			clone->vla_freezes =
				copy_vla_freezes(orig->vla_freezes);
			clone->examined = 0;
		}
		reset_cl_eval_state(clone, orig);
		clone->initializer = NULL;
		add_symbol(&static_cl_orig, orig);
		add_symbol(&static_cl_clone, clone);
		if (!input_stream_tu_gen) {
			add_symbol(&static_cl_tu0_orig, orig);
			add_symbol(&static_cl_tu0_clone, clone);
		}
		return clone;
	}
}

static struct symbol *tu_shared_static_cl(struct symbol *orig)
{
	return tu_shared_static_obj(orig, true);
}

/*
 * If @sym is a static compound literal in the -include preamble for which
 * tu_shared_static_cl() made a copy for the current translation unit, return
 * that copy. If @sym is such a copy, return its preamble partner (preferring
 * the active TU clone over the uncloned template when both exist).
 */
struct symbol *tu_static_cl_partner(struct symbol *sym)
{
	struct symbol *tmpl, *partner;

	if (!sym || static_cl_tu_gen != input_stream_tu_gen)
		return NULL;
	tmpl = find_mapped_symbol(static_cl_clone, static_cl_orig, sym);
	if (tmpl) {
		if (!input_stream_tu_gen)
			return tmpl;
		partner = find_mapped_symbol(static_cl_tu0_orig,
					     static_cl_tu0_clone, tmpl);
		return partner ? : tmpl;
	}
	tmpl = find_mapped_symbol(static_cl_tu0_clone, static_cl_tu0_orig, sym);
	if (tmpl)
		return find_mapped_symbol(static_cl_orig, static_cl_clone, tmpl);
	return find_mapped_symbol(static_cl_orig, static_cl_clone, sym);
}

static struct symbol *find_cloned_union_member(struct symbol *orig_union,
					       struct symbol *new_union,
					       struct symbol *orig_member)
{
	struct symbol *om;
	int idx = 0;

	if (!orig_member)
		return NULL;
	if (!orig_union || !new_union || new_union == orig_union)
		return orig_member;
	FOR_EACH_PTR(orig_union->symbol_list, om) {
		if (om == orig_member) {
			struct symbol *nm = ptr_list_nth(new_union->symbol_list,
							 idx);
			return nm ? : orig_member;
		}
		idx++;
	} END_FOR_EACH_PTR(om);
	return orig_member;
}

static struct init_union_step *
copy_init_union_steps(const struct init_union_step *steps)
{
	struct init_union_step *head = NULL, **tail = &head;

	for (; steps; steps = steps->next) {
		struct init_union_step *copy = __alloc_init_union_step(0);
		struct symbol *new_union = copy_type(steps->union_type);

		*copy = *steps;
		copy->union_type = new_union;
		copy->member = find_cloned_union_member(steps->union_type,
							new_union,
							steps->member);
		copy->next = NULL;
		*tail = copy;
		tail = &copy->next;
	}
	return head;
}

static void copy_eval_cl_initializer(struct symbol *sym, struct symbol *orig,
				     bool keep_raw)
{
	if (!copy_allow_unreplaced && orig->raw_initializer) {
		reset_cl_eval_state(sym, orig);
		sym->initializer = copy_expression(orig->raw_initializer);
		if (keep_raw)
			sym->raw_initializer = clone_probe_expr_replay(sym->initializer);
		if (unevaluated_expr_depth)
			sym->uneval_decl = 1;
		copy_saw_reeval = true;
	} else {
		sym->initializer = copy_expression(orig->initializer);
		if (orig->evaluated) {
			sym->evaluated = 1;
			sym->examined = orig->examined;
			sym->bit_size = orig->bit_size;
			sym->ctype.alignment = orig->ctype.alignment;
		}
	}
}

static struct expression * copy_expression(struct expression *expr)
{
	bool saved_reeval;

	if (!expr)
		return NULL;
	saved_reeval = copy_saw_reeval;
	copy_saw_reeval = false;

	switch (expr->type) {
	/*
	 * EXPR_SYMBOL is the interesting case, we may need to replace the
	 * symbol to the new copy.
	 */
	case EXPR_SYMBOL: {
		struct symbol *orig = expr->symbol;
		struct symbol *sym;

		if (orig && !orig->ident &&
		    orig->initializer && !orig->replace &&
		    (suppress_errors ||
		     !(orig->ctype.modifiers & (MOD_STATIC | MOD_EXTERN | MOD_TOPLEVEL)))) {
			sym = create_copy_symbol(orig);
			add_symbol(&current_copied_types, sym);
			sym->ctype.base_type = copy_type(orig->ctype.base_type);
			copy_eval_cl_initializer(sym, orig, false);
		} else if (!suppress_errors && orig && !orig->ident &&
			   orig->initializer &&
			   (orig->ctype.modifiers & (MOD_STATIC | MOD_TLS))) {
			sym = tu_shared_static_cl(orig);
			if (sym != orig && !sym->initializer)
				copy_eval_cl_initializer(sym, orig, true);
		} else {
			sym = copy_symbol(expr->pos, orig);
		}
		if (!sym)
			break;
		if (!copy_allow_unreplaced && !sym->ident && sym->initializer &&
		    (!sym->evaluated || sym->initializer->needs_reeval))
			copy_saw_reeval = true;
		expr = dup_expression(expr);
		expr->symbol = sym;
		break;
	}

	/* Atomics: duplicate so evaluation never mutates inline_stmt in place */
	case EXPR_VALUE:
		expr = dup_expression(expr);
		if (!copy_allow_unreplaced && expr->ctype &&
		    (expr->ctype->type == SYM_RESTRICT ||
		     expr->ctype->type == SYM_FOULED ||
		     expr->ctype->type == SYM_ENUM))
			expr->ctype = copy_type(expr->ctype);
		break;
	case EXPR_STRING:
	case EXPR_FVALUE:
		expr = dup_expression(expr);
		break;
	case EXPR_TYPE:
		expr = dup_expression(expr);
		expr->symbol = copy_type(expr->symbol);
		break;

	/* Unops */
	case EXPR_PREOP:
	case EXPR_POSTOP: {
		struct expression *unop = copy_expression(expr->unop);
		expr = dup_expression(expr);
		expr->unop = unop;
		if (expr->type == EXPR_PREOP && expr->op == '*') {
			if (expr->ctype && expr->ctype->replace)
				expr->ctype = expr->ctype->replace;
			else if (!suppress_errors && expr->ctype &&
				 !expr->ctype->ident &&
				 expr->ctype->initializer &&
				 (expr->ctype->ctype.modifiers &
				  (MOD_STATIC | MOD_TLS)))
				expr->ctype = tu_shared_static_cl(expr->ctype);
		}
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
		expr = dup_expression(expr);
		expr->left = left;
		expr->right = right;
		break;
	}

	case EXPR_ASSIGNMENT: {
		struct expression *left = copy_expression(expr->left);
		struct expression *right = copy_expression(expr->right);
		struct symbol *op_ctype = copy_type(expr->op_ctype);
		struct symbol *shift_count_type =
			copy_type(expr->shift_count_type);
		expr = dup_expression(expr);
		expr->left = left;
		expr->right = right;
		expr->op_ctype = op_ctype;
		expr->shift_count_type = shift_count_type;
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
			expr = dup_expression(expr);
			expr->cast_type = cast_type;
			break;
		}
		if (expr->cast_expression->type == EXPR_INITIALIZER ||
		    cast_may_be_union(expr->cast_type)) {
			struct expression *cast = expr->cast_expression;
			struct symbol *sym;

			if (!suppress_errors &&
			    expr->cast_expression->type == EXPR_INITIALIZER &&
			    expr->cast_type &&
			    (expr->cast_type->ctype.modifiers &
			     (MOD_STATIC | MOD_TLS))) {
				struct symbol *shared =
					tu_shared_static_cl(expr->cast_type);
				expr = dup_expression(expr);
				expr->cast_expression = copy_expression(cast);
				expr->cast_type = shared;
				break;
			}
			sym = copy_type(expr->cast_type);
			expr = dup_expression(expr);
			expr->cast_expression = copy_expression(cast);
			expr->cast_type = alloc_symbol(sym->pos, sym->type);
			clone_symbol_fields(expr->cast_type, sym);
			expr->cast_type->type_accessed_syms =
				dup_symbol_list(sym->type_accessed_syms);
			expr->cast_type->vla_freezes =
				copy_vla_freezes(sym->vla_freezes);
			break;
		}
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
	case EXPR_SIZEOF:
	case EXPR_PTRSIZEOF:
	case EXPR_ALIGNOF: {
		struct expression *cast = copy_expression(expr->cast_expression);
		struct symbol *cast_type = copy_type(expr->cast_type);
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
		expr = dup_expression(expr);
		expr->conditional = cond;
		expr->cond_true = valt;
		expr->cond_false = valf;
		break;
	}

	/* Statement expression */
	case EXPR_STATEMENT: {
		struct symbol_list *extra = NULL;
		struct statement *stmt;

		collect_stmt_local_symbols(expr->statement, &extra);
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
		unset_replace_list(extra);
		free_ptr_list(&extra);
		expr = dup_expression(expr);
		expr->statement = stmt;
		break;
	}

	/* Call expression */
	case EXPR_CALL: {
		struct expression *fn = copy_expression(expr->fn);
		struct expression_list *list = expr->args;
		struct expression_list *raw_list = expr->raw_args;
		struct expression *arg;

		expr = dup_expression(expr);
		expr->fn = fn;
		expr->args = NULL;
		expr->raw_args = NULL;
		expr->raw_args_gen = 0;
		if (raw_list && !copy_allow_unreplaced) {
			struct symbol_list *raw_syms = NULL;
			struct expression *raw;
			int nraw = 0, narg = 0;

			expr->ctype = NULL;
			expr->bos_uneval = 0;
			copy_saw_reeval = true;

			FOR_EACH_PTR(raw_list, raw) {
				collect_expr_local_symbols(raw, &raw_syms);
			} END_FOR_EACH_PTR(raw);
			FOR_EACH_PTR(raw_list, raw) {
				add_expression(&expr->args, copy_expression(raw));
				nraw++;
			} END_FOR_EACH_PTR(raw);
			FOR_EACH_PTR(list, arg) {
				if (narg >= nraw)
					add_expression(&expr->args, copy_expression(arg));
				narg++;
			} END_FOR_EACH_PTR(arg);
			unset_replace_list(raw_syms);
			free_ptr_list(&raw_syms);
		} else {
			FOR_EACH_PTR(list, arg) {
				add_expression(&expr->args, copy_expression(arg));
			} END_FOR_EACH_PTR(arg);
		}
		break;
	}

	/* Initializer list statement */
	case EXPR_INITIALIZER: {
		struct expression_list *list = expr->expr_list;
		struct expression *entry;
		expr = dup_expression(expr);
		expr->expr_list = NULL;
		expr->init_union_steps =
			copy_init_union_steps(expr->init_union_steps);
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
		expr->pos_union_steps =
			copy_init_union_steps(expr->pos_union_steps);
		break;
	}
	case EXPR_OFFSETOF: {
		struct symbol *in = copy_type(expr->in);
		struct expression *val = copy_expression(expr->down);
		expr = dup_expression(expr);
		expr->in = in;
		expr->down = val;
		if (expr->op != '.')
			expr->index = copy_expression(expr->index);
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
		if (expr->has_attr_sym && !expr->has_attr_decl)
			expr->has_attr_sym = copy_type(expr->has_attr_sym);
		break;

	default:
		warning(expr->pos, "trying to copy expression type %d", expr->type);
	}
	if (copy_saw_reeval)
		expr->needs_reeval = 1;
	copy_saw_reeval |= saved_reeval;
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

static struct symbol *copy_local_decl_symbol(struct position pos,
					     struct symbol *sym)
{
	struct symbol *newsym = copy_symbol(pos, sym);

	if (newsym != sym) {
		struct symbol *old_base;
		struct symbol *new_base;

		if (!copy_allow_unreplaced &&
		    (sym->ctype.modifiers & (MOD_STATIC | MOD_TLS)) &&
		    in_preamble(sym))
			return newsym;

		old_base = newsym->ctype.base_type;
		new_base = copy_type(old_base);

		newsym->ctype.base_type = new_base;
		if (!copy_allow_unreplaced && new_base != old_base &&
		    new_base &&
		    (new_base->bit_size < 0 || !new_base->examined))
			newsym->examined = 0;
		newsym->initializer = copy_expression(sym->initializer);
		newsym->cleanup = copy_expression(sym->cleanup);
		remap_cloned_same_symbol(newsym);
	}
	return newsym;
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
		newstmt->deferred_checks = NULL;
		newstmt->deferred_member_checks = NULL;
		FOR_EACH_PTR(stmt->declaration, sym) {
			add_symbol(&newstmt->declaration,
				   copy_local_decl_symbol(stmt->pos, sym));
		} END_FOR_EACH_PTR(sym);
		FOR_EACH_PTR(stmt->deferred_checks, sym) {
			add_symbol(&newstmt->deferred_checks, copy_type(sym));
		} END_FOR_EACH_PTR(sym);
		FOR_EACH_PTR(stmt->deferred_member_checks, sym) {
			add_symbol(&newstmt->deferred_member_checks,
				   copy_type(sym));
		} END_FOR_EACH_PTR(sym);
		stmt = newstmt;
		break;
	}
	case STMT_CONTEXT: {
		stmt = dup_statement(stmt);
		stmt->expression = copy_expression(stmt->expression);
		stmt->context = copy_expression(stmt->context);
		break;
	}
	case STMT_EXPRESSION: {
		stmt = dup_statement(stmt);
		stmt->expression = copy_expression(stmt->expression);
		break;
	}
	case STMT_RANGE: {
		stmt = dup_statement(stmt);
		stmt->range_expression = copy_expression(stmt->range_expression);
		stmt->range_low = copy_expression(stmt->range_low);
		stmt->range_high = copy_expression(stmt->range_high);
		break;
	}
	case STMT_COMPOUND: {
		struct statement *new = alloc_statement(stmt->pos, STMT_COMPOUND);
		copy_statement(stmt, new);
		stmt = new;
		break;
	}
	case STMT_IF: {
		struct expression *cond = copy_expression(stmt->if_conditional);
		struct statement *valt = copy_one_statement(stmt->if_true);
		struct statement *valf = copy_one_statement(stmt->if_false);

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
			add_symbol(&stmt->iterator_syms,
				   copy_local_decl_symbol(stmt->pos, sym));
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
		if (stmt->label_identifier)
			stmt->label_identifier->stmt = stmt;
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
		clone_local_symbol(sym, orig);
		if (!copy_allow_unreplaced &&
		    !(orig->ctype.modifiers &
		      (MOD_STATIC | MOD_EXTERN | MOD_TOPLEVEL | MOD_INLINE))) {
			if (orig->raw_initializer ||
			    !(orig->evaluated && orig->initializer &&
			      orig->initializer->type == EXPR_INITIALIZER))
				sym->evaluated = 0;
			sym->deferred_typeof_check = 0;
			if (!unevaluated_expr_depth) {
				orig->deferred_typeof_check = 0;
				if (!in_preamble(orig))
					orig->deferred_dup_done = 1;
			}
		}
		if (is_ctx_dep_block_extern(orig) && orig->eval_dup_checked)
			sym->eval_dup_checked = 1;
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
		struct symbol *newsym;

		if (sym && (sym->ctype.modifiers &
			    (MOD_STATIC | MOD_EXTERN | MOD_TOPLEVEL | MOD_INLINE)) &&
		    !is_ctx_dep_block_extern(sym))
			continue;
		newsym = create_copy_symbol(sym);
		add_symbol(&dst, newsym);
	} END_FOR_EACH_PTR(sym);
	return dst;
}

static void collect_stmt_local_symbols(struct statement *stmt, struct symbol_list **list);

static void register_local_sym(struct symbol *sym, struct symbol_list **list)
{
	if (!sym || sym->replace)
		return;
	if ((sym->ctype.modifiers & (MOD_STATIC | MOD_EXTERN | MOD_TOPLEVEL | MOD_INLINE)) &&
	    !is_ctx_dep_block_extern(sym))
		return;
	add_symbol(list, create_copy_symbol(sym));
}

static enum ast_walk_action collect_local_expr_cb(struct ast_walker *w,
						  struct expression *expr,
						  int depth)
{
	switch (expr->type) {
	case EXPR_SYMBOL:
		/*
		 * Do not register anonymous compound literals: the
		 * EXPR_SYMBOL case of copy_expression() deep-copies them,
		 * including their type and initializer.
		 */
		if (expr->symbol && !expr->symbol->ident &&
		    expr->symbol->initializer)
			ast_walk_expr(w, expr->symbol->initializer, depth + 1);
		return AST_WALK_SKIP;
	case EXPR_CALL: {
		struct expression *arg;

		ast_walk_expr(w, expr->fn, depth + 1);
		if (expr->raw_args) {
			int nraw = 0, narg = 0;

			FOR_EACH_PTR(expr->raw_args, arg) {
				ast_walk_expr(w, arg, depth + 1);
				nraw++;
			} END_FOR_EACH_PTR(arg);
			FOR_EACH_PTR(expr->args, arg) {
				if (narg >= nraw)
					ast_walk_expr(w, arg, depth + 1);
				narg++;
			} END_FOR_EACH_PTR(arg);
		} else {
			FOR_EACH_PTR(expr->args, arg) {
				ast_walk_expr(w, arg, depth + 1);
			} END_FOR_EACH_PTR(arg);
		}
		return AST_WALK_SKIP;
	}
	default:
		return AST_WALK_CONTINUE;
	}
}

static enum ast_walk_action collect_local_stmt_cb(struct ast_walker *w,
						  struct statement *stmt,
						  int depth)
{
	struct symbol_list **list = w->data;
	struct symbol *sym;

	switch (stmt->type) {
	case STMT_COMPOUND:
		register_local_sym(stmt->ret, list);
		return AST_WALK_CONTINUE;
	case STMT_DECLARATION:
		FOR_EACH_PTR(stmt->declaration, sym) {
			register_local_sym(sym, list);
		} END_FOR_EACH_PTR(sym);
		return AST_WALK_CONTINUE;
	case STMT_ITERATOR:
		register_local_sym(stmt->iterator_break, list);
		register_local_sym(stmt->iterator_continue, list);
		FOR_EACH_PTR(stmt->iterator_syms, sym) {
			register_local_sym(sym, list);
		} END_FOR_EACH_PTR(sym);
		return AST_WALK_CONTINUE;
	case STMT_SWITCH:
		register_local_sym(stmt->switch_break, list);
		register_local_sym(stmt->switch_case, list);
		return AST_WALK_CONTINUE;
	case STMT_CASE:
		register_local_sym(stmt->case_label, list);
		return AST_WALK_CONTINUE;
	case STMT_LABEL:
		register_local_sym(stmt->label_identifier, list);
		return AST_WALK_CONTINUE;
	default:
		return AST_WALK_CONTINUE;
	}
}

static void collect_expr_local_symbols(struct expression *expr,
				       struct symbol_list **list)
{
	struct ast_walker w = {
		.expr = collect_local_expr_cb,
		.stmt = collect_local_stmt_cb,
		.flags = AST_WALK_SYM_CLEANUP | AST_WALK_SKIP_CTYPE,
		.data = list,
	};

	ast_walk_expr(&w, expr, 0);
}

static void collect_stmt_local_symbols(struct statement *stmt,
				       struct symbol_list **list)
{
	struct ast_walker w = {
		.expr = collect_local_expr_cb,
		.stmt = collect_local_stmt_cb,
		.flags = AST_WALK_SYM_CLEANUP | AST_WALK_SKIP_CTYPE,
		.data = list,
	};

	ast_walk_stmt(&w, stmt, 0);
}

struct expression *copy_cleanup_expression(struct expression *expr)
{
	struct symbol_list *saved_copied_types = current_copied_types;
	struct symbol_list *syms = NULL;
	struct expression *dup;

	bool saved_reeval = copy_saw_reeval;

	if (!expr || expr->type != EXPR_STATEMENT)
		return expr;

	copy_saw_reeval = false;
	current_copied_types = NULL;
	copy_allow_unreplaced = true;
	collect_expr_local_symbols(expr, &syms);
	dup = copy_expression(expr);
	copy_allow_unreplaced = false;
	copy_saw_reeval = saved_reeval;
	unset_replace_list(syms);
	free_ptr_list(&syms);
	unset_replace_list(current_copied_types);
	free_ptr_list(&current_copied_types);
	current_copied_types = saved_copied_types;
	return dup;
}

/*
 * Convert a K&R promoted call-site argument back to the parameter's declared
 * type on inline entry without re-running assignment or constant-truncation
 * diagnostics (such as -Wnocast and -Wcast-truncate), since argument checking
 * already ran against the promoted type.
 */
static struct expression *cast_kr_inline_arg(struct expression *arg,
					     struct symbol *target)
{
	struct expression *cast;
	struct symbol *promoted;

	if (!arg || !arg->ctype || arg->ctype == &bad_ctype)
		return arg;
	if (!target->examined)
		examine_symbol_type(target);
	promoted = kr_promoted_param_type_abi(target);
	if (!promoted)
		return arg;
	if (is_bool_underlying_type(target) &&
	    !is_bool_underlying_type(arg->ctype)) {
		struct expression *cmp = alloc_expression(arg->pos, EXPR_COMPARE);
		struct expression *zero = alloc_const_expression(arg->pos, 0);

		zero->ctype = promoted;
		cmp->op = SPECIAL_NOTEQUAL;
		cmp->ctype = target;
		cmp->left = arg;
		cmp->right = zero;
		if (arg->ctype != promoted) {
			if (arg->type == EXPR_VALUE) {
				struct expression *lval = alloc_expression(arg->pos, EXPR_VALUE);
				cast_value_silent(lval, promoted, arg);
				lval->flags = arg->flags & ~CEF_ADDR;
				cmp->left = lval;
			} else {
				struct expression *lcast = alloc_expression(arg->pos, EXPR_FORCE_CAST);
				lcast->ctype = promoted;
				lcast->cast_type = promoted;
				lcast->cast_expression = arg;
				lcast->flags = arg->flags & ~(CEF_CONST_MASK | CEF_ADDR);
				cmp->left = lcast;
			}
		}
		return cmp;
	}
	if (arg->type == EXPR_VALUE && !is_float_type(target)) {
		cast = alloc_expression(arg->pos, EXPR_VALUE);
		cast_value_silent(cast, target, arg);
		cast->flags = arg->flags & ~CEF_ADDR;
		return cast;
	}
	cast = alloc_expression(arg->pos, EXPR_FORCE_CAST);
	cast->ctype = target;
	cast->cast_type = target;
	cast->cast_expression = arg;
	cast->flags = arg->flags & ~(CEF_CONST_MASK | CEF_ADDR | CEF_CLR_ICE);
	return cast;
}

static bool static_def_for_nonstatic_inline(const struct symbol *def)
{
	const struct symbol *p, *first = NULL;

	if (!(def->ctype.modifiers & MOD_STATIC))
		return false;
	for (p = def->same_symbol; p; p = p->same_symbol) {
		if (!in_earlier_translation_unit(p))
			first = p;
	}
	return first && !(first->ctype.modifiers & MOD_STATIC);
}

static bool fn_sig_uses_tu_types(struct symbol *fn)
{
	struct typeof_tu_ctx ctx = {
		.check_tu_types = true,
		.check_reexam = true,
		.check_has_attr = true,
		.follow_callees = true,
		.since_tag_gen = preamble_tag_def_gen,
	};
	struct symbol *arg;
	bool res;

	if (!fn || fn->type != SYM_FN)
		return false;
	sym_visit_init(&ctx.vis);
	sym_visit_init(&ctx.has_attr_vis);
	sym_visit_init(&ctx.call_vis);
	res = sym_uses_typeof_rec(fn->ctype.base_type, 0, &ctx);
	if (!res) {
		FOR_EACH_PTR(fn->arguments, arg) {
			if (sym_uses_typeof_rec(arg, 0, &ctx)) {
				res = true;
				break;
			}
		} END_FOR_EACH_PTR(arg);
	}
	sym_visit_free(&ctx.call_vis);
	sym_visit_free(&ctx.has_attr_vis);
	sym_visit_free(&ctx.vis);
	return res;
}

static bool sym_or_visible_uses_tu_types(const struct symbol *sym,
					 struct symbol *raw_fn, bool is_fn)
{
	const struct symbol *prev;

	if (is_fn ? fn_sig_uses_tu_types(raw_fn) :
		    (preamble_type_has_typeof(raw_fn, 0) ||
		     type_has_preamble_undef_enum_opt(raw_fn, true, 0)))
		return true;
	for (prev = sym->visible_same; prev; prev = prev->visible_same) {
		struct symbol *pbase;

		if (!in_preamble(prev))
			continue;
		if (prev->preamble_raw_fn)
			return true;
		pbase = prev->ctype.base_type;
		if (!pbase)
			continue;
		if (is_fn ? (pbase->type == SYM_FN && fn_sig_uses_tu_types(pbase)) :
			    (preamble_type_has_typeof(pbase, 0) ||
			     type_has_preamble_undef_enum_opt(pbase, true, 0)))
			return true;
	}
	return false;
}

static bool preamble_tag_dep_changed(struct symbol *orig,
				     unsigned int since_gen)
{
	struct typeof_tu_ctx ctx = {
		.check_tu_types = true,
		.check_only_changed = true,
		.follow_callees = true,
		.since_tag_gen = since_gen,
	};
	bool res;

	if (!orig)
		return false;
	sym_visit_init(&ctx.vis);
	sym_visit_init(&ctx.has_attr_vis);
	sym_visit_init(&ctx.call_vis);
	res = sym_uses_typeof_rec(orig, 0, &ctx);
	sym_visit_free(&ctx.call_vis);
	sym_visit_free(&ctx.has_attr_vis);
	sym_visit_free(&ctx.vis);
	return res;
}

static bool preamble_typeof_is_tu_dependent(struct symbol *type)
{
	struct typeof_tu_ctx ctx = {
		.check_tu_types = true,
		.check_has_attr = true,
		.follow_callees = true,
		.since_tag_gen = preamble_tag_def_gen,
	};
	bool res;

	sym_visit_init(&ctx.vis);
	sym_visit_init(&ctx.has_attr_vis);
	sym_visit_init(&ctx.call_vis);
	res = type->initializer ?
	      expr_uses_typeof_rec(type->initializer, 0, &ctx) :
	      sym_uses_typeof_rec(type->ctype.base_type, 0, &ctx);
	sym_visit_free(&ctx.call_vis);
	sym_visit_free(&ctx.has_attr_vis);
	sym_visit_free(&ctx.vis);
	return res;
}

static bool preamble_expr_has_typeof(struct expression *expr)
{
	struct typeof_tu_ctx ctx = {
		.check_tu_types = true,
		.check_has_attr = true,
		.follow_callees = true,
		.since_tag_gen = preamble_tag_def_gen,
	};
	bool res;

	if (!expr)
		return false;
	sym_visit_init(&ctx.vis);
	sym_visit_init(&ctx.has_attr_vis);
	sym_visit_init(&ctx.call_vis);
	res = expr_uses_typeof_rec(expr, 0, &ctx);
	sym_visit_free(&ctx.call_vis);
	sym_visit_free(&ctx.has_attr_vis);
	sym_visit_free(&ctx.vis);
	return res;
}

static enum ast_walk_action preamble_typeof_type_cb(struct ast_walker *w,
						    struct symbol *type,
						    int depth)
{
	if (!sym_visit_insert(w->data, type))
		return AST_WALK_SKIP;
	switch (type->type) {
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		return preamble_typeof_is_tu_dependent(type) ?
			AST_WALK_STOP : AST_WALK_SKIP;
	case SYM_ARRAY:
		return preamble_expr_has_typeof(type->array_size) ?
			AST_WALK_STOP : AST_WALK_CONTINUE;
	case SYM_STRUCT:
	case SYM_UNION:
		return (!type->defined || !type->symbol_list) ?
			AST_WALK_SKIP : AST_WALK_CONTINUE;
	case SYM_FN:
		return (type->stmt || type->inline_stmt) ?
			AST_WALK_SKIP : AST_WALK_CONTINUE;
	default:
		return AST_WALK_CONTINUE;
	}
}

static bool preamble_type_has_typeof_rec(struct symbol *type,
					 struct sym_visit_set *vis,
					 int depth)
{
	struct ast_walker w = {
		.type = preamble_typeof_type_cb,
		.flags = AST_WALK_TYPEDEF_SOURCE,
		.max_depth = 64,
		.data = vis,
	};

	return ast_walk_type(&w, type, depth) == AST_WALK_STOP &&
	       !w.hit_max_depth;
}

bool preamble_type_has_typeof(struct symbol *type, int depth)
{
	struct sym_visit_set vis;
	bool res;

	sym_visit_init(&vis);
	res = preamble_type_has_typeof_rec(type, &vis, depth);
	sym_visit_free(&vis);
	return res;
}

static struct symbol *snapshot_raw_fn_sig(struct symbol *fn)
{
	struct symbol *snap = alloc_symbol(fn->pos, SYM_FN);
	struct scope *saved_fn_scope = current_copy_fn_scope;
	struct symbol_list *saved_copied_types = current_copied_types;
	struct symbol_list *proto_replaced = NULL;
	bool saved_unrep = copy_allow_unreplaced;
	bool saved_suppress = copy_suppress_unreplaced_warn;
	bool saved_sig = copy_allow_fn_sig;
	bool saved_reeval = copy_saw_reeval;
	struct symbol *arg;

	clone_symbol_fields(snap, fn);
	snap->stmt = NULL;
	snap->inline_stmt = NULL;
	snap->kr_proto = NULL;
	snap->arguments = NULL;
	snap->type_accessed_syms = dup_symbol_list(fn->type_accessed_syms);

	current_copy_fn_scope = NULL;
	current_copied_types = NULL;
	copy_allow_unreplaced = true;
	copy_suppress_unreplaced_warn = true;
	copy_allow_fn_sig = false;
	copy_saw_reeval = false;
	unevaluated_expr_depth++;

	FOR_EACH_PTR(fn->arguments, arg) {
		struct symbol *na = alloc_symbol(arg->pos, arg->type);

		clone_symbol_fields(na, arg);
		na->type_accessed_syms =
			dup_symbol_list(arg->type_accessed_syms);
		if (proto_replaced) {
			na->ctype.base_type = copy_type(arg->ctype.base_type);
			na->decayed_array =
				copy_decayed_array_type(arg->decayed_array);
		}
		if (!arg->replace) {
			set_replace(arg, na);
			add_symbol(&proto_replaced, arg);
		}
		add_symbol(&snap->arguments, na);
	} END_FOR_EACH_PTR(arg);
	if (proto_replaced)
		snap->ctype.base_type = copy_type(fn->ctype.base_type);

	unevaluated_expr_depth--;
	unset_replace_list(proto_replaced);
	free_ptr_list(&proto_replaced);
	unset_replace_list(current_copied_types);
	free_ptr_list(&current_copied_types);
	copy_saw_reeval = saved_reeval;
	copy_allow_fn_sig = saved_sig;
	copy_suppress_unreplaced_warn = saved_suppress;
	copy_allow_unreplaced = saved_unrep;
	current_copied_types = saved_copied_types;
	current_copy_fn_scope = saved_fn_scope;
	return snap;
}

static struct symbol *snapshot_preamble_node(const struct symbol *sym)
{
	struct symbol *snap = alloc_symbol(sym->pos, sym->type);

	*snap = *sym;
	snap->ctype.contexts = NULL;
	concat_ptr_list((struct ptr_list *)sym->ctype.contexts,
			(struct ptr_list **)&snap->ctype.contexts);
	snap->vla_freezes = dup_symbol_list(sym->vla_freezes);
	snap->type_accessed_syms = dup_symbol_list(sym->type_accessed_syms);
	return snap;
}

static void restore_preamble_node(struct symbol *sym, const struct symbol *snap,
				  struct symbol *base)
{
	sym->ctype = snap->ctype;
	sym->ctype.contexts = NULL;
	concat_ptr_list((struct ptr_list *)snap->ctype.contexts,
			(struct ptr_list **)&sym->ctype.contexts);
	sym->ctype.base_type = base;
	sym->deferred_f_modifiers = snap->deferred_f_modifiers;
	sym->deferred_f_fallback_mods = snap->deferred_f_fallback_mods;
	sym->had_deferred_f = snap->had_deferred_f;
	sym->deferred_f_was_fn = snap->deferred_f_was_fn;
	sym->typeof_resolved = snap->typeof_resolved;
	sym->typeof_unqual_resolved = snap->typeof_unqual_resolved;
	sym->bit_size = snap->bit_size;
	sym->bitint_width = snap->bitint_width;
	sym->explicit_alignment = snap->explicit_alignment;
	sym->typedef_alignment = snap->typedef_alignment;
	sym->container_align = snap->container_align;
	sym->typedef_align_locked = snap->typedef_align_locked;
	sym->has_aligned = snap->has_aligned;
	sym->has_alignas = snap->has_alignas;
	sym->packed = snap->packed;
	sym->rank = snap->rank;
	sym->decayed_array = copy_decayed_array_type(snap->decayed_array);
	sym->array_size = copy_expression(snap->array_size);
	sym->vla_freezes = copy_vla_freezes(snap->vla_freezes);
	sym->typeof_target = snap->typeof_target;
	sym->type_accessed_syms = dup_symbol_list(snap->type_accessed_syms);
	sym->needs_reexam = snap->needs_reexam;
	sym->layout_frozen = snap->layout_frozen;
	sym->examined_once = snap->examined_once;
	sym->suppressed_type_warn = snap->suppressed_type_warn;
}

static bool preamble_raw_deps_changed(struct symbol *raw_fn, bool is_fn)
{
	struct typeof_tu_ctx ctx = {
		.check_tu_types = true,
		.check_only_changed = true,
		.follow_callees = true,
		.since_tag_gen = preamble_tag_def_gen,
	};
	struct symbol *arg;
	bool res;

	if (!raw_fn)
		return false;
	sym_visit_init(&ctx.vis);
	sym_visit_init(&ctx.has_attr_vis);
	sym_visit_init(&ctx.call_vis);
	if (is_fn) {
		res = sym_uses_typeof_rec(raw_fn->ctype.base_type, 0, &ctx);
		if (!res) {
			FOR_EACH_PTR(raw_fn->arguments, arg) {
				if (sym_uses_typeof_rec(arg, 0, &ctx)) {
					res = true;
					break;
				}
			} END_FOR_EACH_PTR(arg);
		}
	} else {
		res = sym_uses_typeof_rec(raw_fn, 0, &ctx);
	}
	sym_visit_free(&ctx.call_vis);
	sym_visit_free(&ctx.has_attr_vis);
	sym_visit_free(&ctx.vis);
	return res;
}

static bool preamble_sig_deps_changed(const struct symbol *sym,
				      struct symbol *raw_fn, bool is_fn)
{
	struct typeof_tu_ctx ctx = {
		.check_tu_types = true,
		.check_only_changed = true,
		.follow_callees = true,
		.since_tag_gen = preamble_tag_def_gen,
	};
	struct symbol *arg;
	bool res;

	sym_visit_init(&ctx.vis);
	sym_visit_init(&ctx.has_attr_vis);
	sym_visit_init(&ctx.call_vis);
	if (is_fn) {
		res = sym_uses_typeof_rec(raw_fn->ctype.base_type, 0, &ctx);
		if (!res) {
			FOR_EACH_PTR(raw_fn->arguments, arg) {
				if (sym_uses_typeof_rec(arg, 0, &ctx)) {
					res = true;
					break;
				}
			} END_FOR_EACH_PTR(arg);
		}
		if (!res && sym) {
			const struct symbol *prev;

			for (prev = sym->visible_same; prev;
			     prev = prev->visible_same) {
				struct symbol *pfn;

				if (!in_preamble(prev))
					continue;
				pfn = prev->preamble_raw_fn ?
				      prev->preamble_raw_fn :
				      prev->ctype.base_type;
				if (pfn && pfn->type == SYM_FN &&
				    sym_uses_typeof_rec(pfn, 0, &ctx)) {
					res = true;
					break;
				}
			}
		}
	} else {
		res = sym_uses_typeof_rec(raw_fn, 0, &ctx);
		if (!res && sym) {
			const struct symbol *prev;

			for (prev = sym->visible_same; prev;
			     prev = prev->visible_same) {
				struct symbol *pbase;

				if (!in_preamble(prev))
					continue;
				pbase = prev->preamble_raw_fn ?
					prev->preamble_raw_fn :
					prev->ctype.base_type;
				if (pbase && sym_uses_typeof_rec(pbase, 0, &ctx)) {
					res = true;
					break;
				}
			}
		}
	}
	sym_visit_free(&ctx.call_vis);
	sym_visit_free(&ctx.has_attr_vis);
	sym_visit_free(&ctx.vis);
	return res;
}

static bool preamble_decl_is_fn(const struct symbol *s)
{
	static int decl_is_fn_depth;
	const struct symbol *b;
	int depth = 0;

	if (!s)
		return false;
	if (s->preamble_raw_fn && s->preamble_raw_fn->type == SYM_FN)
		return true;
	b = s->ctype.base_type;
	while (b && depth++ < 64) {
		if (b->type == SYM_FN)
			return true;
		if (b->type == SYM_NODE) {
			b = b->ctype.base_type;
			continue;
		}
		if (b->type == SYM_TYPEOF || b->type == SYM_TYPEOF_UNQUAL) {
			if (!b->initializer) {
				b = b->ctype.base_type;
				continue;
			}
			if (decl_is_fn_depth >= 8)
				return false;
			{
				struct expression *probe =
					clone_probe_expr_readonly(b->initializer);
				struct readonly_probe_state state;
				struct symbol *pt;
				bool is_fn = false;

				if (!probe)
					return false;
				decl_is_fn_depth++;
				begin_readonly_probe(&state);
				pt = evaluate_expression(probe);
				while (pt && pt->type == SYM_NODE)
					pt = pt->ctype.base_type;
				if (pt && pt->type == SYM_FN)
					is_fn = true;
				end_readonly_probe(&state);
				decl_is_fn_depth--;
				return is_fn;
			}
		}
		break;
	}
	return false;
}

static struct symbol *find_tu0_preamble_obj_def(const struct symbol *sym)
{
	struct symbol *s;

	if (!sym || !sym->ident)
		return NULL;
	for (s = sym->ident->symbols; s; s = s->next_id) {
		if (s->namespace == NS_SYMBOL && !s->enum_member &&
		    in_preamble(s) && toplevel(s->scope) &&
		    !preamble_decl_is_fn(s) &&
		    (s->initializer || !(s->ctype.modifiers & MOD_EXTERN)))
			return s;
	}
	return NULL;
}

static struct symbol *find_tu0_preamble_fn_def(const struct symbol *sym)
{
	struct symbol *s;

	if (!sym)
		return NULL;
	if (sym->definition && in_preamble(sym->definition)) {
		struct symbol *db = sym->definition->ctype.base_type;

		if (db && db->type == SYM_FN && db->stmt && !db->inline_stmt)
			return sym->definition;
		if (sym->definition->preamble_tu0_fn &&
		    sym->definition->preamble_tu0_fn->stmt &&
		    !sym->definition->preamble_tu0_fn->inline_stmt)
			return sym->definition;
	}
	if (!sym->ident)
		return NULL;
	for (s = sym->ident->symbols; s; s = s->next_id) {
		struct symbol *sb;

		if (s->namespace != NS_SYMBOL || s->enum_member ||
		    !in_preamble(s) || !toplevel(s->scope))
			continue;
		sb = s->preamble_tu0_fn ? s->preamble_tu0_fn :
		     (s->preamble_raw_fn ? s->preamble_raw_fn :
					   s->ctype.base_type);
		if (sb && sb->type == SYM_FN && sb->stmt && !sb->inline_stmt)
			return s;
	}
	return NULL;
}

static bool is_tu0_preamble_def(const struct symbol *sym,
				const struct symbol *raw_fn, bool is_fn)
{
	if (sym->namespace == NS_TYPEDEF)
		return false;
	if (is_fn || preamble_decl_is_fn(sym)) {
		if (raw_fn->type == SYM_FN && raw_fn->stmt &&
		    !raw_fn->inline_stmt)
			return true;
		if (sym->ctype.base_type &&
		    sym->ctype.base_type->type == SYM_FN &&
		    sym->ctype.base_type->stmt &&
		    !sym->ctype.base_type->inline_stmt)
			return true;
		if (sym->preamble_tu0_fn && sym->preamble_tu0_fn->stmt &&
		    !sym->preamble_tu0_fn->inline_stmt)
			return true;
		return find_tu0_preamble_fn_def(sym) != NULL;
	}
	if (sym->initializer || !(sym->ctype.modifiers & MOD_EXTERN))
		return true;
	return find_tu0_preamble_obj_def(sym) != NULL;
}

static enum ast_walk_action resolve_tu0_typeof_type_cb(struct ast_walker *w,
						       struct symbol *type,
						       int depth)
{
	if (!sym_visit_insert(w->data, type))
		return AST_WALK_SKIP;
	switch (type->type) {
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		unevaluated_expr_depth++;
		examine_symbol_type(type);
		unevaluated_expr_depth--;
		return AST_WALK_CONTINUE;
	case SYM_ARRAY:
		if (type->array_size) {
			struct symbol *elem;

			unevaluated_expr_depth++;
			examine_symbol_type(type);
			unevaluated_expr_depth--;
			elem = type->ctype.base_type;
			if (type->needs_reexam && type->bit_size >= 0 &&
			    elem && elem->bit_size > 0 &&
			    (type->bit_size % elem->bit_size) == 0) {
				struct expression *c =
					alloc_const_expression(
						type->array_size->pos,
						type->bit_size / elem->bit_size);

				type->array_size = c;
				type->needs_reexam = 0;
			}
		}
		return AST_WALK_CONTINUE;
	case SYM_STRUCT:
	case SYM_UNION:
		return type->defined ? AST_WALK_CONTINUE : AST_WALK_SKIP;
	case SYM_ENUM:
		return AST_WALK_SKIP;
	default:
		return AST_WALK_CONTINUE;
	}
}

static void resolve_tu0_typeof_in_type(struct symbol *type, int depth,
				       struct sym_visit_set *vis)
{
	struct ast_walker w = {
		.type = resolve_tu0_typeof_type_cb,
		.max_depth = 64,
		.data = vis,
	};

	ast_walk_type(&w, type, depth);
}

static struct symbol *clone_tu0_snapshot_type(struct symbol *type,
					      bool allow_fn_sig)
{
	struct scope *saved_fn_scope;
	struct symbol_list *saved_copied_types;
	bool saved_unrep, saved_suppress, saved_sig, saved_reeval, saved_snap;
	struct symbol *res;

	if (!type)
		return NULL;
	saved_fn_scope = current_copy_fn_scope;
	saved_copied_types = current_copied_types;
	saved_unrep = copy_allow_unreplaced;
	saved_suppress = copy_suppress_unreplaced_warn;
	saved_sig = copy_allow_fn_sig;
	saved_reeval = copy_saw_reeval;
	saved_snap = copy_tu0_snapshot;
	current_copy_fn_scope = NULL;
	current_copied_types = NULL;
	copy_allow_unreplaced = false;
	copy_suppress_unreplaced_warn = true;
	copy_allow_fn_sig = allow_fn_sig;
	copy_saw_reeval = false;
	copy_tu0_snapshot = true;
	unevaluated_expr_depth++;
	res = copy_type(type);
	unevaluated_expr_depth--;
	unset_replace_list(current_copied_types);
	free_ptr_list(&current_copied_types);
	copy_tu0_snapshot = saved_snap;
	copy_saw_reeval = saved_reeval;
	copy_allow_fn_sig = saved_sig;
	copy_suppress_unreplaced_warn = saved_suppress;
	copy_allow_unreplaced = saved_unrep;
	current_copied_types = saved_copied_types;
	current_copy_fn_scope = saved_fn_scope;
	return res;
}

void save_preamble_tu0_sig(struct symbol *sym)
{
	const struct symbol *raw;
	struct symbol *tu0_base;
	struct sym_visit_set vis;

	if (!sym || sym->type != SYM_NODE || !in_preamble(sym) ||
	    !(sym->ctype.modifiers & MOD_TOPLEVEL) ||
	    !sym->preamble_raw_fn || sym->preamble_tu0_fn)
		return;
	raw = sym->preamble_raw_fn;
	if (!is_tu0_preamble_def(sym, raw, raw->type == SYM_FN))
		return;
	if (sym->ctype.base_type == sym->preamble_raw_fn)
		sym->ctype.base_type =
			clone_preamble_typeof_type(sym->ctype.base_type);
	sym_visit_init(&vis);
	resolve_tu0_typeof_in_type(sym->ctype.base_type, 0, &vis);
	sym_visit_free(&vis);
	tu0_base = clone_tu0_snapshot_type(sym->ctype.base_type,
					   raw->type == SYM_FN);
	if (!tu0_base)
		tu0_base = sym->ctype.base_type;
	sym->preamble_tu0_fn = tu0_base;
	if (tu0_base && !sym->preamble_tu0_node) {
		sym->preamble_tu0_node = snapshot_preamble_node(sym);
		sym->preamble_tu0_node->ctype.base_type = tu0_base;
	}
}

void refresh_preamble_fn_sig(struct symbol *sym)
{
	struct symbol *raw_fn, *nfn;
	struct scope *saved_fn_scope;
	struct symbol_list *saved_copied_types;
	bool saved_unrep, saved_suppress, saved_sig, saved_reeval;
	bool capture, tu0_def;
	bool is_fn, is_fn_def;

	if (!sym || sym->type != SYM_NODE || !in_preamble(sym) ||
	    (!(sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN)) &&
	     !(sym->namespace == NS_TYPEDEF && toplevel(sym->scope))))
		return;
	raw_fn = sym->preamble_raw_fn ? sym->preamble_raw_fn :
		 sym->ctype.base_type;
	if (!raw_fn)
		return;
	is_fn = raw_fn->type == SYM_FN;
	tu0_def = is_tu0_preamble_def(sym, raw_fn, is_fn);
	is_fn_def = is_fn &&
		    ((raw_fn->stmt && !raw_fn->inline_stmt) ||
		     (sym->preamble_tu0_fn && sym->preamble_tu0_fn->stmt &&
		      !sym->preamble_tu0_fn->inline_stmt));
	capture = !sym->preamble_raw_fn;
	if (capture && !sym_or_visible_uses_tu_types(sym, raw_fn, is_fn))
		return;
	if (capture) {
		if (is_fn && (tu0_def ||
			      (sym->visible_same && !raw_fn->inline_stmt &&
			       (raw_fn->no_proto || raw_fn->kr_args ||
				has_unprototyped_fn(raw_fn, 0)))))
			sym->preamble_raw_fn = snapshot_raw_fn_sig(raw_fn);
		else
			sym->preamble_raw_fn = raw_fn;
		if (!sym->preamble_raw_node)
			sym->preamble_raw_node = snapshot_preamble_node(sym);
	}
	if (tu0_def && !input_stream_tu_gen)
		return;
	if (tu0_def && input_stream_tu_gen > 0 && !sym->preamble_tu0_fn &&
	    sym->examined &&
	    !preamble_raw_deps_changed(sym->preamble_raw_fn, is_fn)) {
		struct symbol *tu0_base;
		struct sym_visit_set vis;

		sym_visit_init(&vis);
		resolve_tu0_typeof_in_type(sym->ctype.base_type, 0, &vis);
		sym_visit_free(&vis);
		tu0_base = clone_tu0_snapshot_type(sym->ctype.base_type, is_fn);
		if (!tu0_base)
			tu0_base = sym->ctype.base_type;
		sym->preamble_tu0_fn = tu0_base;
		if (!sym->preamble_tu0_node) {
			sym->preamble_tu0_node = snapshot_preamble_node(sym);
			sym->preamble_tu0_node->ctype.base_type = tu0_base;
		}
	}
	if (!capture && sym->fn_sig_tu_gen == input_stream_tu_gen &&
	    sym->fn_sig_tag_gen == tag_def_gen)
		return;

	if (tu0_def && preamble_sig_deps_changed(sym, sym->preamble_raw_fn, is_fn)) {
		struct symbol *tu0_fn = sym->preamble_tu0_fn;

		if (!tu0_fn &&
		    preamble_raw_deps_changed(sym->preamble_raw_fn, is_fn)) {
			bool decl_is_fn = is_fn || preamble_decl_is_fn(sym);
			struct symbol *def = decl_is_fn ?
				find_tu0_preamble_fn_def(sym) :
				find_tu0_preamble_obj_def(sym);

			if (def && def != sym) {
				struct tu_preamble_enum_save *enum_save;
				struct preamble_tag_cache_entry *saved_cache;
				size_t saved_cache_nr, saved_cache_cap;
				unsigned int saved_cache_tu_gen;
				unsigned int saved_tu_gen, saved_tag_gen;
				struct readonly_probe_state probe_state;
				struct symbol *probe, *cloned_raw;
				struct sym_visit_set vis;

				enum_save = suspend_tu_preamble_enums();
				saved_cache = preamble_tag_cache;
				saved_cache_nr = preamble_tag_cache_nr;
				saved_cache_cap = preamble_tag_cache_cap;
				saved_cache_tu_gen = preamble_tag_cache_tu_gen;
				preamble_tag_cache = NULL;
				preamble_tag_cache_nr = 0;
				preamble_tag_cache_cap = 0;
				preamble_tag_cache_tu_gen = ~0U;
				saved_tu_gen = input_stream_tu_gen;
				saved_tag_gen = tag_def_gen;
				input_stream_tu_gen = 0;
				tag_def_gen = preamble_tag_def_gen;

				bool saved_snap;

				saved_fn_scope = current_copy_fn_scope;
				saved_copied_types = current_copied_types;
				saved_unrep = copy_allow_unreplaced;
				saved_suppress = copy_suppress_unreplaced_warn;
				saved_sig = copy_allow_fn_sig;
				saved_reeval = copy_saw_reeval;
				saved_snap = copy_tu0_snapshot;
				current_copy_fn_scope = NULL;
				current_copied_types = NULL;
				copy_allow_unreplaced = false;
				copy_suppress_unreplaced_warn = true;
				copy_allow_fn_sig = is_fn;
				copy_saw_reeval = false;
				copy_tu0_snapshot = true;
				begin_readonly_probe(&probe_state);
				cloned_raw = copy_type(sym->preamble_raw_fn);
				unset_replace_list(current_copied_types);
				free_ptr_list(&current_copied_types);
				probe = snapshot_preamble_node(
						sym->preamble_raw_node ?
						sym->preamble_raw_node : sym);
				probe->ctype.base_type = cloned_raw;
				probe->examined = 0;
				probe->examined_once = 0;
				clear_suppressed_type_warnings(probe);
				examine_symbol_type(probe);
				sym_visit_init(&vis);
				resolve_tu0_typeof_in_type(probe->ctype.base_type,
							   0, &vis);
				sym_visit_free(&vis);
				if (probe->ctype.base_type) {
					copy_allow_fn_sig =
						probe->ctype.base_type->type ==
						SYM_FN;
					probe->ctype.base_type =
						copy_type(probe->ctype.base_type);
				}
				end_readonly_probe(&probe_state);
				unset_replace_list(current_copied_types);
				free_ptr_list(&current_copied_types);
				copy_tu0_snapshot = saved_snap;
				copy_saw_reeval = saved_reeval;
				copy_allow_fn_sig = saved_sig;
				copy_suppress_unreplaced_warn = saved_suppress;
				copy_allow_unreplaced = saved_unrep;
				current_copied_types = saved_copied_types;
				current_copy_fn_scope = saved_fn_scope;

				free(preamble_tag_cache);
				preamble_tag_cache = saved_cache;
				preamble_tag_cache_nr = saved_cache_nr;
				preamble_tag_cache_cap = saved_cache_cap;
				preamble_tag_cache_tu_gen = saved_cache_tu_gen;
				input_stream_tu_gen = saved_tu_gen;
				tag_def_gen = saved_tag_gen;
				resume_tu_preamble_enums(enum_save);

				tu0_fn = probe->ctype.base_type;
				sym->preamble_tu0_fn = tu0_fn;
				sym->preamble_tu0_node =
					snapshot_preamble_node(probe);
			}
		}
		if (!tu0_fn && !is_fn &&
		    !preamble_raw_deps_changed(sym->preamble_raw_fn, false))
			goto refresh_raw;
		if (tu0_fn) {
			struct symbol *node_snap = sym->preamble_tu0_node ?
						   sym->preamble_tu0_node :
						   sym->preamble_raw_node;
			struct symbol *target_base = (!is_fn && sym->preamble_tu0_node) ?
				sym->preamble_tu0_node->ctype.base_type : tu0_fn;

			if (node_snap) {
				if (sym->ctype.base_type != target_base ||
				    (is_fn && sym->examined)) {
					saved_fn_scope = current_copy_fn_scope;
					saved_copied_types = current_copied_types;
					saved_unrep = copy_allow_unreplaced;
					saved_suppress = copy_suppress_unreplaced_warn;
					saved_sig = copy_allow_fn_sig;
					saved_reeval = copy_saw_reeval;
					current_copy_fn_scope = NULL;
					current_copied_types = NULL;
					copy_allow_unreplaced = false;
					copy_suppress_unreplaced_warn = true;
					copy_allow_fn_sig = false;
					copy_saw_reeval = false;
					unevaluated_expr_depth++;
					restore_preamble_node(sym, node_snap,
							      target_base);
					unevaluated_expr_depth--;
					unset_replace_list(current_copied_types);
					free_ptr_list(&current_copied_types);
					copy_saw_reeval = saved_reeval;
					copy_allow_fn_sig = saved_sig;
					copy_suppress_unreplaced_warn = saved_suppress;
					copy_allow_unreplaced = saved_unrep;
					current_copied_types = saved_copied_types;
					current_copy_fn_scope = saved_fn_scope;
					sym->examined = 0;
					sym->examined_once = 0;
					clear_suppressed_type_warnings(sym);
				}
			} else if (sym->ctype.base_type != tu0_fn) {
				sym->ctype.base_type = tu0_fn;
				sym->examined = 0;
				sym->examined_once = 0;
				clear_suppressed_type_warnings(sym);
			}
		}
		sym->fn_sig_tu_gen = input_stream_tu_gen;
		sym->fn_sig_tag_gen = tag_def_gen;
		return;
	}

refresh_raw:
	saved_fn_scope = current_copy_fn_scope;
	saved_copied_types = current_copied_types;
	saved_unrep = copy_allow_unreplaced;
	saved_suppress = copy_suppress_unreplaced_warn;
	saved_sig = copy_allow_fn_sig;
	saved_reeval = copy_saw_reeval;
	current_copy_fn_scope = NULL;
	current_copied_types = NULL;
	copy_allow_unreplaced = false;
	copy_suppress_unreplaced_warn = true;
	copy_allow_fn_sig = is_fn;
	copy_saw_reeval = false;
	unevaluated_expr_depth++;
	nfn = copy_type(sym->preamble_raw_fn);
	if (nfn && (nfn != sym->preamble_raw_fn || sym->ctype.base_type != nfn ||
		    (is_fn && sym->preamble_raw_node && sym->examined))) {
		if (is_fn) {
			nfn->stmt = is_fn_def && sym->preamble_tu0_fn ?
				    sym->preamble_tu0_fn->stmt : NULL;
			if (sym->preamble_raw_node)
				restore_preamble_node(sym,
						      sym->preamble_raw_node,
						      nfn);
			else
				sym->ctype.base_type = nfn;
		} else if (sym->preamble_raw_node) {
			restore_preamble_node(sym, sym->preamble_raw_node, nfn);
		} else {
			sym->ctype.base_type = nfn;
		}
		sym->examined = 0;
		sym->examined_once = 0;
		clear_suppressed_type_warnings(sym);
	}
	unevaluated_expr_depth--;
	unset_replace_list(current_copied_types);
	free_ptr_list(&current_copied_types);
	copy_saw_reeval = saved_reeval;
	copy_allow_fn_sig = saved_sig;
	copy_suppress_unreplaced_warn = saved_suppress;
	copy_allow_unreplaced = saved_unrep;
	current_copied_types = saved_copied_types;
	current_copy_fn_scope = saved_fn_scope;
	sym->fn_sig_tu_gen = input_stream_tu_gen;
	sym->fn_sig_tag_gen = tag_def_gen;
}

struct symbol *clone_preamble_typeof_type(struct symbol *type)
{
	struct scope *saved_fn_scope;
	struct symbol_list *saved_copied_types;
	bool saved_unrep, saved_suppress, saved_sig, saved_reeval;
	struct symbol *res;

	if (!preamble_type_has_typeof(type, 0))
		return type;
	saved_fn_scope = current_copy_fn_scope;
	saved_copied_types = current_copied_types;
	saved_unrep = copy_allow_unreplaced;
	saved_suppress = copy_suppress_unreplaced_warn;
	saved_sig = copy_allow_fn_sig;
	saved_reeval = copy_saw_reeval;
	current_copy_fn_scope = NULL;
	current_copied_types = NULL;
	copy_allow_unreplaced = false;
	copy_suppress_unreplaced_warn = true;
	copy_allow_fn_sig = false;
	copy_saw_reeval = false;
	unevaluated_expr_depth++;
	res = copy_type(type);
	unevaluated_expr_depth--;
	unset_replace_list(current_copied_types);
	free_ptr_list(&current_copied_types);
	copy_saw_reeval = saved_reeval;
	copy_allow_fn_sig = saved_sig;
	copy_suppress_unreplaced_warn = saved_suppress;
	copy_allow_unreplaced = saved_unrep;
	current_copied_types = saved_copied_types;
	current_copy_fn_scope = saved_fn_scope;
	return res;
}

static void sync_copied_ret_symbol(struct symbol *ret, const struct symbol *fn)
{
	if (!ret || !fn)
		return;
	ret->ctype = fn->ctype;
	ret->ctype.modifiers &= ~(MOD_STORAGE | MOD_QUALIFIER | MOD_TLS |
				  MOD_ACCESS | MOD_NOCAST | MOD_NODEREF);
	ret->ctype.modifiers |= (MOD_AUTO | MOD_REGISTER);
	ret->bit_size = 0;
	ret->examined = 0;
	ret->examined_once = 0;
	ret->evaluated = 0;
	clear_suppressed_type_warnings(ret);
}

int inline_function(struct expression *expr, struct symbol *sym)
{
	struct symbol_list *raw_replaced = NULL;
	struct symbol_list * fn_symbol_list;
	struct symbol *fn = sym->ctype.base_type;
	struct statement *stmt;
	struct symbol_list *arg_decl;
	struct symbol *name, *raw_name;
	struct expression *arg;

	if (in_earlier_translation_unit(sym)) {
		sparse_error(expr->pos, "marked inline, but without a definition");
		return 0;
	}
	if (!fn->inline_stmt) {
		/*
		 * A function that has been declared inline may have been
		 * defined without 'inline'. Call such a function instead of
		 * inlining it, unless an external-linkage inline declaration
		 * was followed by an incompatible static definition.
		 */
		if (!fn->stmt || static_def_for_nonstatic_inline(sym))
			sparse_error(fn->pos, "marked inline, but without a definition");
		return 0;
	}
	if (fn->expanding)
		return 0;

	if (!suppress_errors)
		refresh_preamble_fn_sig(sym);
	fn = sym->ctype.base_type;
	if (!suppress_errors) {
		struct symbol *orig_fn = fn;

		orig_fn->expanding = 1;
		examine_symbol_type(sym);
		fn = inherit_composite_prototype(sym, sym->ctype.base_type);
		orig_fn->expanding = 0;
		if (fn != orig_fn)
			fn->expanding = 0;
	}

	stmt = alloc_statement(expr->pos, STMT_COMPOUND);
	expr->type = EXPR_STATEMENT;
	expr->statement = stmt;
	expr->ctype = fn->ctype.base_type;

	fn_symbol_list = create_symbol_list(sym->inline_symbol_list);

	arg_decl = NULL;
	PREPARE_PTR_LIST(fn->arguments, name);
	PREPARE_PTR_LIST(sym->preamble_raw_fn ? sym->preamble_raw_fn->arguments : NULL,
			 raw_name);
	FOR_EACH_PTR(expr->args, arg) {
		struct symbol *a = alloc_symbol(arg->pos, SYM_NODE);

		if (name && name->ident) {
			clone_local_symbol(a, name);
			a->inline_arg = 1;
			a->evaluated = 0;
			set_replace(name, a);
			if (raw_name && raw_name != name && raw_name->ident) {
				raw_name->replace = a;
				add_symbol(&raw_replaced, raw_name);
			}
			add_symbol(&fn_symbol_list, a);
			a->initializer = arg;
			add_symbol(&arg_decl, a);
		} else if (name) {
			clone_symbol_fields(a, name);
			a->inline_arg = 1;
			a->type_accessed_syms =
				dup_symbol_list(name->type_accessed_syms);
			a->evaluated = 0;
			a->initializer = arg;
			add_symbol(&arg_decl, a);
		} else {
			// This may create a node of a node but it will
			// be resolved later when the corresponding
			// STMT_DECLARATION will be evaluated.
			a->ctype.base_type = arg->ctype;
		}

		NEXT_PTR_LIST(name);
		NEXT_PTR_LIST(raw_name);
	} END_FOR_EACH_PTR(arg);
	FINISH_PTR_LIST(raw_name);
	FINISH_PTR_LIST(name);

	{
		struct scope *saved_fn_scope = current_copy_fn_scope;
		struct symbol_list *saved_copied_types = current_copied_types;
		bool saved_reeval = copy_saw_reeval;

		copy_saw_reeval = false;
		current_copy_fn_scope = fn->inline_stmt->ret ?
					fn->inline_stmt->ret->scope : NULL;
		current_copied_types = NULL;
		pin_unreplaced_local_tags(sym, fn);

		FOR_EACH_PTR(arg_decl, name) {
			struct symbol *old_base = name->ctype.base_type;
			struct symbol *new_base = copy_type(old_base);
			name->ctype.base_type = new_base;
			name->decayed_array =
				copy_decayed_array_type(name->decayed_array);
			if (!copy_allow_unreplaced && new_base != old_base &&
			    new_base && (new_base->bit_size < 0 || !new_base->examined))
				name->examined = 0;
		} END_FOR_EACH_PTR(name);

		copy_statement(fn->inline_stmt, stmt);
		sync_copied_ret_symbol(stmt->ret, fn);

		unset_replace_list(current_copied_types);
		free_ptr_list(&current_copied_types);
		current_copied_types = saved_copied_types;
		current_copy_fn_scope = saved_fn_scope;
		copy_saw_reeval = saved_reeval;
	}

	if (arg_decl) {
		struct statement *decl = alloc_statement(expr->pos, STMT_DECLARATION);
		if (fn->kr_args) {
			FOR_EACH_PTR(arg_decl, name) {
				name->initializer = cast_kr_inline_arg(name->initializer, name);
			} END_FOR_EACH_PTR(name);
		}
		decl->declaration = arg_decl;
		stmt->args = decl;
	}
	stmt->inline_fn = sym;

	FOR_EACH_PTR(raw_replaced, raw_name) {
		raw_name->replace = NULL;
	} END_FOR_EACH_PTR(raw_name);
	free_ptr_list(&raw_replaced);
	unset_replace_list(fn_symbol_list);
	free_ptr_list(&fn_symbol_list);

	return 1;
}

void uninline(struct symbol *sym)
{
	struct symbol *fn = sym->ctype.base_type;
	struct symbol_list *arg_list = fn->arguments;
	struct symbol_list *raw_args =
		sym->preamble_raw_fn ? sym->preamble_raw_fn->arguments : NULL;
	struct scope *saved_fn_scope = current_copy_fn_scope;
	struct symbol_list *saved_copied_types = current_copied_types;
	bool saved_reeval = copy_saw_reeval;
	struct symbol *p, *raw_p;

	sym->symbol_list = create_symbol_list(sym->inline_symbol_list);
	PREPARE_PTR_LIST(raw_args, raw_p);
	FOR_EACH_PTR(arg_list, p) {
		p->pseudo = NULL;
		p->replace = p;
		if (raw_p && raw_p != p && raw_p->ident)
			raw_p->replace = p;
		NEXT_PTR_LIST(raw_p);
	} END_FOR_EACH_PTR(p);
	FINISH_PTR_LIST(raw_p);
	copy_saw_reeval = false;
	current_copy_fn_scope = fn->inline_stmt->ret ?
				fn->inline_stmt->ret->scope : NULL;
	current_copied_types = NULL;
	pin_unreplaced_local_tags(sym, fn);
	fn->stmt = alloc_statement(fn->pos, STMT_COMPOUND);
	copy_statement(fn->inline_stmt, fn->stmt);
	sync_copied_ret_symbol(fn->stmt->ret, fn);
	unset_replace_list(current_copied_types);
	free_ptr_list(&current_copied_types);
	current_copied_types = saved_copied_types;
	current_copy_fn_scope = saved_fn_scope;
	copy_saw_reeval = saved_reeval;
	unset_replace_list(sym->symbol_list);
	unset_replace_list(arg_list);
	FOR_EACH_PTR(raw_args, raw_p) {
		if (raw_p)
			raw_p->replace = NULL;
	} END_FOR_EACH_PTR(raw_p);
}
