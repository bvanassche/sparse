/*
 * Symbol lookup and handling.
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
#include <assert.h>
#include <limits.h>

#include "lib.h"
#include "allocate.h"
#include "token.h"
#include "parse.h"
#include "symbol.h"
#include "scope.h"
#include "expression.h"
#include "evaluate.h"

#include "target.h"
#include "utils.h"

/*
 * Secondary symbol list for stuff that needs to be output because it
 * was used. 
 */
struct symbol_list *translation_unit_used_list = NULL;
struct symbol_list *translation_unit_replayed_list = NULL;

struct access_tracker {
	struct symbol_list *syms;
	unsigned int depth;
};

static struct access_tracker type_access_tracker;
static struct access_tracker eval_access_tracker;
static struct access_tracker eval_call_tracker;

static void add_unique_symbol(struct symbol_list **list, struct symbol *sym)
{
	struct symbol *s;

	FOR_EACH_PTR(*list, s) {
		if (s == sym)
			return;
	} END_FOR_EACH_PTR(s);
	add_symbol(list, sym);
}

static void push_access_frame(struct access_tracker *tracker,
			      struct access_frame *frame,
			      const struct symbol *sym,
			      bool save_inline)
{
	bool save = deferring_duplicate_checks || in_preamble(sym) ||
		    (save_inline && (sym->ctype.modifiers & MOD_INLINE));

	frame->active = save || tracker->depth > 0;
	frame->save_on_sym = save;
	if (!frame->active)
		return;
	frame->saved_syms = tracker->syms;
	tracker->syms = NULL;
	tracker->depth++;
}

static void pop_access_frame(struct access_tracker *tracker,
			     struct access_frame *frame,
			     struct symbol_list **sym_list)
{
	struct symbol_list *collected;
	struct symbol *s;

	if (!frame->active)
		return;
	collected = tracker->syms;
	tracker->depth--;
	tracker->syms = frame->saved_syms;
	FOR_EACH_PTR(collected, s) {
		if (frame->save_on_sym)
			add_unique_symbol(sym_list, s);
		if (tracker->depth)
			add_unique_symbol(&tracker->syms, s);
	} END_FOR_EACH_PTR(s);
	free_ptr_list(&collected);
}

void record_access_frames(struct symbol *sym)
{
	if (type_access_tracker.depth)
		add_unique_symbol(&type_access_tracker.syms, sym);
	if (eval_access_tracker.depth)
		add_unique_symbol(&eval_access_tracker.syms, sym);
}

void record_call_frames(struct symbol *sym)
{
	if (eval_call_tracker.depth)
		add_unique_symbol(&eval_call_tracker.syms, sym);
}

void push_eval_access_frame(struct access_frame *frame,
			    const struct symbol *sym)
{
	push_access_frame(&eval_access_tracker, frame, sym, true);
}

void pop_eval_access_frame(struct access_frame *frame, struct symbol *sym)
{
	pop_access_frame(&eval_access_tracker, frame, &sym->accessed_syms);
}

void push_eval_call_frame(struct access_frame *frame,
			  const struct symbol *sym)
{
	push_access_frame(&eval_call_tracker, frame, sym, true);
}

void pop_eval_call_frame(struct access_frame *frame, struct symbol *sym)
{
	pop_access_frame(&eval_call_tracker, frame, &sym->called_syms);
}

static void isolate_tracker(struct access_tracker *tracker,
			    struct access_frame *frame)
{
	frame->saved_syms = tracker->syms;
	frame->saved_depth = tracker->depth;
	tracker->syms = NULL;
	tracker->depth = 0;
}

static void restore_tracker(struct access_tracker *tracker,
			    const struct access_frame *frame)
{
	tracker->syms = frame->saved_syms;
	tracker->depth = frame->saved_depth;
}

void isolate_access_frames(struct access_frame_state *state)
{
	isolate_tracker(&eval_access_tracker, &state->eval);
	isolate_tracker(&eval_call_tracker, &state->call);
	isolate_tracker(&type_access_tracker, &state->type);
}

void restore_access_frames(const struct access_frame_state *state)
{
	restore_tracker(&type_access_tracker, &state->type);
	restore_tracker(&eval_call_tracker, &state->call);
	restore_tracker(&eval_access_tracker, &state->eval);
}

static bool is_preamble_non_inline_decl(const struct symbol *sym)
{
	unsigned long mods = sym->ctype.modifiers;

	if (mods & MOD_INLINE)
		return false;
	return (mods & (MOD_TOPLEVEL | MOD_EXTERN)) ||
	       (mods & MOD_STATIC);
}

/*
 * Find the preamble definition whose recorded accesses should be replayed for
 * @sym: either a non-inline preamble function body or a preamble object
 * declaration with an initializer / recorded accesses or direct inline calls.
 */
static struct symbol *preamble_static_def(struct symbol *sym)
{
	struct symbol *def = current_tu_definition(sym);
	struct symbol *base, *root, *p, *s, *fallback = NULL;

	if (!def) {
		for (def = sym; def && !in_preamble(def);
		     def = def->same_symbol)
			;
	}
	if (!def || !in_preamble(def) || (def->ctype.modifiers & MOD_INLINE))
		return NULL;
	base = def->ctype.base_type;
	if (base && base->type == SYM_FN)
		return base->stmt ? def : NULL;
	if (def->initializer)
		return (def->accessed_syms || def->called_syms) ? def : NULL;
	if (def->accessed_syms || def->called_syms)
		fallback = def;
	root = def;
	for (p = def->same_symbol; p && in_preamble(p); p = p->same_symbol) {
		root = p;
		if (p->initializer)
			return (p->accessed_syms || p->called_syms) ? p : fallback;
		if (!fallback && (p->accessed_syms || p->called_syms))
			fallback = p;
	}
	if (def->ident) {
		for (s = def->ident->symbols; s; s = s->next_id) {
			if (s->namespace != NS_SYMBOL || s == def ||
			    !in_preamble(s))
				continue;
			for (p = s; p && p != root; p = p->same_symbol)
				;
			if (!p)
				continue;
			if (s->initializer)
				return (s->accessed_syms || s->called_syms) ? s : fallback;
			if (!fallback && (s->accessed_syms || s->called_syms))
				fallback = s;
		}
	}
	return fallback;
}

void replay_called_symbol(struct symbol *sym)
{
	struct symbol *def, *s;

	if (!sym || !(sym->ctype.modifiers & MOD_INLINE))
		return;
	if (deferring_duplicate_checks) {
		record_call_frames(sym);
		return;
	}
	if (sym->call_replayed_gen == input_stream_tu_gen)
		return;
	sym->call_replayed_gen = input_stream_tu_gen;

	def = current_tu_definition(sym);
	if (def && !in_earlier_translation_unit(def)) {
		if (!in_preamble(def))
			return;
		if (def != sym) {
			FOR_EACH_PTR(def->accessed_syms, s) {
				access_symbol(s);
			} END_FOR_EACH_PTR(s);
			FOR_EACH_PTR(def->called_syms, s) {
				replay_called_symbol(s);
			} END_FOR_EACH_PTR(s);
		}
	}
	FOR_EACH_PTR(sym->accessed_syms, s) {
		access_symbol(s);
	} END_FOR_EACH_PTR(s);
	FOR_EACH_PTR(sym->called_syms, s) {
		replay_called_symbol(s);
	} END_FOR_EACH_PTR(s);
}

/*
 * A non-inline function or object defined in the -include preamble is
 * evaluated and expanded only once, before the first translation unit is
 * parsed. Hence a reference from its body or initializer (directly or via a
 * preamble inline helper) to a static function defined later in a translation
 * unit (e.g. as static inline) neither is inlined nor causes the definition to
 * be accessed. Replay the accesses and direct inline calls recorded for such a
 * preamble symbol once per translation unit that accesses it.
 */
static void replay_preamble_static_fn(struct symbol *sym)
{
	struct access_frame_state saved;
	struct symbol *def, *s;

	if (!input_stream_tu_gen || deferring_duplicate_checks)
		return;
	def = preamble_static_def(sym);
	if (!def)
		return;
	if (def->replayed_gen == input_stream_tu_gen)
		return;
	def->replayed_gen = input_stream_tu_gen;

	isolate_access_frames(&saved);
	FOR_EACH_PTR(def->accessed_syms, s) {
		access_symbol(s);
	} END_FOR_EACH_PTR(s);
	FOR_EACH_PTR(def->called_syms, s) {
		replay_called_symbol(s);
	} END_FOR_EACH_PTR(s);
	restore_access_frames(&saved);
}

void track_preamble_static_access(struct symbol *sym, bool replay)
{
	if (!is_preamble_non_inline_decl(sym))
		return;
	if (in_preamble(sym))
		record_access_frames(sym);
	if (replay)
		replay_preamble_static_fn(sym);
}

/*
 * If the symbol is an inline symbol, add it to the list of symbols to parse
 */
void access_symbol(struct symbol *sym)
{
	if (expand_uneval_depth)
		return;
	if (sym->ctype.modifiers & MOD_INLINE) {
		struct symbol *def;

		record_access_frames(sym);
		if (!sym->accessed) {
			add_symbol(&translation_unit_used_list, sym);
			sym->accessed = 1;
			sym->replayed_gen = input_stream_tu_gen;
		} else if (!deferring_duplicate_checks &&
			   sym->replayed_gen != input_stream_tu_gen &&
			   in_preamble(sym)) {
			sym->replayed_gen = input_stream_tu_gen;
			add_symbol(&translation_unit_replayed_list, sym);
		}
		def = current_tu_definition(sym);
		if (def && def != sym &&
		    !in_earlier_translation_unit(def) &&
		    (def->ctype.modifiers & MOD_INLINE))
			access_symbol(def);
	} else {
		unsigned long mods = sym->ctype.modifiers;
		bool is_static_decl = is_preamble_non_inline_decl(sym);

		track_preamble_static_access(sym, true);
		if ((mods & (MOD_TOPLEVEL | MOD_EXTERN)) &&
		    sym->ctype.base_type &&
		    sym->ctype.base_type->type == SYM_FN &&
		    !sym->ctype.base_type->stmt) {
			struct symbol *def = current_tu_definition(sym);

			if (def && def != sym &&
			    !in_earlier_translation_unit(def) &&
			    (def->ctype.modifiers & MOD_INLINE)) {
				if (!is_static_decl && in_preamble(sym))
					record_access_frames(sym);
				access_symbol(def);
			}
		}
	}
}

struct symbol *lookup_symbol(struct ident *ident, enum namespace ns)
{
	struct symbol *sym;

	for (sym = ident->symbols; sym; sym = sym->next_id) {
		if ((sym->namespace & ns) &&
		    ((sym->namespace == NS_STRUCT &&
		      sym->scope == global_scope) ||
		     !in_earlier_translation_unit(sym))) {
			sym->used = 1;
			return sym;
		}
	}
	return NULL;
}

struct context *alloc_context(void)
{
	return __alloc_context(0);
}

struct symbol *alloc_symbol(struct position pos, int type)
{
	struct symbol *sym = __alloc_symbol(0);
	sym->type = type;
	sym->pos = pos;
	sym->endpos.type = 0;
	return sym;
}

struct struct_union_info {
	unsigned long max_align;
	unsigned long long bit_size;
	int align_size;
	char has_flex_array;
	bool packed;
	bool has_error;
	struct symbol *flex_array;
};

/*
 * Unions are fairly easy to lay out ;)
 */
static void lay_out_union(struct symbol *sym, struct struct_union_info *info)
{
	if (sym->bit_size < 0 && is_array_type(sym)) {
		sparse_error(sym->pos, "flexible array member '%s' in a union", show_ident(sym->ident));
		info->has_error = true;
	}

	if (sym->bit_size > 0 && (unsigned long long)sym->bit_size > info->bit_size)
		info->bit_size = sym->bit_size;

	sym->offset = 0;
}

static int bitfield_base_size(struct symbol *sym)
{
	if (sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	if (sym->type == SYM_BITFIELD)
		sym = sym->ctype.base_type;
	if (sym->bit_size < bits_in_char)
		return bits_in_char;
	return sym->bit_size;
}

/*
 * Structures are a bit more interesting to lay out
 */
static void lay_out_struct(struct symbol *sym, struct struct_union_info *info)
{
	unsigned long long bit_size, align_bit_mask;
	unsigned long alignment;
	int base_size;

	bit_size = info->bit_size;
	base_size = sym->bit_size; 

	/*
	 * If the member is unsized, either it's a flexible array or
	 * it's invalid and a warning has already been issued.
	 */
	if (base_size < 0) {
		if (!is_array_type(sym))
			return;
		base_size = 0;
		info->flex_array = sym;
	}

	bool packed = info->packed || sym->packed;

	alignment = packed ? (sym->explicit_alignment ? : 1) : sym->ctype.alignment;
	align_bit_mask = (unsigned long long)bytes_to_bits(alignment) - 1;

	/*
	 * Bitfields have some very special rules..
	 */
	if (is_bitfield_type(sym)) {
		unsigned long long bit_offset = 0;

		if (!base_size) {
			unsigned long unit_align = sym->ctype.alignment;

			if (sym->packed) {
				unit_align = sym->typedef_alignment ? :
					sym->ctype.base_type->ctype.alignment;
				if (sym->explicit_alignment > unit_align)
					unit_align = sym->explicit_alignment;
			}
			unsigned long long unit_mask =
				(unsigned long long)bytes_to_bits(unit_align) - 1;

			bit_size = (bit_size + unit_mask) & ~unit_mask;
		} else {
			unsigned int bf_align = sym->explicit_alignment;
			const struct symbol *bf = sym->type == SYM_NODE ?
				sym->ctype.base_type : sym;
			const struct symbol *bf_base = bf &&
				bf->type == SYM_BITFIELD && bf->ctype.base_type ?
				bf->ctype.base_type : sym->ctype.base_type;

			if (!packed &&
			    sym->typedef_alignment > bf_base->ctype.alignment &&
			    sym->typedef_alignment > bf_align)
				bf_align = sym->typedef_alignment;
			if (bf_align) {
				unsigned long long align_mask =
					(unsigned long long)bytes_to_bits(bf_align) - 1;

				bit_size = (bit_size + align_mask) & ~align_mask;
			}
			bit_offset = bit_size & align_bit_mask;
			int room = bitfield_base_size(sym) - bit_offset;

			if (base_size > room && !packed) {
				bit_size = (bit_size + align_bit_mask) & ~align_bit_mask;
				bit_offset = 0;
			}
		}
		if (bit_size > (unsigned long long)INT_MAX - base_size) {
			info->has_error = true;
			sym->offset = 0;
			info->bit_size = bit_size;
			return;
		}
		sym->offset = bits_to_bytes(bit_size - bit_offset);
		sym->bit_offset = bit_offset;
		sym->ctype.base_type->bit_offset = bit_offset;
		info->bit_size = bit_size + base_size;
		// warning (sym->pos, "bitfield: offset=%d:%d  size=:%d", sym->offset, sym->bit_offset, width);

		if (packed && sym->type == SYM_NODE)
			sym->packed = 1;
		return;
	}

	/*
	 * Otherwise, just align it right and add it up..
	 */
	bit_size = (bit_size + align_bit_mask) & ~align_bit_mask;
	if (bit_size > (unsigned long long)INT_MAX - base_size) {
		info->has_error = true;
		sym->offset = 0;
		info->bit_size = bit_size + base_size;
		return;
	}
	sym->offset = bits_to_bytes(bit_size);

	info->bit_size = bit_size + base_size;
	// warning (sym->pos, "regular: offset=%d", sym->offset);
}

///
// propagate properties of anonymous structs or unions into their members.
//
// :note: GCC seems to only propagate the qualifiers.
// :note: clang doesn't propagate anything at all.
static void examine_anonymous_member_rec(struct symbol *sym,
					 const struct sym_visit_frame *active)
{
	unsigned long mod;
	struct sym_visit_frame frame;
	struct symbol *sub;

	if (!sym)
		return;
	mod = sym->ctype.modifiers & MOD_QUALIFIER;
	if (sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	if (!sym || (sym->type != SYM_STRUCT && sym->type != SYM_UNION))
		return;

	if (sym_visit_active(active, sym))
		return;

	frame.sym = sym;
	frame.prev = active;

	FOR_EACH_PTR(sym->symbol_list, sub) {
		assert(sub->type == SYM_NODE);
		sub->ctype.modifiers |= mod;

		// if nested, propagate all the way down
		if (!sub->ident)
			examine_anonymous_member_rec(sub, &frame);
	} END_FOR_EACH_PTR(sub);
}

static void examine_anonymous_member(struct symbol *sym)
{
	examine_anonymous_member_rec(sym, NULL);
}

unsigned int tag_def_gen = 1;
unsigned int preamble_tag_def_gen = 1;
static bool tu_layout_frozen;

void bump_tag_def_gen(void)
{
	if (!++tag_def_gen)
		tag_def_gen = 1;
}

void unfreeze_tu_layouts(void)
{
	if (!tu_layout_frozen)
		return;
	tu_layout_frozen = false;
	bump_tag_def_gen();
}

static bool is_layout_frozen(const struct symbol *sym)
{
	if (!sym->layout_frozen)
		return false;
	return sym->frozen_tu_gen == 0 ||
	       sym->frozen_tu_gen == input_stream_tu_gen;
}

bool sym_will_reexamine(const struct symbol *sym)
{
	if (!sym)
		return false;
	if (!sym->examined)
		return true;
	return sym->needs_reexam && sym->examined_gen != tag_def_gen &&
	       !is_layout_frozen(sym);
}

static bool mark_layout_frozen(struct symbol *sym, unsigned int tu_gen)
{
	if (sym->layout_frozen &&
	    (sym->frozen_tu_gen == 0 || sym->frozen_tu_gen == tu_gen))
		return false;
	sym->layout_frozen = 1;
	sym->frozen_tu_gen = tu_gen;
	if (tu_gen)
		tu_layout_frozen = true;
	return true;
}

/*
 * Once an aggregate's layout has been committed into an evaluated
 * initializer's EXPR_POS byte offsets, do not retroactively re-lay out that
 * aggregate (or its directly embedded sub-aggregates) if a referenced tag
 * later completes with different attributes. Non-preamble freezes are scoped
 * to @tu_gen so a TU-local initializer does not prevent tag re-examination in
 * later translation units; @tu_gen == 0 freezes permanently across TUs.
 */
void freeze_aggregate_layout(struct symbol *sym, unsigned int tu_gen)
{
	struct symbol *member;

	if (!sym)
		return;
	switch (sym->type) {
	case SYM_NODE:
		if (sym->needs_reexam)
			mark_layout_frozen(sym, tu_gen);
		freeze_aggregate_layout(sym->ctype.base_type, tu_gen);
		break;
	case SYM_ARRAY:
		if (!sym->needs_reexam)
			return;
		if (!mark_layout_frozen(sym, tu_gen))
			return;
		freeze_aggregate_layout(sym->ctype.base_type, tu_gen);
		break;
	case SYM_STRUCT:
	case SYM_UNION:
		if (!sym->defined || !sym->needs_reexam)
			return;
		if (!mark_layout_frozen(sym, tu_gen))
			return;
		FOR_EACH_PTR(sym->symbol_list, member) {
			freeze_aggregate_layout(member, tu_gen);
		} END_FOR_EACH_PTR(member);
		break;
	default:
		break;
	}
}

static bool needs_reexamination(struct symbol *sym)
{
	if (!sym)
		return false;
	if (!sym->examined || sym->needs_reexam)
		return true;
	if (sym->defined)
		return false;
	return sym->type == SYM_STRUCT || sym->type == SYM_UNION ||
	       sym->type == SYM_ENUM;
}

static bool expr_has_reexam_type_rec(struct expression *expr,
				     struct symbol_list **visited, int depth);

static bool sym_needs_reexam_rec(struct symbol *sym,
				 struct symbol_list **visited, int depth)
{
	if (!sym || depth > 32)
		return false;
	if (sym->reexam_visited)
		return false;
	sym->reexam_visited = 1;
	add_symbol(visited, sym);
	if (sym->needs_reexam)
		return true;

	switch (sym->type) {
	case SYM_ENUM:
		return !sym->defined;
	case SYM_NODE:
		if (sym->decayed_array &&
		    sym_needs_reexam_rec(sym->decayed_array, visited, depth + 1))
			return true;
		return sym_needs_reexam_rec(sym->ctype.base_type, visited, depth + 1);
	case SYM_PTR:
	case SYM_BITFIELD:
	case SYM_RESTRICT:
	case SYM_FOULED:
		return sym_needs_reexam_rec(sym->ctype.base_type, visited, depth + 1);
	case SYM_ARRAY:
		if (sym->array_size &&
		    expr_has_reexam_type_rec(sym->array_size, visited, depth + 1))
			return true;
		return sym_needs_reexam_rec(sym->ctype.base_type, visited, depth + 1);
	case SYM_STRUCT:
	case SYM_UNION: {
		struct symbol *member;
		if (!sym->defined)
			return true;
		if (!sym->examined) {
			FOR_EACH_PTR(sym->symbol_list, member) {
				if (sym_needs_reexam_rec(member, visited, depth + 1))
					return true;
			} END_FOR_EACH_PTR(member);
		}
		return false;
	}
	case SYM_FN: {
		struct symbol *arg;
		if (sym_needs_reexam_rec(sym->ctype.base_type, visited, depth + 1))
			return true;
		FOR_EACH_PTR(sym->arguments, arg) {
			if (sym_needs_reexam_rec(arg, visited, depth + 1))
				return true;
		} END_FOR_EACH_PTR(arg);
		return false;
	}
	case SYM_TYPEOF:
	case SYM_TYPEOF_UNQUAL:
		return sym->initializer ?
			expr_has_reexam_type_rec(sym->initializer, visited, depth + 1) :
			sym_needs_reexam_rec(sym->ctype.base_type, visited, depth + 1);
	default:
		return false;
	}
}

static bool stmt_has_reexam_type_rec(struct statement *stmt,
				     struct symbol_list **visited, int depth)
{
	if (!stmt || depth > 64)
		return false;
	switch (stmt->type) {
	case STMT_COMPOUND: {
		struct statement *s;
		if (stmt_has_reexam_type_rec(stmt->args, visited, depth + 1))
			return true;
		FOR_EACH_PTR(stmt->stmts, s) {
			if (stmt_has_reexam_type_rec(s, visited, depth + 1))
				return true;
		} END_FOR_EACH_PTR(s);
		return false;
	}
	case STMT_DECLARATION: {
		struct symbol *s;
		FOR_EACH_PTR(stmt->declaration, s) {
			if (sym_needs_reexam_rec(s, visited, 0) ||
			    expr_has_reexam_type_rec(s->initializer, visited, depth + 1))
				return true;
		} END_FOR_EACH_PTR(s);
		return false;
	}
	case STMT_EXPRESSION:
		return expr_has_reexam_type_rec(stmt->expression, visited, depth + 1);
	case STMT_RETURN:
		return expr_has_reexam_type_rec(stmt->ret_value, visited, depth + 1);
	case STMT_IF:
		return expr_has_reexam_type_rec(stmt->if_conditional, visited, depth + 1) ||
		       stmt_has_reexam_type_rec(stmt->if_true, visited, depth + 1) ||
		       stmt_has_reexam_type_rec(stmt->if_false, visited, depth + 1);
	case STMT_ITERATOR: {
		struct symbol *s;
		FOR_EACH_PTR(stmt->iterator_syms, s) {
			if (sym_needs_reexam_rec(s, visited, 0) ||
			    expr_has_reexam_type_rec(s->initializer, visited, depth + 1))
				return true;
		} END_FOR_EACH_PTR(s);
		return stmt_has_reexam_type_rec(stmt->iterator_pre_statement, visited, depth + 1) ||
		       expr_has_reexam_type_rec(stmt->iterator_pre_condition, visited, depth + 1) ||
		       stmt_has_reexam_type_rec(stmt->iterator_statement, visited, depth + 1) ||
		       stmt_has_reexam_type_rec(stmt->iterator_post_statement, visited, depth + 1) ||
		       expr_has_reexam_type_rec(stmt->iterator_post_condition, visited, depth + 1);
	}
	case STMT_SWITCH:
		return expr_has_reexam_type_rec(stmt->switch_expression, visited, depth + 1) ||
		       stmt_has_reexam_type_rec(stmt->switch_statement, visited, depth + 1);
	case STMT_CASE:
		return expr_has_reexam_type_rec(stmt->case_expression, visited, depth + 1) ||
		       expr_has_reexam_type_rec(stmt->case_to, visited, depth + 1) ||
		       stmt_has_reexam_type_rec(stmt->case_statement, visited, depth + 1);
	case STMT_LABEL:
		return stmt_has_reexam_type_rec(stmt->label_statement, visited, depth + 1);
	case STMT_GOTO:
		return expr_has_reexam_type_rec(stmt->goto_expression, visited, depth + 1);
	case STMT_CONTEXT:
		return expr_has_reexam_type_rec(stmt->expression, visited, depth + 1) ||
		       expr_has_reexam_type_rec(stmt->context, visited, depth + 1);
	case STMT_RANGE:
		return expr_has_reexam_type_rec(stmt->range_expression, visited, depth + 1) ||
		       expr_has_reexam_type_rec(stmt->range_low, visited, depth + 1) ||
		       expr_has_reexam_type_rec(stmt->range_high, visited, depth + 1);
	default:
		return false;
	}
}

static bool expr_has_reexam_type_rec(struct expression *expr,
				     struct symbol_list **visited, int depth)
{
	if (!expr || depth > 64)
		return false;
	if (sym_needs_reexam_rec(expr->ctype, visited, 0))
		return true;

	switch (expr->type) {
	case EXPR_SYMBOL: {
		struct symbol *sym = expr->symbol;
		if (!sym)
			return false;
		if (sym_needs_reexam_rec(sym, visited, 0))
			return true;
		if (!sym->ident && sym->initializer)
			return expr_has_reexam_type_rec(sym->initializer, visited, depth + 1);
		return false;
	}
	case EXPR_INITIALIZER: {
		struct expression *e;
		FOR_EACH_PTR(expr->expr_list, e) {
			if (expr_has_reexam_type_rec(e, visited, depth + 1))
				return true;
		} END_FOR_EACH_PTR(e);
		return false;
	}
	case EXPR_POS:
		return expr_has_reexam_type_rec(expr->init_expr, visited, depth + 1);
	case EXPR_IDENTIFIER:
		return expr_has_reexam_type_rec(expr->ident_expression, visited, depth + 1);
	case EXPR_INDEX:
		return expr_has_reexam_type_rec(expr->idx_expression, visited, depth + 1);
	case EXPR_PREOP:
	case EXPR_POSTOP:
		return expr_has_reexam_type_rec(expr->unop, visited, depth + 1);
	case EXPR_DEREF:
		return expr_has_reexam_type_rec(expr->deref, visited, depth + 1);
	case EXPR_SLICE:
		return expr_has_reexam_type_rec(expr->base, visited, depth + 1);
	case EXPR_BINOP:
	case EXPR_LOGICAL:
	case EXPR_COMPARE:
	case EXPR_COMMA:
	case EXPR_ASSIGNMENT:
		return expr_has_reexam_type_rec(expr->left, visited, depth + 1) ||
		       expr_has_reexam_type_rec(expr->right, visited, depth + 1);
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
	case EXPR_SIZEOF:
	case EXPR_PTRSIZEOF:
	case EXPR_ALIGNOF:
		return sym_needs_reexam_rec(expr->cast_type, visited, 0) ||
		       expr_has_reexam_type_rec(expr->cast_expression, visited, depth + 1);
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		return expr_has_reexam_type_rec(expr->conditional, visited, depth + 1) ||
		       expr_has_reexam_type_rec(expr->cond_true, visited, depth + 1) ||
		       expr_has_reexam_type_rec(expr->cond_false, visited, depth + 1);
	case EXPR_OFFSETOF:
		return sym_needs_reexam_rec(expr->in, visited, 0) ||
		       expr_has_reexam_type_rec(expr->down, visited, depth + 1) ||
		       (expr->op == '[' &&
			expr_has_reexam_type_rec(expr->index, visited, depth + 1));
	case EXPR_CALL: {
		struct expression *arg;
		if (expr_has_reexam_type_rec(expr->fn, visited, depth + 1))
			return true;
		FOR_EACH_PTR(expr->args, arg) {
			if (expr_has_reexam_type_rec(arg, visited, depth + 1))
				return true;
		} END_FOR_EACH_PTR(arg);
		return false;
	}
	case EXPR_STATEMENT:
		return stmt_has_reexam_type_rec(expr->statement, visited, depth + 1);
	case EXPR_GENERIC: {
		struct type_expression *m;
		if (expr_has_reexam_type_rec(expr->control, visited, depth + 1) ||
		    expr_has_reexam_type_rec(expr->def, visited, depth + 1))
			return true;
		for (m = expr->map; m; m = m->next) {
			if (sym_needs_reexam_rec(m->type, visited, 0) ||
			    expr_has_reexam_type_rec(m->expr, visited, depth + 1))
				return true;
		}
		return false;
	}
	case EXPR_TYPE:
		return sym_needs_reexam_rec(expr->symbol, visited, 0);
	case EXPR_HAS_ATTRIBUTE:
		return sym_needs_reexam_rec(expr->has_attr_sym, visited, 0) ||
		       expr_has_reexam_type_rec(expr->has_attr_expr, visited, depth + 1);
	default:
		return false;
	}
}

static void clear_reexam_visited(struct symbol_list **visited)
{
	struct symbol *s;

	FOR_EACH_PTR(*visited, s) {
		s->reexam_visited = 0;
	} END_FOR_EACH_PTR(s);
	free_ptr_list(visited);
}

bool sym_needs_reexam(struct symbol *sym)
{
	struct symbol_list *visited = NULL;
	bool ret = sym_needs_reexam_rec(sym, &visited, 0);

	clear_reexam_visited(&visited);
	return ret;
}

bool expr_has_reexam_type(struct expression *expr)
{
	struct symbol_list *visited = NULL;
	bool ret = expr_has_reexam_type_rec(expr, &visited, 0);

	clear_reexam_visited(&visited);
	return ret;
}

/* The struct and union types whose layout is being computed. */
static const struct sym_visit_frame *struct_layout_stack;

/*
 * Whether @member contains, by value and possibly through arrays, a struct
 * or union whose layout is still being computed. Such an (invalid) member
 * makes the enclosing struct or union contain itself, directly or through
 * other structs or unions. Report it like GCC: as a member of incomplete
 * type, since the contained type is not complete at that point.
 */
static bool member_contains_itself(struct symbol *member)
{
	struct symbol *type = member->ctype.base_type;
	bool array = false;

	while (type && (type->type == SYM_NODE || type->type == SYM_ARRAY)) {
		if (type->type == SYM_ARRAY)
			array = true;
		type = type->ctype.base_type;
	}
	if (!type || (type->type != SYM_STRUCT && type->type != SYM_UNION) ||
	    !sym_visit_active(struct_layout_stack, type))
		return false;
	if (array)
		sparse_error(member->pos,
			     "array type has incomplete element type '%s'",
			     show_typename(type));
	else if (member->ident)
		sparse_error(member->pos, "field '%s' has incomplete type '%s'",
			     show_ident(member->ident), show_typename(type));
	else
		sparse_error(member->pos,
			     "unnamed field has incomplete type '%s'",
			     show_typename(type));
	return true;
}

struct type_warn_frame {
	struct type_warn_frame *prev;
	bool has_suppressed;
};

static struct type_warn_frame *type_warn_stack;

static bool type_warnings_suppressed(void)
{
	return eval_warnings_suppressed();
}

static bool type_diagnostics_suppressed(void)
{
	return type_warnings_suppressed() || suppress_errors;
}

static void mark_type_warn_stack(void)
{
	if (type_warn_stack)
		type_warn_stack->has_suppressed = true;
}

struct replay_type_frame {
	struct symbol *sym;
	struct replay_type_frame *prev;
	struct symbol_list *cycle_syms;
	bool hit_cycle;
};

static struct replay_type_frame *replay_type_stack;

static bool type_warn_blocked(void)
{
	return has_error && !Wsparse_error;
}

static bool on_replay_type_stack(const struct symbol *sym)
{
	const struct replay_type_frame *f;

	for (f = replay_type_stack; f; f = f->prev) {
		if (f->sym == sym)
			return true;
	}
	return false;
}

static void warn_or_defer_flex_array(struct symbol *sym, bool nested)
{
	if (type_warnings_suppressed() || type_warn_blocked()) {
		if (suppress_type_warn_defer) {
			sym->flex_array_warned = 1;
			return;
		}
		sym->suppressed_type_warn = 1;
		if (nested)
			sym->nested_flex_warn_pending = 1;
		else
			sym->array_flex_warn_pending = 1;
		mark_type_warn_stack();
		return;
	}
	warning(sym->pos, nested ? "nested flexible array" :
				   "array of flexible structures");
	sym->flex_array_warned = 1;
	if (nested)
		sym->nested_flex_warn_pending = 0;
	else
		sym->array_flex_warn_pending = 0;
}

static void warn_or_defer_vla(struct symbol *sym, struct position pos)
{
	if (type_warnings_suppressed() || type_warn_blocked()) {
		if (suppress_type_warn_defer) {
			sym->vla_warned = 1;
			return;
		}
		sym->suppressed_type_warn = 1;
		sym->vla_warn_pending = 1;
		mark_type_warn_stack();
		return;
	}
	warning(pos, "Variable length array is used.");
	sym->vla_warned = 1;
	sym->vla_warn_pending = 0;
}

static struct symbol *array_bound_bitwise_type(const struct expression *bound)
{
	struct symbol *b;

	if (!bound || !valid_type(bound->ctype))
		return NULL;
	b = bound->ctype;
	while (b && (b->type == SYM_NODE || b->type == SYM_ENUM))
		b = b->ctype.base_type;
	if (!b || (b->type != SYM_RESTRICT && b->type != SYM_FOULED))
		return NULL;
	if (b->type == SYM_FOULED)
		b = b->ctype.base_type;
	return b;
}

static void emit_array_bitwise_warning(struct symbol *sym,
				       const struct expression *bound)
{
	struct symbol *b = array_bound_bitwise_type(bound);

	if (!b || sym->array_bitwise_warned)
		return;
	if (Wbitwise)
		warning(bound->pos, "%s degrades to integer", show_typename(b));
	sym->array_bitwise_warned = 1;
	sym->array_bitwise_warn_pending = 0;
	sym->array_bitwise_expr = NULL;
}

struct symbol_list **sizeof_vla_defer_list;

static void check_array_bound_bitwise(struct symbol *sym,
				      const struct expression *bound)
{
	if (!array_bound_bitwise_type(bound) || sym->array_bitwise_warned)
		return;
	if (type_warnings_suppressed() || type_warn_blocked()) {
		if (suppress_type_warn_defer) {
			sym->array_bitwise_warned = 1;
			return;
		}
		sym->suppressed_type_warn = 1;
		sym->array_bitwise_warn_pending = 1;
		sym->array_bitwise_expr = (struct expression *)bound;
		mark_type_warn_stack();
		return;
	}
	if (sizeof_type_info_depth &&
	    (sizeof_vla_defer_list || bound->type != EXPR_VALUE)) {
		sym->array_bitwise_warn_pending = 1;
		sym->array_bitwise_expr = (struct expression *)bound;
		if (sizeof_vla_defer_list) {
			add_unique_symbol(sizeof_vla_defer_list, sym);
		} else {
			sym->suppressed_type_warn = 1;
			mark_type_warn_stack();
		}
		return;
	}
	emit_array_bitwise_warning(sym, bound);
}

static const struct symbol *array_origin(const struct symbol *s)
{
	return (s && s->orig_array) ? s->orig_array : s;
}

void finish_sizeof_vla_bitwise(struct symbol_list **list,
			       struct symbol *handled_vla,
			       bool handled_unsuppressed,
			       struct symbol_list **outer_list)
{
	struct symbol *s;

	if (handled_vla && handled_unsuppressed) {
		handled_vla->array_bitwise_warn_pending = 0;
		handled_vla->array_bitwise_expr = NULL;
		handled_vla->array_bitwise_warned = 1;
	}
	if (!list || !*list)
		return;
	FOR_EACH_PTR(*list, s) {
		if (handled_unsuppressed &&
		    (s == handled_vla ||
		     (handled_vla &&
		      array_origin(s) == array_origin(handled_vla)))) {
			s->array_bitwise_warn_pending = 0;
			s->array_bitwise_expr = NULL;
			s->array_bitwise_warned = 1;
		} else if (s->array_bitwise_warn_pending &&
			   !type_warnings_suppressed() &&
			   !type_warn_blocked()) {
			emit_array_bitwise_warning(s, s->array_bitwise_expr ?:
						      s->array_size);
		} else if (s->array_bitwise_warn_pending &&
			   (type_warnings_suppressed() ||
			    type_warn_blocked())) {
			s->suppressed_type_warn = 1;
			mark_type_warn_stack();
			if (outer_list)
				add_unique_symbol(outer_list, s);
		}
	} END_FOR_EACH_PTR(s);
	free_ptr_list(list);
}

static void clear_array_reexam_state(struct symbol *sym)
{
	if (!sym || sym->type != SYM_ARRAY)
		return;
	if (sym->raw_type_expr) {
		sym->array_size = sym->raw_type_expr;
		sym->raw_type_expr = NULL;
		sym->raw_type_err_suppressed = 0;
	}
	sym->array_size_vla = 0;
	sym->vla_warn_pending = 0;
	sym->array_bitwise_warn_pending = 0;
	sym->array_flex_warn_pending = 0;
	sym->nested_flex_warn_pending = 0;
}

static void clear_replayed_typeof_warnings_rec(struct symbol *s,
					       struct sym_visit_set *vis,
					       int depth)
{
	struct symbol *m;

	if (!s || depth > 64)
		return;
	if (s->ident && (s->type == SYM_STRUCT || s->type == SYM_UNION ||
			 s->type == SYM_ENUM || s->namespace == NS_TYPEDEF))
		return;
	if (!sym_visit_insert(vis, s))
		return;
	if (s->vla_warn_pending) {
		s->vla_warn_pending = 0;
		s->vla_warned = 1;
	}
	if (s->array_flex_warn_pending) {
		s->array_flex_warn_pending = 0;
		s->flex_array_warned = 1;
	}
	if (s->nested_flex_warn_pending) {
		s->nested_flex_warn_pending = 0;
		s->flex_array_warned = 1;
	}
	if (s->array_bitwise_warn_pending &&
	    !(sizeof_type_info_depth && sizeof_vla_defer_list)) {
		s->array_bitwise_warn_pending = 0;
		s->array_bitwise_expr = NULL;
		s->array_bitwise_warned = 1;
	}
	if (s->bitfield_warn_pending)
		s->bitfield_warn_pending = 0;
	if (s->typeof_bitfield_warn_pending)
		s->typeof_bitfield_warn_pending = 0;
	if (s->type == SYM_ARRAY && s->raw_type_expr) {
		s->raw_type_expr = NULL;
		s->raw_type_err_suppressed = 0;
	}
	if (s->type == SYM_STRUCT || s->type == SYM_UNION) {
		FOR_EACH_PTR(s->symbol_list, m) {
			clear_replayed_typeof_warnings_rec(m, vis, depth + 1);
		} END_FOR_EACH_PTR(m);
	} else if (s->type == SYM_FN) {
		FOR_EACH_PTR(s->arguments, m) {
			clear_replayed_typeof_warnings_rec(m, vis, depth + 1);
		} END_FOR_EACH_PTR(m);
	}
	if (s->decayed_array)
		clear_replayed_typeof_warnings_rec(s->decayed_array, vis,
						   depth + 1);
	if (s->ctype.base_type && (s->type != SYM_PTR || s->ptr_cl_pointee))
		clear_replayed_typeof_warnings_rec(s->ctype.base_type, vis,
						   depth + 1);
	if (!s->raw_type_expr && !s->typeof_warn_src &&
	    !s->array_bitwise_warn_pending)
		s->suppressed_type_warn = 0;
}

static bool sym_has_suppressed_type_warn(const struct symbol *s)
{
	int depth = 0;

	if (!s || s == &bad_ctype)
		return true;
	while (s && depth++ < 16) {
		if (s->suppressed_type_warn)
			return true;
		if (s->type != SYM_NODE && s->type != SYM_PTR &&
		    s->type != SYM_ARRAY && s->type != SYM_TYPEOF &&
		    s->type != SYM_TYPEOF_UNQUAL)
			break;
		s = s->ctype.base_type;
	}
	return false;
}

static void clear_replayed_typeof_warnings(struct symbol *s)
{
	struct sym_visit_set vis;

	if (!s)
		return;
	sym_visit_init(&vis);
	clear_replayed_typeof_warnings_rec(s, &vis, 0);
	sym_visit_free(&vis);
}

static void replay_suppressed_type_warnings_rec(struct symbol *sym,
						bool root_will_reexam)
{
	struct replay_type_frame *f;
	struct replay_type_frame frame;
	bool will_reexam;
	bool child_reexam;
	bool keep = false;

	if (!sym || !sym->suppressed_type_warn)
		return;
	for (f = replay_type_stack; f; f = f->prev) {
		if (f->sym == sym) {
			struct replay_type_frame *p;

			for (p = replay_type_stack; p; p = p->prev) {
				p->hit_cycle = true;
				if (p == f)
					break;
			}
			return;
		}
	}
	frame.sym = sym;
	frame.prev = replay_type_stack;
	frame.cycle_syms = NULL;
	frame.hit_cycle = false;
	replay_type_stack = &frame;

	will_reexam = sym->examined && sym->needs_reexam &&
		      sym->examined_gen != tag_def_gen &&
		      !is_layout_frozen(sym);
	child_reexam = root_will_reexam && (!sym->examined || will_reexam);
	if (root_will_reexam && will_reexam)
		clear_array_reexam_state(sym);

	if (!type_warn_blocked()) {
		if (sym->nested_flex_warn_pending) {
			sym->nested_flex_warn_pending = 0;
			if (Wflexible_array_nested && !sym->flex_array_warned) {
				warning(sym->pos, "nested flexible array");
				sym->flex_array_warned = 1;
			}
		}
		if (sym->vla_warn_pending) {
			sym->vla_warn_pending = 0;
			if (Wvla && !sym->vla_warned) {
				struct position wpos = sym->array_size ?
						       sym->array_size->pos : sym->pos;
				warning(wpos, "Variable length array is used.");
				sym->vla_warned = 1;
			}
		}
		if (sym->array_flex_warn_pending) {
			sym->array_flex_warn_pending = 0;
			if (Wflexible_array_array && !sym->flex_array_warned) {
				warning(sym->pos, "array of flexible structures");
				sym->flex_array_warned = 1;
			}
		}
		if (sym->bitfield_warn_pending) {
			sym->bitfield_warn_pending = 0;
			if (Wdefault_bitfield_sign) {
				struct position wpos = sym->endpos.line ?
						       sym->endpos : sym->pos;
				warning(wpos, "dubious bitfield without explicit `signed' or `unsigned'");
			}
		}
		if (sym->typeof_bitfield_warn_pending) {
			sym->typeof_bitfield_warn_pending = 0;
			if (sym->ctype.base_type)
				warning(sym->ctype.base_type->pos,
					"typeof applied to bitfield type");
		}
	} else if (sym->nested_flex_warn_pending || sym->vla_warn_pending ||
		   sym->array_flex_warn_pending || sym->bitfield_warn_pending ||
		   sym->typeof_bitfield_warn_pending) {
		keep = true;
	}
	if (sym->raw_type_expr) {
		if (!type_warn_blocked() || sym->raw_type_err_suppressed) {
			bool warn_blocked = type_warn_blocked();
			struct expression *raw = sym->raw_type_expr;
			int saved_error = has_error;
			int saved_show_info = show_info;
			unsigned int saved_replay = suppress_replay_errors;
			unsigned int saved_emitted = emitted_errors;
			bool suppress_err = !sym->raw_type_err_suppressed;
			bool replay_suppressed = false;

			if (warn_blocked) {
				struct expression *cloned =
					clone_probe_expr_replay(raw);

				if (cloned) {
					raw = cloned;
					keep = true;
				} else {
					sym->raw_type_expr = NULL;
				}
			} else {
				sym->raw_type_expr = NULL;
			}
			sym->raw_type_err_suppressed = 0;
			if (suppress_err) {
				has_error &= ~ERROR_CURR_PHASE;
				show_info = 0;
			}
			suppress_replay_errors = suppress_err ? saved_replay + 1 : 0;
			if (sym->typeof_resolved) {
				struct symbol *raw_ctype;

				unevaluated_expr_depth++;
				raw_ctype = evaluate_expression(raw);
				unevaluated_expr_depth--;
				replay_suppressed =
					type_warn_blocked() &&
					sym_has_suppressed_type_warn(raw_ctype);
			} else {
				bool use_conservative = unevaluated_expr_depth ||
							parse_uneval_depth;

				unevaluated_expr_depth++;
				if (use_conservative)
					get_expression_value_conservative(raw);
				else
					get_expression_value_silent(raw);
				unevaluated_expr_depth--;
			}
			suppress_replay_errors = saved_replay;
			show_info = saved_show_info;
			if (suppress_err && emitted_errors == saved_emitted)
				has_error = (has_error & ~ERROR_CURR_PHASE) | saved_error;
			else
				has_error |= saved_error;
			if (sym->typeof_resolved && !warn_blocked &&
			    !replay_suppressed && !type_warn_blocked())
				clear_replayed_typeof_warnings(
					sym->ctype.base_type);
			if (!type_warn_blocked() && sym->array_bitwise_warn_pending) {
				if (sizeof_type_info_depth && sizeof_vla_defer_list)
					add_unique_symbol(sizeof_vla_defer_list, sym);
				else
					emit_array_bitwise_warning(sym, raw);
			}
		} else {
			keep = true;
		}
	}
	if (sym->array_bitwise_warn_pending) {
		if (sizeof_type_info_depth && sizeof_vla_defer_list)
			add_unique_symbol(sizeof_vla_defer_list, sym);
		else if (!type_warn_blocked())
			emit_array_bitwise_warning(sym, sym->array_bitwise_expr ?:
							sym->array_size);
		else
			keep = true;
	}
	if (sym->typeof_warn_src) {
		struct symbol *src = sym->typeof_warn_src;

		sym->typeof_warn_src = NULL;
		replay_suppressed_type_warnings_rec(src, false);
		if (src->suppressed_type_warn) {
			sym->typeof_warn_src = src;
			if (!on_replay_type_stack(src))
				keep = true;
		}
	}

	if (sym->type == SYM_STRUCT || sym->type == SYM_UNION) {
		struct symbol *member;

		FOR_EACH_PTR(sym->symbol_list, member) {
			replay_suppressed_type_warnings_rec(member,
							    child_reexam);
			if (member && member->suppressed_type_warn &&
			    !on_replay_type_stack(member))
				keep = true;
		} END_FOR_EACH_PTR(member);
	} else if (sym->type == SYM_FN) {
		struct symbol *arg;

		FOR_EACH_PTR(sym->arguments, arg) {
			bool arg_reexam = child_reexam && arg && arg->examined &&
					  arg->needs_reexam &&
					  arg->examined_gen != tag_def_gen &&
					  !is_layout_frozen(arg);

			replay_suppressed_type_warnings_rec(arg, arg_reexam);
			if (arg && arg->suppressed_type_warn &&
			    !on_replay_type_stack(arg))
				keep = true;
		} END_FOR_EACH_PTR(arg);
	}
	if (sym->decayed_array) {
		replay_suppressed_type_warnings_rec(
			sym->decayed_array,
			sym->type == SYM_PTR ? false : child_reexam);
		if (sym->decayed_array->suppressed_type_warn &&
		    !on_replay_type_stack(sym->decayed_array))
			keep = true;
	}
	if (sym->ctype.base_type) {
		replay_suppressed_type_warnings_rec(
			sym->ctype.base_type,
			sym->type == SYM_PTR ? false : child_reexam);
		if (sym->ctype.base_type->suppressed_type_warn &&
		    !on_replay_type_stack(sym->ctype.base_type))
			keep = true;
	}
	replay_type_stack = frame.prev;
	sym->suppressed_type_warn = keep ? 1 : 0;
	if (keep) {
		struct symbol *cs;

		FOR_EACH_PTR(frame.cycle_syms, cs) {
			cs->suppressed_type_warn = 1;
		} END_FOR_EACH_PTR(cs);
		free_ptr_list(&frame.cycle_syms);
	} else if (frame.hit_cycle && frame.prev) {
		struct symbol *cs;

		add_unique_symbol(&frame.prev->cycle_syms, sym);
		FOR_EACH_PTR(frame.cycle_syms, cs) {
			add_unique_symbol(&frame.prev->cycle_syms, cs);
		} END_FOR_EACH_PTR(cs);
		free_ptr_list(&frame.cycle_syms);
	} else {
		free_ptr_list(&frame.cycle_syms);
	}
}

static void replay_suppressed_type_warnings(struct symbol *sym)
{
	bool root_will_reexam;

	if (!sym || !sym->suppressed_type_warn)
		return;
	root_will_reexam = sym->examined && sym->needs_reexam &&
			   sym->examined_gen != tag_def_gen &&
			   !is_layout_frozen(sym);
	replay_suppressed_type_warnings_rec(sym, root_will_reexam);
}

static int type_uses_tu_undef_enum_vis(struct symbol *s,
				       struct sym_visit_set *vis, int depth)
{
	struct symbol *m;
	int best = 0;

	if (!s || depth > 32)
		return 0;
	if (s->tu_collapsed_restrict)
		return 2;
	switch (s->type) {
	case SYM_ENUM:
		if (in_preamble(s) && !s->defined)
			return 2;
		return tu_preamble_enum_kind(s);
	case SYM_NODE:
	case SYM_RESTRICT:
	case SYM_FOULED:
	case SYM_ARRAY:
	case SYM_BITFIELD:
		return type_uses_tu_undef_enum_vis(s->ctype.base_type, vis,
						   depth + 1);
	case SYM_FN:
		if (!sym_visit_insert(vis, s))
			return 0;
		best = type_uses_tu_undef_enum_vis(s->ctype.base_type, vis,
						   depth + 1);
		if (best == 2)
			return 2;
		FOR_EACH_PTR(s->arguments, m) {
			int k = type_uses_tu_undef_enum_vis(m, vis, depth + 1);

			if (k > best)
				best = k;
			if (best == 2)
				return 2;
		} END_FOR_EACH_PTR(m);
		return best;
	case SYM_STRUCT:
	case SYM_UNION:
		best = tu_preamble_enum_kind(s);
		if (!s->defined || !s->symbol_list || best == 2)
			return best;
		if (!sym_visit_insert(vis, s))
			return best;
		FOR_EACH_PTR(s->symbol_list, m) {
			int k = type_uses_tu_undef_enum_vis(m, vis, depth + 1);

			if (k > best)
				best = k;
			if (best == 2)
				return 2;
		} END_FOR_EACH_PTR(m);
		return best;
	default:
		return 0;
	}
}

int type_uses_tu_undef_enum_kind(struct symbol *s, int depth)
{
	struct sym_visit_set vis;
	int res;

	sym_visit_init(&vis);
	res = type_uses_tu_undef_enum_vis(s, &vis, depth);
	sym_visit_free(&vis);
	return res;
}

bool type_uses_tu_undef_enum(struct symbol *s, int depth)
{
	return type_uses_tu_undef_enum_kind(s, depth) != 0;
}

static struct symbol * examine_struct_union_type(struct symbol *sym, int advance)
{
	unsigned int saved_sizeof = sizeof_type_info_depth;
	struct sym_visit_frame frame = {
		.sym = sym, .prev = struct_layout_stack
	};
	struct struct_union_info info = {
		.packed = sym->packed,
		.max_align = 1,
		.bit_size = 0,
		.align_size = 1
	};
	unsigned long bit_size;
	void (*fn)(struct symbol *, struct struct_union_info *);
	struct symbol *member;
	bool unexamined_member = false;

	if (!sym->defined) {
		sym->bit_size = -1;
		return sym;
	}
	if (input_stream_tu_gen > 0 && in_preamble(sym)) {
		int kind = type_uses_tu_undef_enum_kind(sym, 0);

		if (kind) {
			bool suspend_only = (kind == 1);

			record_tu_preamble_node(sym, suspend_only);
			FOR_EACH_PTR(sym->symbol_list, member) {
				record_tu_preamble_node(member, suspend_only);
			} END_FOR_EACH_PTR(member);
		}
	}
	sizeof_type_info_depth = 0;

	fn = advance ? lay_out_struct : lay_out_union;
	struct_layout_stack = &frame;
	FOR_EACH_PTR(sym->symbol_list, member) {
		if (member->ctype.base_type == &autotype_ctype) {
			sparse_error(member->pos, "member '%s' has __auto_type", show_ident(member->ident));
			member->ctype.base_type = &incomplete_ctype;
			info.has_error = true;
		}
		if (info.flex_array) {
			sparse_error(info.flex_array->pos, "flexible array member '%s' is not last", show_ident(info.flex_array->ident));
			info.has_error = true;
		}
		examine_symbol_type(member);
		if (member_contains_itself(member)) {
			/* Leave the invalid member out of the layout. */
			info.has_error = true;
			continue;
		}
		if (needs_reexamination(member))
			unexamined_member = true;
		if (!member->ident)
			examine_anonymous_member(member);

		unsigned long member_align = (sym->packed || member->packed)
			? (member->explicit_alignment ? : 1)
			: member->ctype.alignment;
		if (member_align > info.max_align) {
			// Unnamed bitfields do not affect alignment.
			if (member->ident || !is_bitfield_type(member))
				info.max_align = member_align;
		}

		if (has_flexible_array(member))
			info.has_flex_array = 1;
		if (has_flexible_array(member) && Wflexible_array_nested &&
		    !member->flex_array_warned)
			warn_or_defer_flex_array(member, true);
		fn(member, &info);
	} END_FOR_EACH_PTR(member);
	struct_layout_stack = frame.prev;

	if (sym->ctype.alignment < info.max_align)
		sym->ctype.alignment = info.max_align;
	{
		unsigned long long total_bits = info.bit_size;

		if (info.align_size) {
			unsigned long long align_mask =
				(unsigned long long)bytes_to_bits(sym->ctype.alignment) - 1;
			total_bits = (total_bits + align_mask) & ~align_mask;
		}
		if (total_bits > INT_MAX) {
			sparse_error(sym->pos, "%s is too large",
				     is_union_type(sym) ? "union" : "struct");
			total_bits = 0;
			info.has_error = true;
		}
		bit_size = total_bits;
	}
	if (info.flex_array) {
		info.has_flex_array = 1;
	}
	sym->has_flex_array =
		info.has_flex_array && (!is_union_type(sym) || Wflexible_array_union);
	sym->bit_size = bit_size;
	if (!info.has_error && unexamined_member)
		sym->needs_reexam = 1;
	sizeof_type_info_depth = saved_sizeof;
	return sym;
}

/*
 * null_ctype is the type of the expression '(void *)0'. It is only used to
 * recognize null pointer constants and must not become the type of an
 * object. The type of such an object is 'void *'.
 */
static struct symbol *unnull_type(struct symbol *type)
{
	return type == &null_ctype ? &ptr_ctype : type;
}

static struct symbol *examine_base_type(struct symbol *sym)
{
	struct symbol *base_type;

	if (sym->ctype.base_type == &autotype_ctype) {
		struct symbol *type;
		sym->ctype.base_type = &bad_ctype;
		if (!sym->initializer || sym->initializer->type == EXPR_INITIALIZER) {
			type = &bad_ctype;
		} else {
			unsigned int saved_uneval = unevaluated_expr_depth;
			bool probe_only = (sym->uneval_decl ||
					   (inline_fn_body_depth &&
					    in_preamble(sym))) &&
					  (parse_uneval_depth ||
					   unevaluated_expr_depth);
			struct probe_sym_map *probe_map = NULL;
			struct expression *init;

			if (!probe_only &&
			    (eval_warnings_suppressed() || type_warn_blocked() ||
			     suppress_errors ||
			     (in_preamble(sym) &&
			      (sym->ctype.modifiers & (MOD_STATIC | MOD_TLS)) &&
			      !sym->inline_clone)) &&
			    !sym->raw_initializer)
				sym->raw_initializer =
					clone_probe_expr_replay(sym->initializer);
			init = probe_only ?
				clone_probe_expr_map(sym->initializer,
						     &probe_map) :
				sym->initializer;
			if (sym->c23_auto)
				sym->underspecified = 1;
			if (probe_only)
				unevaluated_expr_depth++;
			else if (!sym->uneval_decl)
				unevaluated_expr_depth = 0;
			type = evaluate_expression(init);
			if (probe_only)
				type = unprobe_type(probe_map, type);
			free_probe_map(probe_map);
			unevaluated_expr_depth = saved_uneval;
			if (sym->c23_auto)
				sym->underspecified = 0;
		}
		if (!type || type == sym || type->ctype.base_type == &autotype_ctype)
			type = &bad_ctype;
		type = unnull_type(type);
		if (is_bitfield_type(type)) {
			if (!sym->c23_auto)
				warning(sym->pos, "__auto_type on bitfield");
			if (type->type == SYM_NODE)
				type = type->ctype.base_type;
			type = type->ctype.base_type;
		}
		if (type->type == SYM_ARRAY ||
		    (type->type == SYM_NODE && type->ctype.base_type &&
		     type->ctype.base_type->type == SYM_ARRAY)) {
			struct symbol *array = type->type == SYM_ARRAY ?
				type : type->ctype.base_type;
			struct symbol *ptr = alloc_symbol(sym->pos, SYM_PTR);

			init_decayed_array_ptr(ptr, sym->pos, type, array);
			sym->decayed_array = array;
			type = ptr;
		} else if (type->type == SYM_NODE &&
			   type->ctype.base_type->type == SYM_FN) {
			struct symbol *ptr = alloc_symbol(sym->pos, SYM_PTR);
			ptr->ctype.base_type = type->ctype.base_type;
			ptr->bit_size = bits_in_pointer;
			ptr->ctype.alignment = pointer_alignment;
			type = ptr;
		} else if (type->type == SYM_FN) {
			struct symbol *ptr = alloc_symbol(sym->pos, SYM_PTR);
			ptr->ctype.base_type = type;
			ptr->bit_size = bits_in_pointer;
			ptr->ctype.alignment = pointer_alignment;
			type = ptr;
		} else if (sym->c23_auto) {
			/*
			 * C23 6.7.10p2: inferred type is the type of the
			 * assignment expression after lvalue, array-to-pointer,
			 * or function-to-pointer conversion (stripping top-level
			 * qualifiers and atomic).
			 */
			while (type->type == SYM_NODE) {
				propagate_typedef_alignment(sym,
							    type->typedef_alignment);
				if (type->typedef_align_locked)
					sym->typedef_align_locked = 1;
				type = type->ctype.base_type;
			}
			if (sym->typedef_alignment)
				sym->ctype.modifiers |= MOD_ALIGNED;
		}
		sym->ctype.base_type = type;
	}

	/* Check the base type */
	{
		enum type orig_type = sym->type;

		base_type = examine_symbol_type(sym->ctype.base_type);
		if (orig_type == SYM_FOULED && sym->type == SYM_NODE)
			return sym->ctype.base_type;
	}
	if (sym->type == SYM_NODE && !sym->ident && sym->typedef_source &&
	    in_preamble(sym->typedef_source) &&
	    sym->typedef_source->visible_same && base_type &&
	    has_unprototyped_fn(base_type, 0)) {
		base_type = inherit_composite_prototype(sym, base_type);
		sym->ctype.base_type = base_type;
	}
	if (!base_type || base_type->type == SYM_PTR)
		return base_type;
	if (input_stream_tu_gen > 0 && in_preamble(sym)) {
		int kind = type_uses_tu_undef_enum_kind(base_type, 0);

		if (kind)
			record_tu_preamble_node(sym, kind == 1);
	}
	combine_address_space(sym->pos, &sym->ctype.as, base_type->ctype.as);
	sym->ctype.modifiers |= base_type->ctype.modifiers & MOD_PTRINHERIT;
	if (!sym->examined_once) {
		concat_ptr_list((struct ptr_list *)base_type->ctype.contexts,
				(struct ptr_list **)&sym->ctype.contexts);
		sym->examined_once = 1;
	}
	if (base_type->type == SYM_NODE) {
		struct symbol *inner = base_type->ctype.base_type;

		if (inner && inner->type == SYM_ARRAY &&
		    (base_type->has_aligned || base_type->has_alignas ||
		     base_type->packed || base_type->explicit_alignment ||
		     base_type->typedef_alignment)) {
			struct symbol *arr = alloc_symbol(base_type->pos, SYM_ARRAY);

			*arr = *inner;
			arr->aux = NULL;
			arr->orig_array = inner->orig_array ?
					  inner->orig_array : inner;
			arr->examined = 0;
			arr->needs_reexam = 0;
			arr->ctype.alignment = 0;
			arr->vla_freezes = dup_symbol_list(inner->vla_freezes);
			apply_array_align_overrides(arr, base_type);
			examine_symbol_type(arr);
			inner = arr;
			base_type->ctype.base_type = arr;
		}
		if (sym->type != SYM_PTR && sym->type != SYM_FN) {
			unsigned int node_align =
				node_resolved_typedef_alignment(base_type);
			unsigned long mask;

			if (!node_align)
				node_align = base_type->typedef_alignment;
			mask = base_type->typeof_resolved ?
				~(MOD_STORAGE | MOD_ACCESS | MOD_USERTYPE) :
				(MOD_TYPEOF | (node_align ? MOD_ALIGNED : 0));

			sym->ctype.modifiers |= base_type->ctype.modifiers & mask;
			if (!(inner && inner->type == SYM_ARRAY)) {
				propagate_typedef_alignment(sym, node_align);
				if (base_type->typedef_align_locked)
					sym->typedef_align_locked = 1;
			}
			sym->rank = inner->rank;
		} else if (((sym->type == SYM_PTR &&
			     inner) ||
			    (sym->type == SYM_FN &&
			     inner &&
			     inner->type != SYM_ARRAY)) &&
			   inner->type != SYM_FN) {
			unsigned int node_align =
				node_resolved_typedef_alignment(base_type);

			if (!node_align)
				node_align = base_type->typedef_alignment;
			if (!sym->typedef_align_locked &&
			    node_align > sym->typedef_alignment)
				sym->typedef_alignment = node_align;
			if (base_type->typedef_align_locked)
				sym->typedef_align_locked = 1;
		}
		if (base_type->typeof_bitfield_warn_pending ||
		    base_type->raw_type_expr)
			sym->typeof_warn_src = base_type;
		else if (base_type->typeof_warn_src)
			sym->typeof_warn_src = base_type->typeof_warn_src;
		if (!sym->typedef_source && base_type->typedef_source)
			sym->typedef_source = base_type->typedef_source;
		base_type = inner;
		sym->ctype.base_type = base_type;
	} else if (base_type->type == SYM_BITFIELD && sym->type == SYM_NODE) {
		propagate_typedef_alignment(sym,
					    base_type->typedef_alignment);
		if (base_type->typedef_align_locked)
			sym->typedef_align_locked = 1;
	}
	return base_type;
}

static unsigned long array_total_bits(struct symbol *sym, int base_bits,
				      unsigned long long count, bool is_signed,
				      bool *valid_size)
{
	unsigned long long elem_bits = base_bits;
	unsigned int fragment;

	if (!elem_bits || !count)
		return 0;
	fragment = elem_bits % bits_in_char;
	if (fragment)
		elem_bits += bits_in_char - fragment;
	if (is_signed && (long long)count < 0) {
		unsigned long long neg = -count;

		if (neg <= (unsigned long long)INT_MAX / elem_bits)
			return array_element_offset(base_bits, count);
	}
	if (count > (unsigned long long)INT_MAX / elem_bits) {
		sparse_error(sym->pos, "array is too large");
		*valid_size = false;
		return 0;
	}
	return elem_bits * count;
}

static struct symbol * examine_array_type(struct symbol *sym)
{
	struct symbol *base_type = examine_base_type(sym);
	unsigned long bit_size = -1, alignment;
	struct expression *array_size = sym->array_size;
	bool valid_size = true;
	int elem_size;

	if (!base_type)
		return sym;

	if (array_size) {
		static int array_probe_depth;
		unsigned int saved_vla_sizing = sym->vla_sizing;

		if (saved_vla_sizing || array_probe_depth >= 16) {
			bit_size = -1;
			valid_size = false;
			goto done_size;
		}
		sym->vla_sizing = 1;
		if (!sym->array_size_vla &&
		    array_size->type != EXPR_VALUE &&
		    (type_diagnostics_suppressed() || type_warn_blocked()) &&
		    !suppress_type_warn_defer && !sym->raw_type_expr) {
			struct expression *raw =
				clone_probe_expr_replay(array_size);

			if (raw) {
				sym->raw_type_expr = raw;
				sym->raw_type_err_suppressed = (suppress_errors > 0);
				sym->suppressed_type_warn = 1;
				mark_type_warn_stack();
			}
		}
		if (sym->array_size_vla) {
			bit_size = -1;
		} else if (array_size->type != EXPR_VALUE &&
			   (unevaluated_expr_depth || parse_uneval_depth)) {
			struct expression *probe;
			int saved_error = has_error;
			unsigned int saved_suppressed = suppressed_errors;
			unsigned int saved_sizeof = sizeof_type_info_depth;
			unsigned long long count;

			array_probe_depth++;
			probe = clone_probe_expr(array_size);
			if (!probe) {
				array_probe_depth--;
				bit_size = -1;
				valid_size = false;
			} else {
				bool block_warn = saved_error && !Wsparse_error;

				if (block_warn)
					suppress_warnings++;
				has_error &= ~ERROR_CURR_PHASE;
				unevaluated_expr_depth++;
				sizeof_type_info_depth = 0;
				count = get_expression_value_conservative(probe);
				sizeof_type_info_depth = saved_sizeof;
				unevaluated_expr_depth--;
				array_probe_depth--;
				if ((has_error & ERROR_CURR_PHASE) ||
				    suppressed_errors != saved_suppressed) {
					sym->array_size_probed_error = 1;
					valid_size = false;
				}
				has_error |= saved_error;
				if (block_warn)
					suppress_warnings--;
				if (valid_size && base_type->bit_size >= 0 &&
				    probe->type == EXPR_VALUE)
					bit_size = array_total_bits(sym, base_type->bit_size,
								    count,
								    probe->ctype &&
								    is_signed_type(probe->ctype),
								    &valid_size);
				check_array_bound_bitwise(sym, probe);
				if (valid_type(probe->ctype) &&
				    !is_int_type(probe->ctype) &&
				    !is_restricted_type(probe->ctype) &&
				    !is_fouled_type(probe->ctype)) {
					sparse_error(probe->pos,
						     "size of array has non-integer type");
					bit_size = 0;
					valid_size = false;
				} else if (probe->type != EXPR_VALUE) {
					if (Wvla && !sym->vla_warned &&
					    valid_size && valid_type(probe->ctype))
						warn_or_defer_vla(sym, probe->pos);
					bit_size = -1;
					if (valid_size && valid_type(probe->ctype)) {
						sym->array_size_vla = 1;
						sym->array_size_probed = 1;
					} else {
						valid_size = false;
					}
				} else if (expr_has_reexam_type(array_size)) {
					if (valid_size)
						sym->needs_reexam = 1;
				} else {
					array_size->type = EXPR_VALUE;
					array_size->ctype = probe->ctype;
					array_size->flags = probe->flags;
					array_size->value = probe->value;
					array_size->value_hi = probe->value_hi;
					array_size->value_neg = probe->value_neg;
					array_size->taint = probe->taint;
				}
			}
		} else {
			struct symbol_list **saved_list = vla_freeze_capture_list;
			unsigned int saved_depth = vla_freeze_capture_depth;
			struct symbol_list *vla_freezes = NULL;
			struct expression *eval_expr = array_size;
			bool reexam_expr = expr_has_reexam_type(array_size);
			int saved_error = has_error;
			unsigned int saved_suppressed = suppressed_errors;
			unsigned int saved_sizeof = sizeof_type_info_depth;
			unsigned long long count;

			if (reexam_expr && array_size->type != EXPR_VALUE) {
				struct expression *probe = clone_probe_expr(array_size);
				if (probe)
					eval_expr = probe;
			}
			{
				bool block_warn = saved_error && !Wsparse_error;

				if (block_warn)
					suppress_warnings++;
				has_error &= ~ERROR_CURR_PHASE;
				unevaluated_expr_depth++;
				vla_freeze_capture_list = &vla_freezes;
				vla_freeze_capture_depth = unevaluated_expr_depth;
				sizeof_type_info_depth = 0;
				count = get_expression_value_silent(eval_expr);
				sizeof_type_info_depth = saved_sizeof;
				vla_freeze_capture_list = saved_list;
				vla_freeze_capture_depth = saved_depth;
				unevaluated_expr_depth--;
				if ((has_error & ERROR_CURR_PHASE) ||
				    suppressed_errors != saved_suppressed)
					valid_size = false;
				has_error |= saved_error;
				if (block_warn)
					suppress_warnings--;
			}
			if (valid_size && base_type->bit_size >= 0 &&
			    eval_expr->type == EXPR_VALUE)
				bit_size = array_total_bits(sym, base_type->bit_size,
							    count,
							    eval_expr->ctype &&
							    is_signed_type(eval_expr->ctype),
							    &valid_size);
			check_array_bound_bitwise(sym, eval_expr);
			if (valid_type(eval_expr->ctype) &&
			    !is_int_type(eval_expr->ctype) &&
			    !is_restricted_type(eval_expr->ctype) &&
			    !is_fouled_type(eval_expr->ctype)) {
				sparse_error(eval_expr->pos,
					     "size of array has non-integer type");
				bit_size = 0;
				valid_size = false;
				free_ptr_list(&vla_freezes);
			} else if (eval_expr->type != EXPR_VALUE) {
				if (Wvla && !sym->vla_warned &&
				    valid_size && valid_type(eval_expr->ctype))
					warn_or_defer_vla(sym, eval_expr->pos);
				bit_size = -1;
				if (valid_type(eval_expr->ctype)) {
					sym->array_size_vla = 1;
					array_size->vla_evaluated = 1;
					if (vla_freezes) {
						concat_ptr_list((struct ptr_list *)vla_freezes,
								(struct ptr_list **)&sym->vla_freezes);
						free_ptr_list(&vla_freezes);
					}
					if (!unevaluated_expr_depth && sym->vla_freezes) {
						if (in_preamble(sym))
							freeze_symbol_list_keep(sym->vla_freezes);
						else
							freeze_symbol_list(&sym->vla_freezes);
					}
				} else {
					valid_size = false;
					free_ptr_list(&vla_freezes);
				}
			} else {
				free_ptr_list(&vla_freezes);
				if (reexam_expr && valid_size)
					sym->needs_reexam = 1;
			}
		}
		sym->vla_sizing = saved_vla_sizing;
	}
done_size:
	if (has_flexible_array(base_type) && Wflexible_array_array &&
	    !sym->flex_array_warned)
		warn_or_defer_flex_array(sym, false);
	alignment = sym->typedef_alignment ? : base_type->ctype.alignment;
	sym->ctype.alignment = alignment;
	elem_size = bits_to_bytes(base_type->bit_size);
	if (elem_size > 0 && sym->ctype.alignment &&
	    (elem_size % sym->ctype.alignment)) {
		sparse_error(sym->pos,
			     "size of array element is not a multiple of its alignment");
		valid_size = false;
	}
	if (sym->has_aligned && sym->explicit_alignment)
		sym->ctype.alignment = sym->explicit_alignment;
	else if (sym->explicit_alignment > sym->ctype.alignment)
		sym->ctype.alignment = sym->explicit_alignment;
	sym->bit_size = bit_size;
	if (valid_size &&
	    (needs_reexamination(base_type) ||
	     (array_size && expr_has_reexam_type(array_size))))
		sym->needs_reexam = 1;
	return sym;
}

static struct symbol *examine_bitfield_type(struct symbol *sym)
{
	bool was_typeof = is_deferred_typeof(sym->ctype.base_type);
	struct symbol *base_type = examine_base_type(sym);
	unsigned long alignment, modifiers;
	bool valid = true;

	if (!base_type)
		return sym;
	if (base_type == &bad_ctype ||
	    (base_type->type == SYM_RESTRICT &&
	     base_type->ctype.base_type == &bad_ctype)) {
		sym->bit_size = -1;
		return sym;
	}
	if (base_type != &int_type && !is_int_type(base_type)) {
		sparse_error(sym->pos, "invalid bitfield specifier for type %s.",
			     show_typename(base_type));
		sym->bit_size = -1;
		return sym;
	}
	if (sym->bit_size > effective_int_width(base_type)) {
		sparse_error(sym->pos, "bitfield '%s' is wider (%d) than its type (%s)",
			show_ident(sym->ident), sym->bit_size, show_typename(base_type));
		sym->bit_size = -1;
		valid = false;
	}
	if (was_typeof && sym->ident && sym->bit_size > 0 && valid &&
	    base_type != &bad_ctype) {
		struct symbol *bitfield_type = base_type == &int_type ? sym : base_type;
		int is_signed = !(bitfield_type->ctype.modifiers & MOD_UNSIGNED);
		struct position wpos = sym->endpos.line ? sym->endpos : sym->pos;

		if (Wone_bit_signed_bitfield && sym->bit_size == 1 && is_signed)
			sparse_error(wpos, "dubious one-bit signed bitfield");
		if (Wdefault_bitfield_sign &&
		    bitfield_type->type != SYM_ENUM &&
		    !is_bitint_type(bitfield_type) &&
		    !(bitfield_type->ctype.modifiers & MOD_EXPLICITLY_SIGNED) &&
		    is_signed) {
			if (type_warnings_suppressed() || type_warn_blocked()) {
				if (!suppress_type_warn_defer) {
					sym->suppressed_type_warn = 1;
					sym->bitfield_warn_pending = 1;
					mark_type_warn_stack();
				}
			} else {
				warning(wpos, "dubious bitfield without explicit `signed' or `unsigned'");
				sym->bitfield_warn_pending = 0;
			}
		}
	}

	alignment = sym->typedef_alignment ? : base_type->ctype.alignment;
	if (!sym->ctype.alignment || sym->ctype.alignment < alignment)
		sym->ctype.alignment = alignment;
	modifiers = base_type->ctype.modifiers;

	/* use -funsigned-bitfields to determine the sign if not explicit */
	if (!(modifiers & MOD_EXPLICITLY_SIGNED) &&
	    !is_bitint_type(base_type) && funsigned_bitfields)
		modifiers = (modifiers & ~MOD_SIGNED) | MOD_UNSIGNED;
	sym->ctype.modifiers |= modifiers & MOD_SIGNEDNESS;
	if (valid && needs_reexamination(base_type))
		sym->needs_reexam = 1;
	return sym;
}

/*
 * "typeof" will have to merge the types together
 */
void merge_type(struct symbol *sym, struct symbol *base_type)
{
	combine_address_space(sym->pos, &sym->ctype.as, base_type->ctype.as);
	sym->ctype.modifiers |= (base_type->ctype.modifiers & ~MOD_STORAGE);
	concat_ptr_list((struct ptr_list *)base_type->ctype.contexts,
	                (struct ptr_list **)&sym->ctype.contexts);
	sym->ctype.base_type = base_type->ctype.base_type;
	if (sym->ctype.base_type->type == SYM_NODE)
		merge_type(sym, sym->ctype.base_type);
}

static bool is_wstring_expr(struct expression *expr)
{
	while (expr) {
		switch (expr->type) {
		case EXPR_STRING:
			return 1;
		case EXPR_INITIALIZER:
			if (expression_list_size(expr->expr_list) != 1)
				return 0;
			expr = first_expression(expr->expr_list);
			break;
		case EXPR_PREOP:
			if (expr->op == '(') {
				expr = expr->unop;
				break;
			}
		default:
			return 0;
		}
	}
	return 0;
}

static unsigned long long count_array_initializer(struct symbol *t,
						  struct expression *expr)
{
	unsigned long long nr = 0;
	int is_char = 0;

	/*
	 * Arrays of character types are special; they can be initialized by
	 * string literal _or_ by string literal in braces.  The latter means
	 * that with T x[] = {<string literal>} number of elements in x depends
	 * on T - if it's a character type, we get the length of string literal
	 * (including NUL), otherwise we have one element here.
	 */
	if (t->ctype.base_type == &int_type && t->rank == -2 && !is_bitint_type(t))
		is_char = 1;
	else if (t == wchar_ctype && is_wstring_expr(expr))
		is_char = 1;

	switch (expr->type) {
	case EXPR_INITIALIZER: {
		struct expression *entry;
		int count = 0;
		int str_len = 0;
		FOR_EACH_PTR(expr->expr_list, entry) {
			count++;
			switch (entry->type) {
			case EXPR_INDEX:
				if (!entry->idx_neg && !entry->idx_huge &&
				    entry->idx_from <= entry->idx_to &&
				    entry->idx_to >= nr)
					nr = (unsigned long long)entry->idx_to + 1;
				break;
			case EXPR_PREOP: {
				struct expression *e = entry;
				if (is_char) {
					while (e && e->type == EXPR_PREOP && e->op == '(')
						e = e->unop;
					if (e && e->type == EXPR_STRING) {
						entry = e;
			case EXPR_STRING:
						if (is_char)
							str_len = entry->string->length;
					}


				}
			}
			default:
				if (nr < ULLONG_MAX)
					nr++;
			}
		} END_FOR_EACH_PTR(entry);
		if (count == 1 && str_len)
			nr = str_len;
		break;
	}
	case EXPR_PREOP:
		if (is_char) { 
			struct expression *e = expr;
			while (e && e->type == EXPR_PREOP && e->op == '(')
				e = e->unop;
			if (e && e->type == EXPR_STRING) {
				expr = e;
	case EXPR_STRING:
				if (is_char)
					nr = expr->string->length;
			}
		}
		break;
	default:
		break;
	}
	return nr;
}

static struct expression *get_symbol_initializer(struct symbol *sym)
{
	do {
		if (sym->initializer)
			return sym->initializer;
	} while ((sym = sym->same_symbol) != NULL);
	return NULL;
}

static int implicit_array_size(struct symbol *node, unsigned long long count,
			       bool *valid_size)
{
	struct symbol *arr_ori = node->ctype.base_type;
	struct symbol *arr_new = alloc_symbol(node->pos, SYM_ARRAY);
	struct symbol *elem_type = arr_ori->ctype.base_type;
	struct expression *size = alloc_const_expression(node->pos, 0);
	unsigned long bit_size = array_total_bits(node, elem_type->bit_size,
						  count, false, valid_size);

	size->value = count;
	if (count > (unsigned long long)INT_MAX)
		size->ctype = size_t_ctype;
	*arr_new = *arr_ori;
	arr_new->aux = NULL;
	arr_new->orig_array = arr_ori->orig_array ?
			      arr_ori->orig_array : arr_ori;
	arr_new->bit_size = bit_size;
	arr_new->array_size = size;
	node->array_size = size;
	node->ctype.base_type = arr_new;

	return bit_size;
}

static struct symbol *typeof_expr_symbol(struct expression *expr)
{
	while (expr && expr->type == EXPR_PREOP && expr->op == '(')
		expr = expr->unop;
	if (!expr || expr->type != EXPR_SYMBOL)
		return NULL;
	return expr->symbol;
}

struct symbol *typeof_unwrap_target(struct symbol *type)
{
	int depth = 0;

	while (type && depth++ < 64) {
		if (type->ctype.modifiers & MOD_USERTYPE)
			return NULL;
		if (type->has_mode)
			return NULL;
		if (type->type == SYM_TYPEOF) {
			if (type->typeof_mode)
				return NULL;
			if (type->initializer)
				return typeof_expr_symbol(type->initializer);
			type = type->ctype.base_type;
			continue;
		}
		if (type->type == SYM_NODE) {
			if (type->typeof_target)
				return type->typeof_target;
			/*
			 * An explicit address space, noderef or safe attribute,
			 * e.g. in 'typeof(__noderef typeof(x))', is not dropped
			 * by typeof() and must not be replaced by the one of x.
			 */
			if (type->ctype.as ||
			    (type->ctype.modifiers & (MOD_NODEREF | MOD_SAFE)))
				return NULL;
			type = type->ctype.base_type;
			continue;
		}
		return NULL;
	}
	return NULL;
}

/*
 * If @sym is a redeclaration of a symbol with typeof() of that same symbol,
 * e.g. 'extern typeof(x) x;', return the declaration named by typeof() in the
 * current translation unit or preamble; otherwise return NULL.
 */
static struct symbol *typeof_self_redecl_prev(struct symbol *sym)
{
	struct symbol *type = sym->ctype.base_type;
	struct symbol *prev = sym->same_symbol;
	struct symbol *target;

	if (sym->namespace != NS_SYMBOL || !type ||
	    (sym->ctype.modifiers & MOD_USERTYPE))
		return NULL;
	target = sym->typeof_target ? sym->typeof_target :
		 typeof_unwrap_target(type);
	while (target && in_earlier_translation_unit(target))
		target = target->same_symbol;
	if (!target)
		return NULL;
	for (; prev; prev = prev->same_symbol) {
		struct symbol *t;

		if (in_earlier_translation_unit(prev))
			continue;
		for (t = target; t; t = t->same_symbol) {
			if (in_earlier_translation_unit(t))
				continue;
			if (prev == t)
				return target;
		}
	}
	return NULL;
}

bool should_bind_in_file_scope(struct symbol *decl)
{
	if (in_preamble(decl) || !(decl->ctype.modifiers & MOD_TOPLEVEL))
		return false;
	if (decl->extern_def || is_gnu_inline_extern_def(decl) ||
	    (decl->explicit_extern && decl->definition &&
	     decl->definition->extern_def &&
	     !in_earlier_translation_unit(decl->definition)))
		return false;
	if (is_extern_inline(decl))
		return true;
	return decl->definition && is_extern_inline(decl->definition) &&
	       decl->definition->explicit_extern &&
	       !in_earlier_translation_unit(decl->definition);
}

static void add_block_extern(struct symbol *sym);
static void set_visible_same(struct symbol *sym);
static void inherit_declaration(struct symbol *sym, struct symbol *prev);
static bool in_same_symbol_chain(struct symbol *head, struct symbol *target);
static bool is_external_toplevel(const struct symbol *sym);
static struct symbol *find_block_extern_from(struct symbol *start,
					     struct symbol *sym,
					     struct symbol *next);

/*
 * Link a block-scope function declaration whose type was deferred via
 * typeof() to its visible prior declaration (or block-extern chain) and
 * back-link later translation-unit declarations when @sym is in the
 * -include preamble.
 */
static void add_block_extern_at(struct symbol *sym, struct symbol *anchor);
static const struct symbol *block_extern_origin_sym(const struct symbol *s)
{
	return s->block_extern_origin ? s->block_extern_origin : s;
}

bool same_block_extern_sym(const struct symbol *a,
			   const struct symbol *b)
{
	if (a == b)
		return true;
	if (!a || !b ||
	    in_earlier_translation_unit(a) != in_earlier_translation_unit(b))
		return false;
	return block_extern_origin_sym(a) == block_extern_origin_sym(b);
}

static bool is_self_block_extern(const struct symbol *entry,
				 const struct symbol *sym)
{
	if (entry == sym)
		return true;
	return entry->namespace == NS_BLOCK_EXTERN &&
	       same_block_extern_sym(entry->block_extern, sym);
}

static void link_deferred_block_fn(struct symbol *sym)
{
	bool preamble_sym = in_preamble(sym);
	struct symbol *s, *self_ext = NULL, *prior_start;

	for (s = sym->ident->symbols; s; s = s->next_id) {
		if (is_self_block_extern(s, sym)) {
			self_ext = s;
			break;
		}
	}
	prior_start = self_ext ? self_ext->next_id : sym->ident->symbols;

	sym->ctype.modifiers |= MOD_EXTERN;
	if (!sym->same_symbol) {
		struct symbol *prev = NULL, *ext;
		bool shadowed = false;

		for (s = sym->next_id; s; s = s->next_id) {
			if (s->namespace != NS_SYMBOL) {
				if (s->namespace == NS_TYPEDEF &&
				    !in_earlier_translation_unit(s))
					shadowed = true;
				continue;
			}
			if (s->builtin || in_earlier_translation_unit(s))
				continue;
			if (preamble_sym && !in_preamble(s))
				continue;
			if (s->enum_member) {
				shadowed = true;
				continue;
			}
			if (s->scope == sym->scope) {
				if (s->ctype.modifiers & MOD_EXTERN) {
					if (s->ctype.modifiers & MOD_STATIC)
						sym->ctype.modifiers |= MOD_STATIC;
					prev = s;
					break;
				}
				shadowed = true;
				continue;
			}
			if (is_external_toplevel(s)) {
				prev = s;
				break;
			}
			if (!shadowed &&
			    (s->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC)) ==
			    (MOD_TOPLEVEL | MOD_STATIC)) {
				sym->ctype.modifiers |= MOD_STATIC;
				prev = s;
				break;
			}
			if (!(s->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN)))
				shadowed = true;
		}
		ext = find_block_extern_from(prior_start, sym, prev);
		if (ext && (!preamble_sym || in_preamble(ext)))
			prev = ext;
		if (!prev && !preamble_sym) {
			for (s = prior_start; s && s != sym; s = s->next_id) {
				if (s->namespace != NS_SYMBOL ||
				    s->builtin || s->enum_member ||
				    in_earlier_translation_unit(s))
					continue;
				if (in_same_symbol_chain(s, sym))
					continue;
				if (is_external_toplevel(s)) {
					prev = s;
					break;
				}
			}
		}
		if (prev) {
			struct symbol *def = current_tu_definition(prev);

			sym->same_symbol = prev;
			set_visible_same(sym);
			inherit_declaration(sym, prev);
			sym->definition = def;
			sym->op = prev->op;
			if (sym->accessed && def && def != sym &&
			    !in_earlier_translation_unit(def))
				access_symbol(def);
		}
	}
	for (s = sym->ident->symbols;
	     s && !is_self_block_extern(s, sym);
	     s = s->next_id)
		;
	if (!s)
		return;
	add_block_extern_at(sym, s);
	if (preamble_sym && (sym->ctype.modifiers & MOD_STATIC))
		return;

	for (s = sym->ident->symbols;
	     s && !is_self_block_extern(s, sym);
	     s = s->next_id) {
		struct symbol *later = s;
		struct symbol *last;

		if (s->namespace == NS_BLOCK_EXTERN) {
			later = s->block_extern;
			if (!later || later == sym || in_preamble(later) ||
			    in_earlier_translation_unit(later) ||
			    !(later->ctype.modifiers & MOD_EXTERN) ||
			    ((later->ctype.modifiers & MOD_STATIC) !=
			     (sym->ctype.modifiers & MOD_STATIC)))
				continue;
		} else if (s->namespace != NS_SYMBOL || s->builtin ||
			   s->enum_member || in_preamble(s) ||
			   in_earlier_translation_unit(s) ||
			   !(s->ctype.modifiers & MOD_TOPLEVEL) ||
			   ((s->ctype.modifiers & MOD_STATIC) !=
			    (sym->ctype.modifiers & MOD_STATIC))) {
			continue;
		}
		if (in_decl_chain(later, sym) ||
		    in_decl_chain(sym->same_symbol, later))
			continue;
		for (last = later;
		     last->same_symbol &&
		     !in_earlier_translation_unit(last->same_symbol) &&
		     !in_preamble(last->same_symbol) &&
		     !in_decl_chain(sym, last->same_symbol) &&
		     !(sym->same_symbol &&
		       in_decl_chain(sym->same_symbol, last->same_symbol));
		     last = last->same_symbol)
			;
		if (last->same_symbol &&
		    same_block_extern_sym(last->same_symbol, sym))
			continue;
		if (!last->same_symbol ||
		    in_decl_chain(sym, last->same_symbol) ||
		    (sym->same_symbol &&
		     in_decl_chain(sym->same_symbol, last->same_symbol))) {
			last->same_symbol = sym;
			if (!sym_has_init_or_body(last) && last != later &&
			    (last->evaluated ||
			     (last->ctype.modifiers & MOD_TOPLEVEL)))
				defer_check_duplicates(last);
			if (!sym_has_init_or_body(later) &&
			    (later->evaluated ||
			     (later->ctype.modifiers & MOD_TOPLEVEL)))
				defer_check_duplicates(later);
		}
	}
}

static void resolve_deferred_f_fallback(struct symbol *sym)
{
	struct symbol *cur, *target;
	int depth = 0;

	if (!sym->deferred_f_fallback_mods)
		return;
	cur = sym->ctype.base_type;
	while (cur && depth++ < 64) {
		if (cur->type == SYM_PTR && cur->had_deferred_f) {
			if (cur->deferred_f_modifiers && cur->ctype.base_type) {
				target = examine_symbol_type(cur->ctype.base_type);

				while (target && target->type == SYM_NODE)
					target = target->ctype.base_type;
				if (target && target->type == SYM_FN) {
					cur->ctype.modifiers |=
						cur->deferred_f_modifiers;
					cur->deferred_f_was_fn = 1;
				}
				cur->deferred_f_modifiers = 0;
			}
			if (!cur->deferred_f_was_fn) {
				struct symbol *base = sym->ctype.base_type;

				while (base && base->type == SYM_NODE)
					base = base->ctype.base_type;
				if (sym->type == SYM_PTR) {
					if (base && base->type == SYM_FN)
						sym->ctype.modifiers |=
							sym->deferred_f_fallback_mods;
				} else if (base && base->type == SYM_FN) {
					sym->ctype.modifiers |=
						sym->deferred_f_fallback_mods;
				} else if (base && base->type == SYM_PTR) {
					target = base->ctype.base_type;
					while (target && target->type == SYM_NODE)
						target = target->ctype.base_type;
					if (target && target->type == SYM_FN) {
						sym->ctype.modifiers |=
							sym->deferred_f_fallback_mods;
						base->ctype.modifiers |=
							sym->deferred_f_fallback_mods;
					}
				}
			}
			break;
		}
		if (cur->type == SYM_FN || cur->type == SYM_PTR ||
		    cur->type == SYM_ARRAY || cur->type == SYM_NODE) {
			cur = cur->ctype.base_type;
			continue;
		}
		break;
	}
	sym->deferred_f_fallback_mods = 0;
}

static struct symbol * examine_node_type(struct symbol *sym)
{
	struct symbol *typeof_prev =
		sym->type == SYM_NODE ? typeof_self_redecl_prev(sym) : NULL;
	bool was_typeof = sym->type == SYM_NODE &&
		is_deferred_typeof(sym->ctype.base_type);
	bool explicit_as_mod = sym->ctype.as ||
		(sym->ctype.modifiers & (MOD_NODEREF | MOD_SAFE));
	struct symbol *base_type;
	int bit_size;
	unsigned long alignment;
	bool valid_init = true;

	if (typeof_prev) {
		refresh_preamble_fn_sig(typeof_prev);
		if (!typeof_prev->examined)
			clone_tu0_preamble_symbol_type(typeof_prev);
		examine_symbol_type(typeof_prev);
	}
	base_type = examine_base_type(sym);

	/* SYM_NODE - figure out what the type of the node was.. */
	bit_size = 0;
	alignment = 0;
	if (!base_type)
		return sym;

	if (was_typeof && sym->namespace == NS_TYPEDEF)
		sym->typeof_resolved = 1;

	resolve_deferred_f_fallback(sym);

	if (was_typeof && sym->deferred_f_modifiers) {
		if (base_type->type == SYM_FN) {
			sym->ctype.modifiers |= sym->deferred_f_modifiers;
		} else if (base_type->type == SYM_PTR &&
			   base_type->ctype.base_type) {
			struct symbol *target = base_type->ctype.base_type;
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
			if (target && target->type == SYM_FN) {
				struct symbol *ptr = alloc_symbol(sym->pos, SYM_PTR);
				*ptr = *base_type;
				ptr->ctype.modifiers |= sym->deferred_f_modifiers;
				sym->ctype.base_type = base_type = ptr;
			}
		}
		sym->deferred_f_modifiers = 0;
	}

	if (was_typeof && base_type == &void_ctype && sym->ident &&
	    !sym->is_param && sym->namespace == NS_SYMBOL &&
	    !(sym->ctype.modifiers & MOD_EXTERN))
		sparse_error(sym->pos, "void declaration");

	if (was_typeof && base_type->type == SYM_FN && sym->ident &&
	    !sym->is_param && sym->namespace == NS_SYMBOL) {
		if (sym->ctype.modifiers & MOD_CONSTEXPR)
			sparse_error(sym->pos,
				     "function '%s' cannot be declared constexpr",
				     show_ident(sym->ident));
		if (sym->has_alignas)
			sparse_error(sym->pos,
				     "alignment specified for function '%s'",
				     show_ident(sym->ident));
		if (sym->ctype.modifiers & MOD_TLS)
			sparse_error(sym->pos,
				     "function '%s' cannot be thread-local",
				     show_ident(sym->ident));
		if (sym->initializer && !sym->explicit_extern &&
		    !(sym->ctype.modifiers & (MOD_STATIC | MOD_AUTO | MOD_EXTERN)))
			warning(sym->pos, "symbol with external linkage has initializer");
	} else if (was_typeof && base_type->type != SYM_FN && sym->ident &&
		   !sym->is_param && sym->namespace == NS_SYMBOL) {
		if ((sym->ctype.modifiers & MOD_CONSTEXPR) && !sym->initializer &&
		    !(sym->ctype.modifiers & (MOD_EXTERN | MOD_TLS)))
			sparse_error(sym->pos,
				     "constexpr variable '%s' without initializer",
				     show_ident(sym->ident));
		if ((sym->ctype.modifiers & MOD_TLS) &&
		    !(sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC | MOD_EXTERN)))
			sparse_error(sym->pos,
				     "thread-local variable '%s' at block scope must be 'static' or 'extern'",
				     show_ident(sym->ident));
	}

	if (was_typeof && base_type->type == SYM_FN && sym->ident &&
	    !sym->is_param && !base_type->stmt && !base_type->inline_stmt &&
	    sym->namespace == NS_SYMBOL && sym->scope &&
	    !(sym->ctype.modifiers & (MOD_STATIC | MOD_AUTO))) {
		if (!toplevel(sym->scope)) {
			link_deferred_block_fn(sym);
		} else if (!sym->initializer) {
			sym->ctype.modifiers |= MOD_EXTERN;
			if (should_bind_in_file_scope(sym))
				rebind_scope(sym, file_scope);
		}
	}

	if (sym->is_param &&
	    (base_type->type == SYM_ARRAY || base_type->type == SYM_FN)) {
		struct symbol *ptr = alloc_symbol(sym->pos, SYM_PTR);
		if (base_type->type == SYM_ARRAY) {
			init_decayed_array_ptr(ptr, sym->pos, sym, base_type);
			sym->decayed_array = base_type;
		} else {
			ptr->ctype.base_type = base_type;
			combine_address_space(sym->pos, &ptr->ctype.as,
					      sym->ctype.as);
			ptr->ctype.modifiers |=
				sym->ctype.modifiers & MOD_PTRINHERIT;
		}
		sym->ctype.base_type = ptr;
		sym->ctype.as = NULL;
		sym->ctype.modifiers &= ~MOD_PTRINHERIT;
		if (!sym->explicit_alignment) {
			sym->ctype.alignment = 0;
			sym->typedef_alignment = 0;
		}
		base_type = examine_symbol_type(ptr);
		if (!base_type)
			return sym;
	}

	/*
	 * The address space, noderef and safe attributes of an object are
	 * properties of the object, and typeof() drops them. Hence, let a
	 * redeclaration of an object with typeof() of that same object, e.g.
	 * 'extern typeof(x) x;', inherit them once the type has been
	 * examined and is known not to be a function. Do not do this for
	 * other redeclarations, such that a redeclaration that omits them is
	 * reported. Neither do this if the redeclaration specifies any of
	 * them itself, e.g. 'extern __noderef typeof(x) x;' or
	 * 'extern typeof(__noderef typeof(x)) x;', such that a mismatch is
	 * reported.
	 */
	if (typeof_prev && !is_fn_sym(sym) && !explicit_as_mod) {
		if (!sym->ctype.as && typeof_prev->ctype.as)
			sym->ctype.as = typeof_prev->ctype.as;
		sym->ctype.modifiers |= typeof_prev->ctype.modifiers &
					(MOD_NODEREF | MOD_SAFE);
	}

	bit_size = base_type->bit_size;
	alignment = sym->typedef_alignment ? : base_type->ctype.alignment;

	/* Pick up signedness information into the node */
	sym->ctype.modifiers |= (MOD_SIGNEDNESS & base_type->ctype.modifiers);

	if (!sym->packed && sym->has_aligned && !sym->is_member &&
	    !sym->has_alignas && sym->explicit_alignment)
		sym->ctype.alignment = sym->explicit_alignment;
	else if (!sym->packed && sym->ctype.alignment < alignment)
		sym->ctype.alignment = alignment;

	/* Unsized array? The size might come from the initializer.. */
	if (!sym->typeof_resolved && bit_size < 0 &&
	    base_type->type == SYM_ARRAY && !base_type->array_size) {
		struct expression *initializer = get_symbol_initializer(sym);
		if (initializer) {
			struct symbol *node_type = base_type->ctype.base_type;
			unsigned long long count = count_array_initializer(node_type, initializer);

			if (standard >= STANDARD_C23 &&
			    initializer->type == EXPR_INITIALIZER &&
			    ptr_list_empty((struct ptr_list *)initializer->expr_list)) {
				sparse_error(sym->pos,
					     "empty initializer for incomplete array");
				valid_init = false;
			}

			if (node_type && node_type->bit_size >= 0)
				bit_size = implicit_array_size(sym, count, &valid_init);
			else
				valid_init = false;
		}
	}
	
	sym->bit_size = bit_size;
	sym->bitint_width = base_type->bitint_width;
	sym->rank = base_type->rank;
	if (sym->decayed_array && sym->decayed_array->examined &&
	    sym->decayed_array->needs_reexam &&
	    sym->decayed_array->examined_gen != tag_def_gen &&
	    !is_layout_frozen(sym->decayed_array))
		examine_symbol_type(sym->decayed_array);
	if (valid_init &&
	    (needs_reexamination(base_type) ||
	     (sym->decayed_array && needs_reexamination(sym->decayed_array))))
		sym->needs_reexam = 1;
	return sym;
}

static unsigned long long rshift(unsigned long long val, unsigned int n)
{
	if (n >= (sizeof(val) * 8))
		return 0;
	return val >> n;
}

static int type_is_ok(struct symbol *type, struct range range)
{
	int shift = type->bit_size;
	int is_unsigned = type->ctype.modifiers & MOD_UNSIGNED;

	if (!is_unsigned)
		shift--;
	if (rshift(range.pos, shift))
		return 0;
	if (range.neg == 0)
		return 1;
	if (is_unsigned)
		return 0;
	if (rshift(~range.neg, shift))
		return 0;
	return 1;
}

struct symbol *get_enum_base_type(struct range range, int packed)
{
	if (packed) {
		if (type_is_ok(&uchar_ctype, range))
			return &uchar_ctype;
		if (type_is_ok(&schar_ctype, range))
			return &schar_ctype;
		if (type_is_ok(&ushort_ctype, range))
			return &ushort_ctype;
		if (type_is_ok(&short_ctype, range))
			return &short_ctype;
	}
	if (type_is_ok(&uint_ctype, range))
		return &uint_ctype;
	if (type_is_ok(&int_ctype, range))
		return &int_ctype;
	if (type_is_ok(&ulong_ctype, range))
		return &ulong_ctype;
	if (type_is_ok(&long_ctype, range))
		return &long_ctype;
	if (type_is_ok(&ullong_ctype, range))
		return &ullong_ctype;
	if (type_is_ok(&llong_ctype, range))
		return &llong_ctype;
	return &bad_ctype;
}

static struct symbol *examine_enum_type(struct symbol *sym)
{
	struct symbol *base_type;
	unsigned long alignment;

	if (!sym->defined && !sym->fixed_type) {
		sym->bit_size = -1;
		return sym;
	}

	if (sym->packed && !sym->fixed_type && !sym->has_mode &&
	    sym->ctype.base_type && is_int_type(sym->ctype.base_type) &&
	    sym->ctype.base_type != &incomplete_ctype) {
		base_type = get_enum_base_type(sym->range, 1);
		if (base_type && base_type != &bad_ctype) {
			sym->ctype.base_type = base_type;
			sym->ctype.modifiers &= ~MOD_SIGNEDNESS;
			sym->ctype.modifiers |= (base_type->ctype.modifiers & MOD_SIGNEDNESS);
		}
	}
	base_type = examine_base_type(sym);

	sym->ctype.modifiers |= (base_type->ctype.modifiers & MOD_SIGNEDNESS);
	if (sym->fixed_type || sym->packed || sym->has_mode) {
		if (is_bool_underlying_type(base_type))
			sym->bit_size = bits_to_bytes(bits_in_bool) * bits_in_char;
		else
			sym->bit_size = base_type->bit_size;
		alignment = base_type->ctype.alignment;
	} else {
		sym->bit_size = bits_in_enum;
		if (base_type->bit_size > sym->bit_size)
			sym->bit_size = base_type->bit_size;
		alignment = enum_alignment;
		if (base_type->ctype.alignment > alignment)
			alignment = base_type->ctype.alignment;
	}
	if (sym->ctype.alignment < alignment)
		sym->ctype.alignment = alignment;
	sym->rank = base_type->rank;
	if (needs_reexamination(base_type))
		sym->needs_reexam = 1;
	return sym;
}

static void examine_fn_deferred_typeof_args(struct symbol *sym)
{
	struct symbol *arg;
	int n = 0;
	bool has_typeof_arg = false;
	bool drop_void_arg = false;

	if (!sym->arguments)
		return;
	FOR_EACH_PTR(sym->arguments, arg) {
		n++;
		if (has_deferred_typeof_param(arg))
			has_typeof_arg = true;
	} END_FOR_EACH_PTR(arg);
	if (!has_typeof_arg)
		return;
	FOR_EACH_PTR(sym->arguments, arg) {
		bool was_unqual;
		bool was_deferred_typeof;
		bool was_examined;
		bool invalid_restrict;

		if (!has_deferred_typeof_param(arg))
			continue;
		was_deferred_typeof = is_deferred_typeof(arg->ctype.base_type);
		was_unqual = !(arg->ctype.modifiers &
			       (MOD_QUALIFIER | MOD_STORAGE | MOD_ATOMIC));
		was_examined = arg->examined;
		examine_symbol_type(arg);
		if (was_examined)
			continue;
		invalid_restrict = arg->ctype.base_type &&
				   arg->ctype.base_type->type == SYM_RESTRICT &&
				   arg->ctype.base_type->ctype.base_type == &bad_ctype;
		if (arg->ctype.base_type == &void_ctype) {
			if (n == 1 && !sym->variadic && !arg->ident &&
			    !(arg->ctype.modifiers &
			      (MOD_QUALIFIER | MOD_STORAGE | MOD_ATOMIC))) {
				drop_void_arg = true;
				continue;
			}
			sparse_error(arg->pos, "'void' must be the only parameter");
			arg->ctype.base_type = &bad_ctype;
		} else if (standard < STANDARD_C23 && !arg->ident &&
			   n == 1 && !sym->variadic &&
			   (sym->stmt || sym->inline_stmt) &&
			   was_deferred_typeof &&
			   was_unqual &&
			   !invalid_restrict &&
			   arg->ctype.base_type != &bad_ctype) {
			sparse_error(arg->pos,
				     "omitting parameter name in function definition is a C23 feature");
		}
	} END_FOR_EACH_PTR(arg);
	if (drop_void_arg)
		free_ptr_list(&sym->arguments);
}

static bool has_deferred_typeof_restrict_vis(struct symbol *s,
					     struct sym_visit_set *vis,
					     struct sym_visit_set *param_vis,
					     int depth)
{
	struct symbol *arg;

	if (!s || depth > 32)
		return false;
	for (;;) {
		if (s->type == SYM_RESTRICT) {
			if (!s->examined &&
			    is_deferred_typeof(s->ctype.base_type))
				return true;
			return s->suppressed_type_warn && !type_warn_blocked();
		}
		if (s->type == SYM_FN) {
			if (!sym_visit_insert(vis, s))
				return false;
			if (has_deferred_typeof_restrict_vis(s->ctype.base_type,
							     vis, param_vis,
							     depth + 1))
				return true;
			FOR_EACH_PTR(s->arguments, arg) {
				if ((!s->examined &&
				     has_deferred_typeof_param_vis(
					     arg->ctype.base_type, param_vis,
					     depth + 1)) ||
				    (arg->suppressed_type_warn &&
				     !type_warn_blocked() &&
				     has_deferred_typeof_param_vis(
					     arg, param_vis, depth + 1)))
					return true;
				if (has_deferred_typeof_restrict_vis(
					    arg, vis, param_vis, depth + 1))
					return true;
			} END_FOR_EACH_PTR(arg);
			return false;
		}
		if ((s->type == SYM_TYPEOF || s->type == SYM_TYPEOF_UNQUAL) &&
		    !s->initializer) {
			s = s->ctype.base_type;
			if (!s)
				return false;
			continue;
		}
		if (s->type != SYM_NODE && s->type != SYM_PTR &&
		    s->type != SYM_ARRAY)
			return false;
		s = s->ctype.base_type;
		if (!s)
			return false;
	}
}

bool has_deferred_typeof_restrict(struct symbol *s, int depth)
{
	struct sym_visit_set vis, param_vis;
	bool res;

	sym_visit_init(&vis);
	sym_visit_init(&param_vis);
	res = has_deferred_typeof_restrict_vis(s, &vis, &param_vis, depth);
	sym_visit_free(&param_vis);
	sym_visit_free(&vis);
	return res;
}

static bool examine_deferred_typeof_restrict_vis(struct symbol *s,
						 struct sym_visit_set *vis,
						 int depth)
{
	struct symbol *orig = s;
	struct symbol *arg;
	bool any_sup = false;
	bool res = false;

	if (!s || depth > 32)
		return false;
	for (;;) {
		if (s->type == SYM_RESTRICT) {
			if ((!s->examined &&
			     is_deferred_typeof(s->ctype.base_type)) ||
			    (s->suppressed_type_warn && !type_warn_blocked()))
				examine_symbol_type(s);
			res = s->suppressed_type_warn;
			break;
		}
		if (s->type == SYM_FN) {
			bool sup = false;

			if (!sym_visit_insert(vis, s)) {
				res = s->suppressed_type_warn;
				break;
			}
			if (!s->examined)
				examine_fn_deferred_typeof_args(s);
			if (has_deferred_typeof_restrict(s->ctype.base_type,
							 depth + 1) &&
			    examine_deferred_typeof_restrict_vis(
				    s->ctype.base_type, vis, depth + 1))
				sup = true;
			FOR_EACH_PTR(s->arguments, arg) {
				if (arg->suppressed_type_warn &&
				    !type_warn_blocked() &&
				    has_deferred_typeof_param(arg))
					examine_symbol_type(arg);
				if (has_deferred_typeof_restrict(arg,
								 depth + 1) &&
				    examine_deferred_typeof_restrict_vis(
					    arg, vis, depth + 1))
					sup = true;
				if (arg->suppressed_type_warn)
					sup = true;
			} END_FOR_EACH_PTR(arg);
			if (s->ctype.base_type &&
			    s->ctype.base_type->suppressed_type_warn)
				sup = true;
			if (sup)
				s->suppressed_type_warn = 1;
			else if (!type_warn_blocked() && !s->raw_type_expr &&
				 !s->typeof_warn_src)
				s->suppressed_type_warn = 0;
			res = sup || s->suppressed_type_warn;
			break;
		}
		if (s->suppressed_type_warn)
			any_sup = true;
		if ((s->type == SYM_TYPEOF || s->type == SYM_TYPEOF_UNQUAL) &&
		    !s->initializer) {
			s = s->ctype.base_type;
			if (!s)
				break;
			continue;
		}
		if (s->type != SYM_NODE && s->type != SYM_PTR &&
		    s->type != SYM_ARRAY)
			break;
		s = s->ctype.base_type;
		if (!s)
			break;
	}
	if (res) {
		struct symbol *p;

		for (p = orig; p && p != s; p = p->ctype.base_type)
			p->suppressed_type_warn = 1;
	}
	return res || any_sup;
}

static bool examine_deferred_typeof_restrict(struct symbol *s, int depth)
{
	struct sym_visit_set vis;
	bool res;

	sym_visit_init(&vis);
	res = examine_deferred_typeof_restrict_vis(s, &vis, depth);
	sym_visit_free(&vis);
	return res;
}

static struct symbol *examine_pointer_type(struct symbol *sym)
{
	/*
	 * Since pointers to incomplete types can be used,
	 * for example in a struct-declaration-list,
	 * the base type must *not* be examined here.
	 * It thus means that it needs to be done later,
	 * when the base type of the pointer is looked at.
	 */
	if (!sym->bit_size)
		sym->bit_size = bits_in_pointer;
	if (!sym->ctype.alignment)
		sym->ctype.alignment = pointer_alignment;
	if (sym->deferred_f_modifiers && sym->ctype.base_type) {
		struct symbol *target = examine_symbol_type(sym->ctype.base_type);

		while (target && target->type == SYM_NODE)
			target = target->ctype.base_type;
		if (target && target->type == SYM_FN) {
			sym->ctype.modifiers |= sym->deferred_f_modifiers;
			sym->deferred_f_was_fn = 1;
		}
		sym->deferred_f_modifiers = 0;
	}
	resolve_deferred_f_fallback(sym);
	if (sym->ctype.base_type &&
	    has_deferred_typeof_restrict(sym->ctype.base_type, 0) &&
	    examine_deferred_typeof_restrict(sym->ctype.base_type, 0)) {
		sym->suppressed_type_warn = 1;
		mark_type_warn_stack();
	}
	return sym;
}

struct symbol_list *dup_symbol_list(struct symbol_list *src)
{
	struct symbol_list *dst = NULL;
	struct symbol *sym;

	FOR_EACH_PTR(src, sym) {
		add_symbol(&dst, sym);
	} END_FOR_EACH_PTR(sym);
	return dst;
}

struct symbol *strip_array_qualifiers(struct symbol *type)
{
	struct symbol *elem, *copy;
	unsigned long strip;

	if (!type)
		return NULL;
	if (type->type != SYM_ARRAY && type->type != SYM_NODE)
		return type;
	elem = strip_array_qualifiers(type->ctype.base_type);
	strip = type->ctype.modifiers & MOD_QUALIFIER;
	if (elem == type->ctype.base_type && !strip && !type->ctype.as)
		return type;
	copy = alloc_symbol(type->pos, type->type);
	*copy = *type;
	copy->aux = NULL;
	copy->ctype.base_type = elem;
	copy->ctype.modifiers &= ~MOD_QUALIFIER;
	copy->ctype.as = NULL;
	if (copy->type == SYM_ARRAY) {
		copy->vla_freezes = dup_symbol_list(type->vla_freezes);
		copy->orig_array = type->orig_array ? type->orig_array : type;
	}
	return copy;
}

static struct symbol *strip_kr_fn_type(struct symbol *sym, int depth)
{
	struct symbol *res, *nb;

	if (!sym || depth > 32)
		return sym;
	switch (sym->type) {
	case SYM_NODE:
	case SYM_PTR:
	case SYM_ARRAY:
		nb = strip_kr_fn_type(sym->ctype.base_type, depth + 1);
		if (nb == sym->ctype.base_type)
			return sym;
		res = alloc_symbol(sym->pos, sym->type);
		*res = *sym;
		res->aux = NULL;
		res->ctype.base_type = nb;
		if (res->type == SYM_ARRAY) {
			res->vla_freezes = dup_symbol_list(sym->vla_freezes);
			res->orig_array = sym->orig_array ?
					  sym->orig_array : sym;
		}
		return res;
	case SYM_FN:
		if (sym->kr_args) {
			if (sym->kr_proto)
				return sym->kr_proto;
			res = alloc_symbol(sym->pos, SYM_FN);
			*res = *sym;
			res->aux = NULL;
			res->ctype.base_type = strip_kr_fn_type(
				sym->ctype.base_type, depth + 1);
			res->arguments = NULL;
			res->stmt = NULL;
			res->inline_stmt = NULL;
			res->kr_args = 0;
			res->no_proto = 1;
			res->kr_proto = NULL;
			return res;
		}
		nb = strip_kr_fn_type(sym->ctype.base_type, depth + 1);
		if (nb == sym->ctype.base_type)
			return sym;
		res = alloc_symbol(sym->pos, SYM_FN);
		*res = *sym;
		res->aux = NULL;
		res->ctype.base_type = nb;
		return res;
	default:
		return sym;
	}
}

bool typeof_reaches_resolving(struct symbol *sym, int depth)
{
	struct symbol *arg;

	while (sym) {
		if (sym->typeof_resolving)
			return true;
		if (depth++ > 256)
			return false;
		switch (sym->type) {
		case SYM_NODE:
		case SYM_PTR:
		case SYM_ARRAY:
		case SYM_RESTRICT:
		case SYM_FOULED:
		case SYM_BITFIELD:
		case SYM_TYPEOF:
		case SYM_TYPEOF_UNQUAL:
			sym = sym->ctype.base_type;
			continue;
		case SYM_FN:
			FOR_EACH_PTR(sym->arguments, arg) {
				if (typeof_reaches_resolving(arg, depth + 1))
					return true;
			} END_FOR_EACH_PTR(arg);
			sym = sym->ctype.base_type;
			continue;
		default:
			return false;
		}
	}
	return false;
}

static struct symbol *examine_typeof_helper(struct symbol *sym, bool qual)
{
	bool is_typename = !sym->initializer;
	struct symbol *typeof_target =
		qual ? typeof_unwrap_target(sym) : NULL;
	unsigned int saved_resolving = sym->typeof_resolving;
	struct symbol *base;
	unsigned long mod = 0;

	sym->typeof_resolving = 1;
	if (!is_typename &&
	    (type_diagnostics_suppressed() || type_warn_blocked()) &&
	    !suppress_type_warn_defer && !sym->raw_type_expr) {
		struct expression *raw =
			clone_probe_expr_replay(sym->initializer);

		if (raw) {
			sym->raw_type_expr = raw;
			sym->raw_type_err_suppressed = (suppress_errors > 0);
			sym->suppressed_type_warn = 1;
			mark_type_warn_stack();
		}
	}
	unevaluated_expr_depth++;
	if (!is_typename)
		base = evaluate_expression(sym->initializer);
	else
		base = examine_symbol_type(sym->ctype.base_type);
	unevaluated_expr_depth--;

	if (!base)
		base = &bad_ctype;
	if (typeof_reaches_resolving(base, 0)) {
		sparse_error(sym->pos, "recursive typeof");
		base = &bad_ctype;
	}
	sym->typeof_resolving = saved_resolving;
	while (base->type == SYM_NODE) {
		if (is_typename) {
			unsigned int node_align = node_typedef_alignment(base);

			mod |= base->ctype.modifiers &
			       ~(MOD_STORAGE | MOD_ACCESS | MOD_USERTYPE);
			if (qual && !sym->ctype.as && base->ctype.as)
				sym->ctype.as = base->ctype.as;
			if (base->ctype.contexts)
				concat_ptr_list((struct ptr_list *)base->ctype.contexts,
						(struct ptr_list **)&sym->ctype.contexts);
			propagate_typedef_alignment(sym, node_align);
			if (base->typedef_align_locked)
				sym->typedef_align_locked = 1;
		} else {
			mod |= base->ctype.modifiers & MOD_TYPEOF;
			if (base->typedef_alignment) {
				mod |= base->ctype.modifiers & MOD_ALIGNED;
				propagate_typedef_alignment(sym,
							    base->typedef_alignment);
				if (base->typedef_align_locked)
					sym->typedef_align_locked = 1;
			}
		}
		if (base->typeof_bitfield_warn_pending || base->raw_type_expr)
			sym->typeof_warn_src = base;
		else if (base->typeof_warn_src)
			sym->typeof_warn_src = base->typeof_warn_src;
		base = base->ctype.base_type;
	}
	if (base->type == SYM_ARRAY && (base->has_aligned || base->has_alignas))
		mod |= MOD_ALIGNED;
	if (!qual) {
		mod &= ~MOD_QUALIFIER;
		if (base->type != SYM_ARRAY)
			mod &= ~MOD_ATOMIC;
		sym->ctype.as = NULL;
		base = strip_array_qualifiers(base);
	}
	base = unnull_type(base);
	if (sym->typeof_mode) {
		if (base == &bad_ctype ||
		    (base->type == SYM_RESTRICT &&
		     base->ctype.base_type == &bad_ctype)) {
			base = &bad_ctype;
		} else {
			struct symbol *mtype = sym->typeof_mode->to_mode(base);
			if (!mtype) {
				sparse_error(sym->pos,
					     "don't know how to apply mode to %s",
					     show_typename(base));
			} else {
				base = mtype;
				/*
				 * Replacing base with a mode type discards
				 * prior _BitInt and signedness specifiers.
				 */
				mod = (mod & ~MOD_SPECIFIER) |
				      (mtype->ctype.modifiers & MOD_BITINT);
			}
		}
	}
	base = strip_kr_fn_type(base, 0);
	if (base->type == SYM_FN && (base->stmt || base->inline_stmt)) {
		struct symbol *fn = alloc_symbol(base->pos, SYM_FN);
		*fn = *base;
		fn->aux = NULL;
		fn->stmt = NULL;
		fn->inline_stmt = NULL;
		base = fn;
	}
	if (base->type == SYM_BITFIELD) {
		if (type_warnings_suppressed() || type_warn_blocked()) {
			if (!suppress_type_warn_defer) {
				sym->suppressed_type_warn = 1;
				sym->typeof_bitfield_warn_pending = 1;
				mark_type_warn_stack();
			}
		} else {
			warning(base->pos, "typeof applied to bitfield type");
			sym->typeof_bitfield_warn_pending = 0;
		}
	}
	sym->type = SYM_NODE;
	sym->typeof_resolved = 1;
	if (!qual)
		sym->typeof_unqual_resolved = 1;
	sym->typeof_target = typeof_target;
	sym->ctype.modifiers = mod;
	sym->ctype.base_type = base;
	return examine_node_type(sym);
}

static struct symbol *examine_typeof(struct symbol *sym)
{
	return examine_typeof_helper(sym, true);
}

static struct symbol *examine_typeof_unqual(struct symbol *sym)
{
	return examine_typeof_helper(sym, false);
}

/*
 * Fill in type size and alignment information for
 * regular SYM_TYPE things.
 */
static struct symbol *__examine_symbol_type(struct symbol *sym)
{
	switch (sym->type) {
	case SYM_FN: {
		unsigned int saved_expanding = sym->expanding;
		struct symbol *res;
		struct symbol *arg;

		sym->expanding = 1;
		res = examine_node_type(sym);
		examine_fn_deferred_typeof_args(sym);
		FOR_EACH_PTR(sym->arguments, arg) {
			if (arg->examined && arg->needs_reexam &&
			    arg->examined_gen != tag_def_gen &&
			    !is_layout_frozen(arg))
				examine_symbol_type(arg);
			if (arg->needs_reexam ||
			    (arg->decayed_array &&
			     arg->decayed_array->needs_reexam))
				sym->needs_reexam = 1;
		} END_FOR_EACH_PTR(arg);
		sym->expanding = saved_expanding;
		return res;
	}
	case SYM_NODE:
		return examine_node_type(sym);
	case SYM_ARRAY:
		return examine_array_type(sym);
	case SYM_STRUCT:
		return examine_struct_union_type(sym, 1);
	case SYM_UNION:
		return examine_struct_union_type(sym, 0);
	case SYM_PTR:
		return examine_pointer_type(sym);
	case SYM_ENUM:
		return examine_enum_type(sym);
	case SYM_BITFIELD:
		return examine_bitfield_type(sym);
	case SYM_BASETYPE:
		/* Size and alignment had better already be set up */
		return sym;
	case SYM_TYPEOF:
		return examine_typeof(sym);
	case SYM_TYPEOF_UNQUAL:
		return examine_typeof_unqual(sym);
	case SYM_PREPROCESSOR:
		sparse_error(sym->pos, "ctype on preprocessor command? (%s)", show_ident(sym->ident));
		return NULL;
	case SYM_UNINITIALIZED:
		sparse_error(sym->pos, "ctype on uninitialized symbol '%s'", show_typename(sym));
		return NULL;
	case SYM_RESTRICT:
	case SYM_FOULED: {
		struct symbol *base = examine_base_type(sym);
		if (sym->type == SYM_NODE) {
			sym->examined = 1;
			return examine_node_type(sym);
		}
		if (base) {
			struct symbol *ubase = base;
			int udepth = 0;
			bool enum_restrict_base =
				base->type == SYM_ENUM &&
				base->ctype.base_type &&
				base->ctype.base_type->type == SYM_RESTRICT &&
				base->ctype.base_type->enum_tag_restrict;
			bool incomplete_enum_base =
				base->type == SYM_ENUM &&
				(!base->ctype.base_type ||
				 base->ctype.base_type == &incomplete_ctype ||
				 (!base->defined && !base->fixed_type));
			if (sym->type == SYM_RESTRICT && incomplete_enum_base) {
				sym->bit_size = -1;
				sym->examined = 0;
				sym->needs_reexam = 1;
				return sym;
			}
			if (sym->type == SYM_RESTRICT &&
			    !sym->enum_tag_restrict && enum_restrict_base) {
				struct symbol *f = befoul(sym);
				struct symbol *tag_r = base->ctype.base_type;

				if (input_stream_tu_gen > 0 &&
				    (in_preamble(sym) ||
				     in_earlier_translation_unit(sym))) {
					record_tu_collapsed_restrict(sym, f);
					sym->tu_collapsed_restrict = 1;
					if (f)
						f->tu_collapsed_restrict = 1;
				}
				if (f) {
					struct symbol *tag_f = befoul(tag_r);

					if (!tag_f && !is_bitint_type(tag_r) &&
					    tag_r->bit_size < bits_in_int) {
						create_fouled(tag_r);
						tag_f = befoul(tag_r);
					}
					if (tag_f && tag_f != f) {
						f->ident = NULL;
						f->type = SYM_NODE;
						f->ctype.base_type = tag_f;
						f->ctype.modifiers &= ~MOD_SIGNEDNESS;
						f->examined = 0;
					} else if (!tag_f &&
						   (is_bitint_type(tag_r) ||
						    tag_r->bit_size >= bits_in_int)) {
						f->ident = NULL;
						f->type = SYM_NODE;
						f->ctype.base_type = base;
						f->ctype.modifiers &= ~MOD_SIGNEDNESS;
						f->bit_size = 0;
						f->ctype.alignment = 0;
						f->examined = 0;
					} else {
						f->ctype.base_type = tag_r;
						f->ident = tag_r->ident;
						f->examined = 0;
					}
				}
				sym->ident = NULL;
				sym->type = SYM_NODE;
				sym->ctype.base_type = base;
				sym->ctype.modifiers &= ~MOD_SIGNEDNESS;
				return examine_node_type(sym);
			}
			if (sym->type == SYM_RESTRICT &&
			    base != &bad_ctype && !is_int_type(base)) {
				sparse_error(sym->pos, "invalid modifier");
				sym->ctype.base_type = &bad_ctype;
				return sym;
			}
			if (sym->bit_size <= 0)
				sym->bit_size = base->bit_size;
			while ((ubase->type == SYM_NODE ||
				ubase->type == SYM_RESTRICT) &&
			       ubase->ctype.base_type && udepth++ < 64)
				ubase = ubase->ctype.base_type;
			if (needs_reexamination(base) ||
			    (sym->type == SYM_RESTRICT &&
			     base->type == SYM_ENUM))
				sym->needs_reexam = 1;
			if (sym->type == SYM_RESTRICT) {
				if (!sym->ctype.alignment ||
				    sym->ctype.alignment < base->ctype.alignment)
					sym->ctype.alignment = base->ctype.alignment;
				if (ubase->ctype.modifiers & MOD_BITINT) {
					sym->ctype.modifiers |= MOD_BITINT;
					sym->bitint_width = ubase->bitint_width;
				}
				sym->ctype.modifiers |= base->ctype.modifiers & MOD_SIGNEDNESS;
				sym->rank = base->rank;
				if (sym->bit_size > 0 && sym->bit_size < bits_in_int &&
				    !is_bitint_type(sym) && !befoul(sym))
					create_fouled(sym);
			} else {
				if (base == &bad_ctype) {
					sym->ctype.base_type = &bad_ctype;
					return sym;
				}
				if (is_bitint_type(base) ||
				    base->bit_size >= bits_in_int) {
					sym->ident = NULL;
					sym->type = SYM_NODE;
					sym->ctype.base_type = base;
					sym->ctype.modifiers &= ~MOD_SIGNEDNESS;
					sym->bit_size = 0;
					sym->ctype.alignment = 0;
					return examine_node_type(sym);
				}
				{
					struct symbol *canon = befoul(base);

					if (canon && canon != sym) {
						sym->ident = NULL;
						sym->type = SYM_NODE;
						sym->ctype.base_type = canon;
						sym->ctype.modifiers &= ~MOD_SIGNEDNESS;
						sym->bit_size = 0;
						sym->ctype.alignment = 0;
						return examine_node_type(sym);
					}
				}
				sym->bit_size = bits_in_int;
				sym->ctype.alignment = int_ctype.ctype.alignment;
				sym->ctype.modifiers &= ~MOD_SIGNEDNESS;
				sym->ctype.modifiers |= MOD_SIGNED;
			}
		}
		return sym;
	}
	default:
		sparse_error(sym->pos, "Examining unknown symbol type %d", sym->type);
		break;
	}
	return sym;
}

struct symbol *examine_symbol_type(struct symbol *sym)
{
	struct access_frame frame;
	struct type_warn_frame warn_frame = {
		.prev = type_warn_stack,
	};
	struct symbol *ret;

	if (!sym)
		return sym;

	if (sym->type_accessed_syms) {
		struct symbol *s;

		FOR_EACH_PTR(sym->type_accessed_syms, s) {
			if (deferring_duplicate_checks)
				record_access_frames(s);
			else
				access_symbol(s);
		} END_FOR_EACH_PTR(s);
	}

	if (sym->suppressed_type_warn && !type_diagnostics_suppressed())
		replay_suppressed_type_warnings(sym);
	if (sym->type == SYM_ARRAY && sym->examined && sym->needs_reexam &&
	    sym->examined_gen != tag_def_gen && !is_layout_frozen(sym))
		clear_array_reexam_state(sym);

	/* Already done? */
	if (sym->examined &&
	    (!sym->needs_reexam || sym->examined_gen == tag_def_gen ||
	     is_layout_frozen(sym))) {
		if (sym->suppressed_type_warn)
			mark_type_warn_stack();
		return sym;
	}
	sym->examined = 1;
	sym->needs_reexam = 0;
	sym->layout_frozen = 0;
	sym->examined_gen = tag_def_gen;
	push_access_frame(&type_access_tracker, &frame, sym, false);
	type_warn_stack = &warn_frame;
	ret = __examine_symbol_type(sym);
	type_warn_stack = warn_frame.prev;
	if (warn_frame.has_suppressed || sym->suppressed_type_warn) {
		sym->suppressed_type_warn = 1;
		mark_type_warn_stack();
	}
	pop_access_frame(&type_access_tracker, &frame,
			 &sym->type_accessed_syms);
	return ret;
}

const char* get_type_name(enum type type)
{
	const char *type_lookup[] = {
	[SYM_UNINITIALIZED] = "uninitialized",
	[SYM_PREPROCESSOR] = "preprocessor",
	[SYM_BASETYPE] = "basetype",
	[SYM_NODE] = "node",
	[SYM_PTR] = "pointer",
	[SYM_FN] = "function",
	[SYM_ARRAY] = "array",
	[SYM_STRUCT] = "struct",
	[SYM_UNION] = "union",
	[SYM_ENUM] = "enum",
	[SYM_TYPEOF] = "typeof",
	[SYM_TYPEOF_UNQUAL] = "typeof_unqual",
	[SYM_BITFIELD] = "bitfield",
	[SYM_LABEL] = "label",
	[SYM_RESTRICT] = "restrict",
	[SYM_FOULED] = "fouled",
	[SYM_KEYWORD] = "keyword",
	[SYM_BAD] = "bad"};

	if (type <= SYM_BAD)
		return type_lookup[type];
	else
		return NULL;
}

struct symbol *examine_pointer_target(struct symbol *sym)
{
	return examine_base_type(sym);
}

static struct symbol_list *restr, *fouled;

void create_fouled(struct symbol *type)
{
	if (!is_bitint_type(type) && type->bit_size < bits_in_int) {
		struct symbol *new = alloc_symbol(type->pos, type->type);
		*new = *type;
		new->aux = NULL;
		new->bit_size = bits_in_int;
		new->ctype.alignment = int_ctype.ctype.alignment;
		new->rank = 0;
		new->type = SYM_FOULED;
		new->examined = 0;
		new->ctype.base_type = type;
		add_symbol(&restr, type);
		add_symbol(&fouled, new);
	}
}

struct symbol *get_lazy_fouled(struct symbol *type)
{
	struct symbol *t1, *t2;

	while (type && type->type == SYM_NODE)
		type = type->ctype.base_type;
	if (!type)
		return NULL;
	PREPARE_PTR_LIST(restr, t1);
	PREPARE_PTR_LIST(fouled, t2);
	for (;;) {
		if (t1 == type)
			return t2;
		if (!t1)
			break;
		NEXT_PTR_LIST(t1);
		NEXT_PTR_LIST(t2);
	}
	FINISH_PTR_LIST(t2);
	FINISH_PTR_LIST(t1);
	t2 = alloc_symbol(type->pos, type->type);
	*t2 = *type;
	t2->aux = NULL;
	t2->bit_size = bits_in_int;
	t2->ctype.alignment = int_ctype.ctype.alignment;
	t2->rank = 0;
	t2->type = SYM_FOULED;
	t2->examined = 0;
	t2->examined_once = 0;
	clear_suppressed_type_warnings(t2);
	t2->ctype.base_type = type;
	add_symbol(&restr, type);
	add_symbol(&fouled, t2);
	return t2;
}

struct symbol *befoul(struct symbol *type)
{
	struct symbol *t1, *t2;
	while (type->type == SYM_NODE)
		type = type->ctype.base_type;
	PREPARE_PTR_LIST(restr, t1);
	PREPARE_PTR_LIST(fouled, t2);
	for (;;) {
		if (t1 == type) {
			struct symbol *res = examine_symbol_type(t2);

			if (res->type == SYM_NODE && res->ctype.base_type == t1)
				return NULL;
			return res;
		}
		if (!t1)
			break;
		NEXT_PTR_LIST(t1);
		NEXT_PTR_LIST(t2);
	}
	FINISH_PTR_LIST(t2);
	FINISH_PTR_LIST(t1);
	return NULL;
}

static void inherit_declaration(struct symbol *sym, struct symbol *prev)
{
	unsigned long mods = prev->ctype.modifiers;

	// inherit function and declaration attributes
	sym->ctype.modifiers |= mods & (MOD_FUN_ATTR | MOD_WEAK | MOD_ALIGNED | MOD_NONSTRING);
	if ((mods & MOD_ALIGNED) && prev->ctype.alignment > sym->ctype.alignment)
		sym->ctype.alignment = prev->ctype.alignment;
	if (prev->explicit_alignment > sym->explicit_alignment)
		sym->explicit_alignment = prev->explicit_alignment;
	if (prev->has_aligned)
		sym->has_aligned = 1;
}

/*
 * A declaration with 'extern' at block scope declares an object or a
 * function with external linkage if no declaration at file scope is
 * visible. All such declarations and also later declarations at file scope
 * refer to the same object or function, although a declaration at block
 * scope is no longer visible after the end of its block. Hence, remember
 * each such declaration in the NS_BLOCK_EXTERN namespace of the file scope
 * and chain later declarations to it, such that these are checked against
 * all earlier block-scope declarations without leaking across translation
 * units.
 */
static void add_block_extern_at(struct symbol *sym, struct symbol *anchor)
{
	struct symbol *ext;
	struct scope *scope = in_preamble(sym) ? global_scope : file_scope;

	for (ext = sym->ident->symbols; ext; ext = ext->next_id) {
		if (ext->namespace == NS_BLOCK_EXTERN && ext->scope == scope &&
		    same_block_extern_sym(ext->block_extern, sym))
			return;
	}
	ext = alloc_symbol(sym->pos, SYM_NODE);
	ext->block_extern = sym;
	if (anchor && anchor->ident == sym->ident) {
		ext->namespace = NS_BLOCK_EXTERN;
		ext->ident = sym->ident;
		ext->bound = 1;
		ext->next_id = anchor->next_id;
		anchor->next_id = ext;
		bind_scope(ext, scope);
	} else {
		bind_symbol_with_scope(ext, sym->ident, NS_BLOCK_EXTERN, scope);
	}
}

static void add_block_extern(struct symbol *sym)
{
	add_block_extern_at(sym, NULL);
}

void update_block_extern_clone(struct symbol *sym)
{
	struct symbol *s;

	if (!sym || !sym->ident || !(sym->ctype.modifiers & MOD_EXTERN))
		return;
	for (s = sym->ident->symbols;
	     s && !is_self_block_extern(s, sym);
	     s = s->next_id) {
		struct symbol *later = s->namespace == NS_BLOCK_EXTERN ?
				       s->block_extern : s;
		struct symbol *p;

		if (!later || later == sym || in_earlier_translation_unit(later))
			continue;
		for (p = later; p && p->same_symbol &&
		     !in_earlier_translation_unit(p->same_symbol);
		     p = p->same_symbol) {
			if (p->same_symbol != sym &&
			    same_block_extern_sym(p->same_symbol, sym)) {
				p->same_symbol = sym;
				break;
			}
		}
	}
	if (s && s->namespace == NS_BLOCK_EXTERN && s->block_extern &&
	    s->block_extern != sym && !in_preamble(s->block_extern)) {
		s->block_extern->eval_dup_checked = 1;
		s->block_extern = sym;
	}
}

void add_pending_block_extern(struct symbol *sym)
{
	if (!sym || !sym->ident)
		return;
	add_block_extern(sym);
}

bool has_pending_block_extern(const struct symbol *sym)
{
	struct symbol *ext;

	if (!sym || !sym->ident)
		return false;
	for (ext = sym->ident->symbols; ext; ext = ext->next_id) {
		struct symbol *cand;

		if (ext->namespace != NS_BLOCK_EXTERN)
			continue;
		cand = ext->block_extern;
		if (cand && cand != sym && !cand->examined &&
		    !(cand->ctype.modifiers & MOD_EXTERN) &&
		    !in_earlier_translation_unit(cand))
			return true;
	}
	return false;
}

static bool in_same_symbol_chain(struct symbol *head, struct symbol *target)
{
	struct symbol *p;

	for (p = head; p; p = p->same_symbol) {
		if (p == target)
			return true;
		if (in_earlier_translation_unit(p))
			break;
	}
	return false;
}

/*
 * Find the most recent block-scope extern declaration of @sym->ident that does
 * not already refer to @sym (e.g. a declaration of a function in the body of
 * that function, which would make the declaration chain circular and hide
 * earlier block-scope declarations). When @next is non-NULL, require the
 * returned declaration to be in the same declaration chain as @next.
 */
static struct symbol *find_block_extern_from(struct symbol *start,
					     struct symbol *sym,
					     struct symbol *next)
{
	struct symbol *ext;

	for (ext = start; ext; ext = ext->next_id) {
		if (ext->namespace != NS_BLOCK_EXTERN)
			continue;
		if (!(ext->block_extern->ctype.modifiers & MOD_EXTERN))
			continue;
		if (in_same_symbol_chain(ext->block_extern, sym))
			continue;
		if (!next && (ext->block_extern->ctype.modifiers & MOD_STATIC))
			continue;
		if (!next || in_same_symbol_chain(ext->block_extern, next))
			return ext->block_extern;
	}
	return NULL;
}

static struct symbol *find_block_extern(struct symbol *sym, struct symbol *next)
{
	return find_block_extern_from(sym->ident->symbols, sym, next);
}
static bool is_external_toplevel(const struct symbol *sym)
{
	return (sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC)) ==
	       MOD_TOPLEVEL;
}

static bool is_block_extern(const struct symbol *sym)
{
	return sym->namespace == NS_SYMBOL &&
	       !(sym->ctype.modifiers & MOD_TOPLEVEL) &&
	       (sym->ctype.modifiers & MOD_EXTERN);
}

static struct symbol *find_earlier_tu_decl(struct symbol *start,
					   const struct symbol *sym)
{
	struct symbol *p;

	for (p = start; p; p = p->next_id) {
		if (p->namespace == sym->namespace &&
		    p->scope == sym->scope &&
		    in_earlier_translation_unit(p) &&
		    !p->enum_member)
			return p;
	}
	return NULL;
}

static void link_symbol_prev(struct symbol *sym, struct symbol *next,
			     bool check_block_ext, bool record_block_ext)
{
	struct symbol *prev = next;
	bool add_ext = record_block_ext;

	if (check_block_ext) {
		struct symbol *ext = find_block_extern(sym, next);
		if (ext) {
			prev = ext;
			if (is_block_extern(sym))
				add_ext = true;
		}
	}
	sym->same_symbol = prev;
	inherit_declaration(sym, prev);
	if (add_ext)
		add_block_extern(sym);
}

static void check_block_extern(struct symbol *sym)
{
	struct symbol *ext;

	if (sym->namespace != NS_SYMBOL || sym->enum_member)
		return;
	if (!is_external_toplevel(sym) && !is_block_extern(sym))
		return;
	ext = find_block_extern(sym, NULL);
	if (ext) {
		sym->same_symbol = ext;
		inherit_declaration(sym, ext);
	}
	if (is_block_extern(sym))
		add_block_extern(sym);
}

/*
 * Link @sym to an earlier declaration from the preamble or from the current
 * translation unit. Return the most recent declaration from an earlier
 * translation unit in the scope of @sym via @earlier.
 */
static void link_declaration(struct symbol *sym, struct symbol **earlier)
{
	int warned = 0;
	bool file_scope_decl = false;
	bool shadowed = false;
	struct symbol *earlier_tu_same = NULL;
	struct symbol *next = sym;
	bool static_toplevel = sym->namespace == NS_SYMBOL &&
		(sym->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC)) ==
		(MOD_TOPLEVEL | MOD_STATIC);

	while ((next = next->next_id) != NULL) {
		if (next->namespace != sym->namespace) {
			if (sym->namespace == NS_SYMBOL &&
			    next->namespace == NS_TYPEDEF &&
			    !in_earlier_translation_unit(next))
				shadowed = true;
			continue;
		}
		if (sym->scope == next->scope) {
			bool block_ext, toplevel_ext;

			if (in_earlier_translation_unit(next)) {
				if (!earlier_tu_same && !next->enum_member)
					earlier_tu_same = next;
				continue;
			}
			/*
			 * Non-preamble bare inline declarations are bound in
			 * file_scope to isolate them across translation units,
			 * but still have external linkage. Do not link a later
			 * static declaration to a non-preamble bare inline
			 * declaration in file_scope, while keeping preamble
			 * and explicit extern inline conflicts linked.
			 */
			if (static_toplevel && !next->enum_member &&
			    !in_preamble(next) &&
			    is_external_toplevel(next) &&
			    (next->ctype.modifiers & MOD_INLINE) &&
			    !next->explicit_extern && !next->extern_def)
				continue;
			if (!(sym->ctype.modifiers & MOD_TOPLEVEL) &&
			    !next->enum_member &&
			    get_sym_type(sym) == SYM_FN &&
			    get_sym_type(next) == SYM_FN) {
				if (!(sym->ctype.modifiers & MOD_EXTERN) &&
				    (next->ctype.modifiers & MOD_EXTERN)) {
					sparse_error(sym->pos,
						     "static declaration of '%s' follows non-static declaration",
						     show_ident(sym->ident));
					info(next->pos, "originally declared here");
					return;
				}
				if ((sym->ctype.modifiers & MOD_EXTERN) &&
				    !(next->ctype.modifiers & MOD_EXTERN)) {
					sparse_error(sym->pos,
						     "non-static declaration of '%s' follows static declaration",
						     show_ident(sym->ident));
					info(next->pos, "originally declared here");
					return;
				}
			}
			block_ext = is_block_extern(sym) &&
				    (next->ctype.modifiers & MOD_EXTERN);
			if (block_ext && (next->ctype.modifiers & MOD_STATIC))
				sym->ctype.modifiers |= MOD_STATIC;
			toplevel_ext = sym->namespace == NS_SYMBOL &&
				       (sym->ctype.modifiers & MOD_TOPLEVEL);
			link_symbol_prev(sym, next, block_ext || toplevel_ext,
					 false);
			*earlier = earlier_tu_same;
			return;
		}
		if (in_earlier_translation_unit(next))
			continue;
		/*
		 * Extern in block level matches a TOPLEVEL non-static symbol,
		 * or an unshadowed visible TOPLEVEL static symbol (C11 6.2.2p4).
		 * A TOPLEVEL non-static symbol also matches an earlier TOPLEVEL
		 * non-static symbol across file_scope and global_scope.
		 */
		if (!file_scope_decl &&
		    ((sym->ctype.modifiers & MOD_EXTERN) ||
		     (sym->namespace == NS_SYMBOL &&
		      is_external_toplevel(sym)))) {
			if (!next->enum_member && is_external_toplevel(next)) {
				bool record = sym->namespace == NS_SYMBOL &&
					      !(sym->ctype.modifiers & MOD_TOPLEVEL);

				link_symbol_prev(sym, next,
						 sym->namespace == NS_SYMBOL,
						 record);
				if (!earlier_tu_same && sym->scope == global_scope)
					earlier_tu_same =
						find_earlier_tu_decl(next->next_id, sym);
				*earlier = earlier_tu_same;
				return;
			}
			if (!shadowed && is_block_extern(sym) &&
			    !next->enum_member &&
			    (next->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC)) ==
			    (MOD_TOPLEVEL | MOD_STATIC)) {
				sym->ctype.modifiers |= MOD_STATIC;
				link_symbol_prev(sym, next, true, true);
				*earlier = earlier_tu_same;
				return;
			}
		}
		/*
		 * Link a static declaration to an earlier extern inline or
		 * gnu_inline external definition such that conflicts are
		 * reported. Keep a -include preamble 'extern inline
		 * __attribute__((gnu_inline))' declaration overridable and a
		 * bare preamble inline declaration isolated.
		 */
		if (!file_scope_decl && static_toplevel &&
		    sym->scope == file_scope && next->scope == global_scope &&
		    !next->enum_member &&
		    is_external_toplevel(next) &&
		    (next->ctype.modifiers & MOD_INLINE) &&
		    (in_preamble(next) ?
		     next->extern_def ||
		     (next->explicit_extern &&
		      !(next->ctype.modifiers & MOD_GNU_INLINE)) :
		     next->explicit_extern || next->extern_def)) {
			link_symbol_prev(sym, next, true, false);
			*earlier = earlier_tu_same;
			return;
		}
		/*
		 * The preamble is parsed before the first file scope is
		 * created. Hence, a static declaration from the preamble is
		 * not in the scope of a file_scope declaration in this
		 * translation unit although the latter may redeclare the former.
		 */
		if (sym->namespace == NS_SYMBOL && sym->scope == file_scope &&
		    (sym->ctype.modifiers & MOD_TOPLEVEL) &&
		    !next->enum_member && in_preamble(next) &&
		    (next->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC)) ==
		    (MOD_TOPLEVEL | MOD_STATIC)) {
			link_symbol_prev(sym, next, true, false);
			return;
		}
		if (sym->namespace == NS_TYPEDEF && sym->scope == file_scope &&
		    in_preamble(next) && toplevel(next->scope)) {
			link_symbol_prev(sym, next, false, false);
			return;
		}
		if (!shadowed && !next->enum_member &&
		    (next->ctype.modifiers & MOD_TOPLEVEL))
			file_scope_decl = true;
		else if (next->enum_member ||
			 !(next->ctype.modifiers & (MOD_TOPLEVEL | MOD_EXTERN)))
			shadowed = true;

		if (!Wshadow || warned)
			continue;
		if (get_sym_type(next) == SYM_FN)
			continue;
		warned = 1;
		warning(sym->pos, "symbol '%s' shadows an earlier one", show_ident(sym->ident));
		info(next->pos, "originally declared here");
	}
	if (!file_scope_decl)
		check_block_extern(sym);
	*earlier = earlier_tu_same;
}

static void set_visible_same(struct symbol *sym)
{
	struct symbol *next;

	if ((sym->namespace != NS_SYMBOL && sym->namespace != NS_TYPEDEF) ||
	    !sym->same_symbol)
		return;
	for (next = sym->next_id; next; next = next->next_id) {
		if (next->namespace != NS_SYMBOL &&
		    next->namespace != NS_TYPEDEF)
			continue;
		if (in_earlier_translation_unit(next))
			continue;
		if (next->namespace == sym->namespace &&
		    (in_decl_chain(sym->same_symbol, next) ||
		     (next->same_symbol &&
		      in_decl_chain(sym->same_symbol,
				    next->same_symbol))))
			sym->visible_same = next;
		return;
	}
}

void check_declaration(struct symbol *sym)
{
	struct symbol *earlier = NULL, *last, *rest;

	link_declaration(sym, &earlier);
	if (earlier) {
		/*
		 * @sym also redeclares @earlier, a declaration from an earlier
		 * translation unit. Only declarations from the preamble can be
		 * older than @earlier. Hence, insert @earlier after the last
		 * declaration from the current translation unit in the chain
		 * of @sym if the rest of that chain is also in the chain of
		 * @earlier, such that e.g. multiple definitions and multiple
		 * initializers are reported.
		 */
		for (last = sym; (rest = last->same_symbol) != NULL; last = rest)
			if (in_preamble(rest) || in_earlier_translation_unit(rest))
				break;
		if (!rest || in_decl_chain(earlier, rest)) {
			struct symbol *p = sym;

			last->same_symbol = earlier;
			inherit_declaration(sym, earlier);
			/* The block-scope declarations in between redeclare @earlier too. */
			while (p != last) {
				p = p->same_symbol;
				if (!p->definition)
					p->definition = earlier->definition;
			}
		}
	}
	set_visible_same(sym);
}

/*
 * A declaration of a function at block scope in the body of that function
 * has been parsed before the definition of that function was complete. Let
 * such declarations refer to the definition @decl and inherit any attributes
 * @decl obtained from earlier declarations.
 */
void set_block_extern_definition(struct symbol *decl)
{
	struct symbol *ext, *p;

	if (!decl->ident)
		return;
	for (ext = decl->ident->symbols; ext; ext = ext->next_id) {
		if (ext->namespace != NS_BLOCK_EXTERN)
			continue;
		if (!(ext->block_extern->ctype.modifiers & MOD_EXTERN))
			continue;
		if (!in_same_symbol_chain(ext->block_extern, decl))
			continue;
		for (p = ext->block_extern; p != decl; p = p->same_symbol) {
			if (!p->definition)
				p->definition = decl;
			inherit_declaration(p, decl);
		}
	}
}

/*
 * Return the definition of @sym to use in the current translation unit.
 * When @sym is a preamble declaration whose ->definition still points to an
 * earlier translation unit's non-inline definition (preserved for cross-TU
 * duplicate-definition checks), prefer a current-TU extern/inline definition
 * bound in file_scope that redeclares @sym.
 */
struct symbol *current_tu_definition(struct symbol *sym)
{
	struct symbol *def = sym->definition;
	struct symbol *cur;

	if (def && !in_earlier_translation_unit(def))
		return def;
	if (!in_preamble(sym) || !sym->ident)
		return def;
	for (cur = sym->ident->symbols; cur; cur = cur->next_id) {
		struct symbol *p;

		if (cur->namespace != NS_SYMBOL)
			continue;
		if (in_earlier_translation_unit(cur) || in_preamble(cur))
			continue;
		if (cur->scope != file_scope)
			continue;
		if (!cur->definition || in_earlier_translation_unit(cur->definition))
			continue;
		if (sym->ctype.modifiers & MOD_STATIC) {
			if (!(cur->definition->ctype.modifiers & MOD_STATIC))
				continue;
		} else if (!is_extern_inline(cur->definition) ||
			   is_gnu_inline_extern_def(cur->definition)) {
			continue;
		}
		for (p = cur->definition->same_symbol; p; p = p->same_symbol)
			if (p == sym)
				return cur->definition;
	}
	return def;
}

/*
 * Whether @sym is declared with a function type. Unlike
 * is_function(sym->ctype.base_type), also recognize typeof() declarators
 * that have not been examined yet, e.g. 'inline typeof(f) f;', without
 * examining or evaluating anything: follow typeof() of a symbol or of a
 * type name and symbol nodes up to a fixed depth.
 */
bool is_function_type_decl(const struct symbol *sym)
{
	struct symbol *type = sym->ctype.base_type;
	int derefs = 0;
	int depth;

	for (depth = 0; type && depth < 64; depth++) {
		struct expression *expr;

		switch (type->type) {
		case SYM_FN:
			return true;
		case SYM_NODE:
			type = type->ctype.base_type;
			break;
		case SYM_PTR:
		case SYM_ARRAY:
			if (!derefs)
				return false;
			derefs--;
			type = type->ctype.base_type;
			break;
		case SYM_TYPEOF:
		case SYM_TYPEOF_UNQUAL:
			expr = type->initializer;
			if (!expr) {
				/* Deferred typeof(type-name) or mode wrapper. */
				if (type->typeof_mode)
					return false;
				type = type->ctype.base_type;
				break;
			}
			while (expr->type == EXPR_PREOP && expr->unop) {
				if (expr->op == '(') {
					expr = expr->unop;
				} else if (expr->op == '*') {
					derefs++;
					expr = expr->unop;
				} else if (expr->op == '&' && derefs > 0) {
					derefs--;
					expr = expr->unop;
				} else {
					break;
				}
			}
			if (expr->type != EXPR_SYMBOL && expr->type != EXPR_TYPE)
				return false;
			type = expr->symbol;
			break;
		default:
			return false;
		}
	}
	return false;
}

/*
 * Whether @sym is an extern_def definition or a -include preamble definition
 * that a non-preamble redeclaration in the current translation unit promoted
 * to an external definition.
 */
bool is_current_tu_promoted_extern_def(const struct symbol *sym)
{
	struct symbol *p;

	if (!sym)
		return false;
	if (sym->extern_def)
		return true;
	if (!in_preamble(sym) || !sym->ident)
		return false;
	for (p = sym->ident->symbols; p; p = p->next_id) {
		if (p->namespace != NS_SYMBOL)
			continue;
		if (p->extern_def && p->definition == sym &&
		    !in_preamble(p) && !in_earlier_translation_unit(p))
			return true;
	}
	return false;
}

/*
 * Whether @sym is an inline-only non-static function definition in the current
 * translation unit (so no out-of-line external definition may be emitted).
 */
bool is_inline_only_in_current_tu(struct symbol *sym)
{
	return is_inline_only_def(sym) &&
	       !is_current_tu_promoted_extern_def(sym);
}

static void inherit_static(struct symbol *sym)
{
	struct symbol *prev;

	if (sym->ctype.modifiers & MOD_STATIC)
		return;

	for (prev = sym->next_id; prev; prev = prev->next_id) {
		if (prev->namespace != NS_SYMBOL &&
		    prev->namespace != NS_TYPEDEF)
			continue;
		if (in_earlier_translation_unit(prev))
			continue;
		if (prev->namespace != NS_SYMBOL || prev->enum_member)
			return;
		if (prev->scope != file_scope && !in_preamble(prev))
			return;

		sym->ctype.modifiers |= prev->ctype.modifiers & MOD_STATIC;

		// previous declarations are already converted
		return;
	}
}

void bind_symbol_with_scope(struct symbol *sym, struct ident *ident, enum namespace ns, struct scope *scope)
{
	if (sym->bound) {
		sparse_error(sym->pos, "internal error: symbol type already bound");
		return;
	}
	if (ident->reserved && (ns & (NS_TYPEDEF | NS_STRUCT | NS_LABEL | NS_SYMBOL))) {
		sparse_error(sym->pos, "Trying to use reserved word '%s' as identifier", show_ident(ident));
		return;
	}
	sym->namespace = ns;
	sym->next_id = ident->symbols;
	ident->symbols = sym;
	if (sym->ident && sym->ident != ident)
		warning(sym->pos, "Symbol '%s' already bound", show_ident(sym->ident));
	sym->ident = ident;
	sym->bound = 1;

	if (ns == NS_SYMBOL && toplevel(scope)) {
		unsigned mod = MOD_ADDRESSABLE | MOD_TOPLEVEL;

		if ((sym->ctype.modifiers & MOD_CONSTEXPR) &&
		    !(sym->ctype.modifiers & MOD_EXTERN))
			sym->ctype.modifiers |= MOD_STATIC;

		inherit_static(sym);
		sym->ctype.modifiers |= MOD_TOPLEVEL;

		scope = global_scope;
		if (sym->ctype.modifiers & MOD_STATIC ||
		    (is_extern_inline(sym) && !is_gnu_inline_extern_def(sym))) {
			scope = file_scope;
			mod = MOD_TOPLEVEL;
		}
		sym->ctype.modifiers |= mod;
	}
	bind_scope(sym, scope);
}

void bind_symbol(struct symbol *sym, struct ident *ident, enum namespace ns)
{
	struct scope *scope = block_scope;;

	if (ns == NS_MACRO)
		scope = file_scope;
	if (ns == NS_LABEL)
		scope = function_scope;
	bind_symbol_with_scope(sym, ident, ns, scope);
}

struct symbol *create_symbol(int stream, const char *name, int type, int namespace)
{
	struct ident *ident = built_in_ident(name);
	struct symbol *sym = lookup_symbol(ident, namespace);

	if (sym && sym->type != type)
		die("symbol %s created with different types: %d old %d", name,
				type, sym->type);

	if (!sym) {
		struct token *token = built_in_token(stream, ident);

		sym = alloc_symbol(token->pos, type);
		bind_symbol(sym, token->ident, namespace);
	}
	return sym;
}


/*
 * Abstract types
 */
struct symbol	int_type,
		fp_type;

/*
 * C types (i.e. actual instances that the abstract types
 * can map onto)
 */
struct symbol	bool_ctype, void_ctype, type_ctype,
		char_ctype, schar_ctype, uchar_ctype,
		short_ctype, sshort_ctype, ushort_ctype,
		int_ctype, sint_ctype, uint_ctype,
		long_ctype, slong_ctype, ulong_ctype,
		llong_ctype, sllong_ctype, ullong_ctype,
		int128_ctype, sint128_ctype, uint128_ctype,
		float_ctype, double_ctype, ldouble_ctype,
		string_ctype, ptr_ctype, lazy_ptr_ctype,
		incomplete_ctype, label_ctype, bad_ctype,
		null_ctype, nullptr_ctype;
struct symbol	autotype_ctype;
struct symbol	schar_ptr_ctype, short_ptr_ctype;
struct symbol	int_ptr_ctype, uint_ptr_ctype;
struct symbol	long_ptr_ctype, ulong_ptr_ctype;
struct symbol	llong_ptr_ctype, ullong_ptr_ctype;
struct symbol	size_t_ptr_ctype, intmax_ptr_ctype, ptrdiff_ptr_ctype;
struct symbol	float32_ctype, float32x_ctype;
struct symbol	float64_ctype, float64x_ctype;
struct symbol	float128_ctype;
struct symbol	const_void_ctype, const_char_ctype;
struct symbol	const_ptr_ctype, const_string_ctype;
struct symbol	const_wchar_ctype, const_wstring_ctype;
struct symbol	volatile_void_ctype, volatile_ptr_ctype;
struct symbol	const_volatile_void_ctype, const_volatile_ptr_ctype;
struct symbol	volatile_bool_ctype, volatile_bool_ptr_ctype;

struct symbol	zero_int;

#define __INIT_IDENT(str, res) { .len = sizeof(str)-1, .name = str, .reserved = res }
#define __IDENT(n,str,res) \
	struct ident n  = __INIT_IDENT(str,res)

#include "ident-list.h"

void init_symbols(void)
{
	int stream = init_stream(NULL, "builtin", -1, includepath);

#define __IDENT(n,str,res) \
	hash_ident(&n)
#include "ident-list.h"

	init_parser(stream);
}

// For fix-sized types
static int bits_in_type32 = 32;
static int bits_in_type64 = 64;
static int bits_in_type128 = 128;

#define T_BASETYPE      SYM_BASETYPE, 0, 0, NULL, NULL, NULL
#define T_INT(R, S, M)  SYM_BASETYPE, M, R, &bits_in_##S, &max_int_alignment, &int_type
#define T__INT(R, S)    T_INT(R, S, MOD_SIGNED)
#define T_SINT(R, S)    T_INT(R, S, MOD_ESIGNED)
#define T_UINT(R,S)     T_INT(R, S, MOD_UNSIGNED)
#define T_INT128(M)     SYM_BASETYPE, M, 3, &bits_in_type128, &int128_alignment, &int_type
#define T_FLOAT_(R,S,A) SYM_BASETYPE, 0, R, &bits_in_##S, A, &fp_type
#define T_FLOAT(R, S)   T_FLOAT_(R, S, &max_fp_alignment)
#define T_PTR(B)        SYM_PTR, 0, 0, &bits_in_pointer, &pointer_alignment, B
#define T_NODE(M,B,S,A) SYM_NODE, M, 0, S, A, B
#define T_CONST(B,S,A)  T_NODE(MOD_CONST, B, S, A)

static const struct ctype_declare {
	struct symbol *ptr;
	enum type type;
	unsigned long modifiers;
	int rank;
	int *bit_size;
	int *maxalign;
	struct symbol *base_type;
} ctype_declaration[] = {
	{ &bool_ctype,         T_INT(-3, bool, MOD_UNSIGNED) },
	{ &void_ctype,         T_BASETYPE },
	{ &type_ctype,         T_BASETYPE },
	{ &incomplete_ctype,   T_BASETYPE },
	{ &autotype_ctype,     T_BASETYPE },
	{ &bad_ctype,          T_BASETYPE },
	{ &nullptr_ctype,      SYM_BASETYPE, 0, 0, &bits_in_pointer, &pointer_alignment, NULL },

	{ &char_ctype,         T__INT(-2, char) },
	{ &schar_ctype,        T_SINT(-2, char) },
	{ &uchar_ctype,        T_UINT(-2, char) },
	{ &short_ctype,        T__INT(-1, short) },
	{ &sshort_ctype,       T_SINT(-1, short) },
	{ &ushort_ctype,       T_UINT(-1, short) },
	{ &int_ctype,          T__INT( 0, int) },
	{ &sint_ctype,         T_SINT( 0, int) },
	{ &uint_ctype,         T_UINT( 0, int) },
	{ &long_ctype,         T__INT( 1, long) },
	{ &slong_ctype,        T_SINT( 1, long) },
	{ &ulong_ctype,        T_UINT( 1, long) },
	{ &llong_ctype,        T__INT( 2, longlong) },
	{ &sllong_ctype,       T_SINT( 2, longlong) },
	{ &ullong_ctype,       T_UINT( 2, longlong) },
	{ &int128_ctype,       T_INT128(MOD_SIGNED) },
	{ &sint128_ctype,      T_INT128(MOD_ESIGNED) },
	{ &uint128_ctype,      T_INT128(MOD_UNSIGNED) },

	{ &float_ctype,        T_FLOAT(-1, float) },
	{ &double_ctype,       T_FLOAT( 0, double) },
	{ &ldouble_ctype,      T_FLOAT( 1, longdouble) },

	{ &float32_ctype,      T_FLOAT(-1, type32) },
	{ &float32x_ctype,     T_FLOAT(-1, double) },
	{ &float64_ctype,      T_FLOAT( 0, type64) },
	{ &float64x_ctype,     T_FLOAT( 1, longdouble) },
	{ &float128_ctype,     T_FLOAT_(2, type128, &float128_alignment) },

	{ &string_ctype,       T_PTR(&char_ctype) },
	{ &ptr_ctype,          T_PTR(&void_ctype) },
	{ &null_ctype,         T_PTR(&void_ctype) },
	{ &label_ctype,        T_PTR(&void_ctype) },
	{ &lazy_ptr_ctype,     T_PTR(&void_ctype) },
	{ &schar_ptr_ctype,    T_PTR(&schar_ctype) },
	{ &short_ptr_ctype,    T_PTR(&short_ctype) },
	{ &int_ptr_ctype,      T_PTR(&int_ctype) },
	{ &uint_ptr_ctype,     T_PTR(&uint_ctype) },
	{ &long_ptr_ctype,     T_PTR(&long_ctype) },
	{ &ulong_ptr_ctype,    T_PTR(&ulong_ctype) },
	{ &llong_ptr_ctype,    T_PTR(&llong_ctype) },
	{ &ullong_ptr_ctype,   T_PTR(&ullong_ctype) },
	{ &size_t_ptr_ctype,   T_PTR(&void_ctype) },	// will be adjusted
	{ &intmax_ptr_ctype,   T_PTR(&void_ctype) },	// will be adjusted
	{ &ptrdiff_ptr_ctype,  T_PTR(&void_ctype) },	// will be adjusted
	{ &const_ptr_ctype,    T_PTR(&const_void_ctype) },
	{ &const_string_ctype, T_PTR(&const_char_ctype) },
	{ &const_wstring_ctype,T_PTR(&const_wchar_ctype) },

	{ &const_void_ctype,   T_CONST(&void_ctype, NULL, NULL) },
	{ &const_char_ctype,   T_CONST(&char_ctype, &bits_in_char, &max_int_alignment)},
	{ &const_wchar_ctype,  T_CONST(&int_ctype, NULL, NULL) },
	{ &volatile_void_ctype,T_NODE(MOD_VOLATILE, &void_ctype, NULL, NULL) },
	{ &volatile_ptr_ctype, T_PTR(&volatile_void_ctype) },
	{ &const_volatile_void_ctype, T_NODE(MOD_CONST | MOD_VOLATILE, &void_ctype, NULL, NULL) },
	{ &const_volatile_ptr_ctype, T_PTR(&const_volatile_void_ctype) },
	{ &volatile_bool_ctype,T_NODE(MOD_VOLATILE, &bool_ctype, NULL, NULL) },
	{ &volatile_bool_ptr_ctype, T_PTR(&volatile_bool_ctype) },
	{ NULL, }
};

void init_ctype(void)
{
	const struct ctype_declare *ctype;

	for (ctype = ctype_declaration ; ctype->ptr; ctype++) {
		struct symbol *sym = ctype->ptr;
		unsigned long bit_size = ctype->bit_size ? *ctype->bit_size : -1;
		unsigned long maxalign = ctype->maxalign ? *ctype->maxalign : 0;
		unsigned long alignment = bits_to_bytes(bit_size);

		if (alignment > maxalign)
			alignment = maxalign;
		sym->type = ctype->type;
		sym->rank = ctype->rank;
		sym->bit_size = bit_size;
		sym->ctype.alignment = alignment;
		sym->ctype.base_type = ctype->base_type;
		sym->ctype.modifiers = ctype->modifiers;

		if (sym->type == SYM_NODE) {
			struct symbol *base = sym->ctype.base_type;
			sym->rank = base->rank;
			if (!ctype->bit_size)
				sym->bit_size = base->bit_size;
			if (!ctype->maxalign)
				sym->ctype.alignment = base->ctype.alignment;
		}
	}

	// and now some adjustments
	if (funsigned_char) {
		char_ctype.ctype.modifiers |= MOD_UNSIGNED;
		char_ctype.ctype.modifiers &= ~MOD_SIGNED;
	}

	if (!ptrdiff_ctype)
		ptrdiff_ctype = ssize_t_ctype;
	if (!intptr_ctype)
		intptr_ctype = ssize_t_ctype;
	if (!uintptr_ctype)
		uintptr_ctype = size_t_ctype;

	size_t_ptr_ctype.ctype.base_type = size_t_ctype;
	intmax_ptr_ctype.ctype.base_type = intmax_ctype;
	ptrdiff_ptr_ctype.ctype.base_type = ptrdiff_ctype;

	const_wchar_ctype.ctype.base_type = wchar_ctype;
	const_wchar_ctype.rank = wchar_ctype->rank;
	const_wchar_ctype.ctype.alignment = wchar_ctype->ctype.alignment;
	const_wchar_ctype.bit_size = wchar_ctype->bit_size;
}

struct symbol *get_bitint_type(int width, int is_signed)
{
	static struct symbol *bitint_types[2][129];
	struct position pos = { .stream = 0 };
	struct symbol *sym;
	int u = !is_signed;

	if (width < 1 || width > 128)
		return &bad_ctype;

	sym = bitint_types[u][width];
	if (sym)
		return sym;

	sym = alloc_symbol(pos, SYM_BASETYPE);
	sym->ctype.base_type = &int_type;
	sym->ctype.modifiers = (is_signed ? MOD_SIGNED : MOD_UNSIGNED) |
			       MOD_BITINT;
	sym->bitint_width = width;

	if (width <= 8) {
		sym->bit_size = 8;
		sym->ctype.alignment = 1;
		sym->rank = -2;
	} else if (width <= 16) {
		sym->bit_size = 16;
		sym->ctype.alignment = 2;
		sym->rank = -1;
	} else if (width <= 32) {
		sym->bit_size = 32;
		sym->ctype.alignment = 4;
		sym->rank = 0;
	} else if (width <= 64) {
		sym->bit_size = 64;
		sym->ctype.alignment = bitint64_alignment;
		sym->rank = 2;
	} else {
		/* a whole number of limbs */
		sym->bit_size = (width + bitint_limb_bits - 1) /
				bitint_limb_bits * bitint_limb_bits;
		sym->ctype.alignment = bitint128_alignment;
		sym->rank = 3;
	}

	bitint_types[u][width] = sym;
	return sym;
}

void sym_visit_init(struct sym_visit_set *set)
{
	memset(set->inline_buf, 0, sizeof(set->inline_buf));
	set->slots = set->inline_buf;
	set->cap = ARRAY_SIZE(set->inline_buf);
	set->count = 0;
}

void sym_visit_free(struct sym_visit_set *set)
{
	if (set->slots != set->inline_buf)
		free(set->slots);
}

static unsigned int sym_visit_hash(const struct symbol *sym)
{
	unsigned long long h = (uintptr_t)sym;

	h = (h ^ (h >> 16)) * 0x9e3779b97f4a7c15ULL;
	return (unsigned int)(h >> 32) ^ (unsigned int)h;
}

bool sym_visit_insert(struct sym_visit_set *set, struct symbol *sym)
{
	unsigned int mask, idx;

	if (!sym)
		return false;
	if (set->count * 2 >= set->cap) {
		unsigned int new_cap = set->cap * 2;
		struct symbol **new_slots = xcalloc(new_cap, sizeof(*new_slots));
		unsigned int i, new_mask = new_cap - 1;

		for (i = 0; i < set->cap; i++) {
			struct symbol *s = set->slots[i];

			if (!s)
				continue;
			idx = sym_visit_hash(s) & new_mask;
			while (new_slots[idx])
				idx = (idx + 1) & new_mask;
			new_slots[idx] = s;
		}
		if (set->slots != set->inline_buf)
			free(set->slots);
		set->slots = new_slots;
		set->cap = new_cap;
	}
	mask = set->cap - 1;
	idx = sym_visit_hash(sym) & mask;
	while (set->slots[idx]) {
		if (set->slots[idx] == sym)
			return false;
		idx = (idx + 1) & mask;
	}
	set->slots[idx] = sym;
	set->count++;
	return true;
}
