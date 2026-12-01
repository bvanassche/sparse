// SPDX-License-Identifier: MIT
/*
 * Thread-safety attribute parsing, scoped/late expression resolution,
 * semantic validation, and redeclaration conflict checking.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "allocate.h"
#include "evaluate.h"
#include "expression.h"
#include "lib.h"
#include "options.h"
#include "parse.h"
#include "scope.h"
#include "symbol.h"
#include "token.h"
#include "thread-safety.h"
#include "thread-safety-internal.h"

DECLARE_ALLOCATOR(ts_capability);
ALLOCATOR(ts_capability, "ts_capabilities");
DECLARE_ALLOCATOR(ts_attr);
ALLOCATOR(ts_attr, "ts_attrs");

/* ========================================================================
 * Diagnostics helpers
 *
 * Isolated thread-safety attribute errors still set die_if_error = 1 and
 * emit "error: ...", but restore has_error so subsequent attribute warnings
 * in the same translation unit are not suppressed by sparse's has_error gate.
 * ======================================================================== */

struct position ts_attr_pos;

static bool ts_tu_had_error = false;
static unsigned int ts_eval_attr_depth = 0;

bool ts_has_tu_error(void)
{
	return ts_tu_had_error;
}

bool ts_in_attr_eval(void)
{
	return ts_eval_attr_depth > 0;
}

static void ts_attr_error(struct position pos, const char *fmt, ...) FORMAT_ATTR(2);
static void ts_attr_error(struct position pos, const char *fmt, ...)
{
	int saved_has_error = has_error;
	char buf[1024];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);

	ts_tu_had_error = true;
	sparse_error(pos, "%s", buf);
	has_error = saved_has_error;
}

static void ts_attr_warn(struct position pos, const char *fmt, ...) FORMAT_ATTR(2);
static void ts_attr_warn(struct position pos, const char *fmt, ...)
{
	enum diag_action act = diag_resolve(pos, DIAG_TS_ATTRIBUTES, Wthread_safety_attributes);
	char buf[1024];
	va_list ap;

	if (act == DIAG_IGNORED)
		return;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);

	diag_emit(pos, act, "%s", buf);
}

const char *ts_clean_spelling(const char *s)
{
	static char buf[4][64];
	static unsigned int idx;
	size_t len;

	if (!s)
		return "";
	len = strlen(s);
	if (len >= 4 && s[0] == '_' && s[1] == '_' &&
	    s[len - 1] == '_' && s[len - 2] == '_') {
		char *dst = buf[idx++ & 3];
		size_t n = len - 4;
		if (n >= sizeof(buf[0]))
			n = sizeof(buf[0]) - 1;
		memcpy(dst, s + 2, n);
		dst[n] = '\0';
		return dst;
	}
	return s;
}

int ts_cmp_pos(struct position a, struct position b)
{
	if (a.stream != b.stream)
		return a.stream < b.stream ? -1 : 1;
	if (a.line != b.line)
		return a.line < b.line ? -1 : 1;
	if (a.pos != b.pos)
		return a.pos < b.pos ? -1 : 1;
	return 0;
}

/* ========================================================================
 * Translation-unit state (inline functions & deferred late-parse queues)
 * ======================================================================== */

struct symbol_list *ts_inline_fn_list = NULL;

struct ts_struct_frame {
	struct symbol *record;
	bool had_lead_cap;
	struct ts_struct_frame *parent;
};

struct ts_deferred_member {
	struct symbol *field;
	struct ts_raw_attr *raw;
	struct symbol **enclosing;
	unsigned int nr_enclosing;
	bool has_direct_params;
	struct ts_deferred_member *next;
};

struct ts_deferred_param {
	struct symbol *param;
	struct ts_raw_attr *raw;
	bool has_direct_params;
	struct ts_deferred_param *next;
};

struct ts_param_frame {
	struct symbol *fn;
	bool force_defer;
	struct ts_deferred_param *deferred;
	struct ts_deferred_param **deferred_tail;
	struct ts_param_frame *parent;
};

struct ts_cap_undo {
	struct symbol *record;
	struct ts_capability *old_cap;
	bool restore_def;
	struct position old_pos;
	struct position old_endpos;
	unsigned int old_defined:1;
	unsigned int old_examined:1;
	unsigned int old_evaluated:1;
	unsigned int old_packed:1;
	unsigned int old_has_aligned:1;
	unsigned int old_has_flex_array:1;
	unsigned int old_designated_init:1;
	unsigned int old_transparent_union:1;
	unsigned int old_fixed_type:1;
	unsigned int old_has_mode:1;
	int old_rank;
	int old_bit_size;
	unsigned int old_explicit_alignment;
	unsigned long old_alignment;
	unsigned long old_modifiers;
	struct ident *old_as;
	struct context_list *old_contexts;
	struct symbol *old_base_type;
	struct symbol_list *old_symbol_list;
	struct symbol *old_ts_parent;
	struct ts_cap_undo *next;
};

struct ts_attr_undo {
	struct symbol *sym;
	struct ts_attr **tail_next;
	struct ts_attr_undo *next;
};

struct ts_type_node_undo {
	struct symbol *sym;
	enum type old_type;
	unsigned int old_examined:1;
	unsigned int old_evaluated:1;
	int old_rank;
	int old_bit_size;
	unsigned long old_alignment;
	unsigned long old_modifiers;
	struct ident *old_as;
	struct context_list *old_contexts;
	struct ts_capability *old_ts_cap;
	struct symbol *old_base_type;
	struct expression *old_array_size;
	struct expression *old_initializer;
	struct ts_type_node_undo *next;
};

#define TS_INLINE_SCOPE_FRAMES 32
static struct ts_struct_frame struct_inline_frames[TS_INLINE_SCOPE_FRAMES];
static unsigned int struct_depth = 0;
static struct ts_param_frame param_inline_frames[TS_INLINE_SCOPE_FRAMES];
static unsigned int param_depth = 0;

static struct ts_struct_frame *struct_stack = NULL;
static struct ts_deferred_member *deferred_members = NULL;
static struct ts_deferred_member **deferred_members_tail = &deferred_members;
static struct ts_param_frame *param_stack = NULL;
static struct ts_cap_undo *cap_undo_list = NULL;
static struct ts_attr_undo *attr_undo_list = NULL;
static struct ts_type_node_undo *type_node_undo_list = NULL;

static void snapshot_record_def(struct ts_cap_undo *u, struct symbol *record)
{
	u->restore_def = true;
	u->old_pos = record->pos;
	u->old_endpos = record->endpos;
	u->old_defined = record->defined;
	u->old_examined = record->examined;
	u->old_evaluated = record->evaluated;
	u->old_packed = record->packed;
	u->old_has_aligned = record->has_aligned;
	u->old_has_flex_array = record->has_flex_array;
	u->old_designated_init = record->designated_init;
	u->old_transparent_union = record->transparent_union;
	u->old_fixed_type = record->fixed_type;
	u->old_has_mode = record->has_mode;
	u->old_rank = record->rank;
	u->old_bit_size = record->bit_size;
	u->old_explicit_alignment = record->explicit_alignment;
	u->old_alignment = record->ctype.alignment;
	u->old_modifiers = record->ctype.modifiers;
	u->old_as = record->ctype.as;
	u->old_contexts = record->ctype.contexts;
	u->old_base_type = record->ctype.base_type;
	u->old_symbol_list = record->symbol_list;
	u->old_ts_parent = record->ts_parent;
}

void ts_save_gen0_record_state(struct symbol *record)
{
	if (!record || stream_tu_gen(record->pos.stream) != 0 ||
	    input_stream_tu_gen == 0)
		return;
	for (struct ts_cap_undo *u = cap_undo_list; u; u = u->next) {
		if (u->record == record) {
			if (!u->restore_def)
				snapshot_record_def(u, record);
			return;
		}
	}
	struct ts_cap_undo *u = ts_xcalloc(1, sizeof(*u));
	u->record = record;
	u->old_cap = record->ctype.ts_cap;
	snapshot_record_def(u, record);
	u->next = cap_undo_list;
	cap_undo_list = u;
}

/*
 * Parameters of functions from an -include header are rolled back between
 * translation units like any other gen-0 type node, so the "arguments
 * already examined" state of the function has to be rolled back with them.
 */
struct ts_fn_args_undo {
	struct symbol *fn;
	unsigned int old_has_pass_obj_size:1;
	struct ts_fn_args_undo *next;
};

static struct ts_fn_args_undo *fn_args_undo_list = NULL;

void ts_save_gen0_fn_args(struct symbol *fn)
{
	struct ts_fn_args_undo *fu;

	if (!fn || input_stream_tu_gen == 0 ||
	    stream_tu_gen(fn->pos.stream) != 0)
		return;
	fu = ts_xcalloc(1, sizeof(*fu));
	fu->fn = fn;
	fu->old_has_pass_obj_size = fn->has_pass_obj_size;
	fu->next = fn_args_undo_list;
	fn_args_undo_list = fu;
}

void ts_save_gen0_type_node(struct symbol *sym)
{
	struct symbol *walk;
	bool refs_gen0_record = false;

	if (!sym ||
	    stream_tu_gen(sym->pos.stream) != 0 || input_stream_tu_gen == 0)
		return;
	if (sym->type != SYM_NODE && sym->type != SYM_ARRAY &&
	    sym->type != SYM_TYPEOF && sym->type != SYM_TYPEOF_UNQUAL)
		return;
	if (sym->type == SYM_TYPEOF || sym->type == SYM_TYPEOF_UNQUAL) {
		refs_gen0_record = true;
	} else {
		for (walk = sym->ctype.base_type; walk; walk = walk->ctype.base_type) {
			if (walk->type == SYM_TYPEOF || walk->type == SYM_TYPEOF_UNQUAL) {
				refs_gen0_record = true;
				break;
			}
			if (walk->type == SYM_STRUCT || walk->type == SYM_UNION ||
			    walk->type == SYM_ENUM) {
				/*
				 * A record that this TU leaves incomplete must
				 * not pin the node's size for the next TU.
				 */
				if (!walk->examined || walk->bit_size < 0)
					refs_gen0_record = true;
				for (struct ts_cap_undo *cu = cap_undo_list; cu; cu = cu->next) {
					if (cu->record == walk && cu->restore_def) {
						refs_gen0_record = true;
						break;
					}
				}
				break;
			}
			for (struct ts_type_node_undo *tu = type_node_undo_list; tu; tu = tu->next) {
				if (tu->sym == walk) {
					refs_gen0_record = true;
					break;
				}
			}
			if (refs_gen0_record)
				break;
			if (walk->type != SYM_NODE && walk->type != SYM_ARRAY)
				break;
		}
	}
	if (!refs_gen0_record)
		return;
	for (struct ts_type_node_undo *tu = type_node_undo_list; tu; tu = tu->next) {
		if (tu->sym == sym)
			return;
	}
	struct ts_type_node_undo *tu = ts_xcalloc(1, sizeof(*tu));
	tu->sym = sym;
	tu->old_type = sym->type;
	tu->old_examined = sym->examined;
	tu->old_evaluated = sym->evaluated;
	tu->old_rank = sym->rank;
	tu->old_bit_size = sym->bit_size;
	tu->old_alignment = sym->ctype.alignment;
	tu->old_modifiers = sym->ctype.modifiers;
	tu->old_as = sym->ctype.as;
	tu->old_contexts = sym->ctype.contexts;
	tu->old_ts_cap = sym->ctype.ts_cap;
	tu->old_base_type = sym->ctype.base_type;
	tu->old_array_size = sym->array_size;
	tu->old_initializer = sym->initializer;
	tu->next = type_node_undo_list;
	type_node_undo_list = tu;
}

static void record_gen0_attr_undo(struct symbol *sym)
{
	if (!sym || stream_tu_gen(sym->pos.stream) != 0 || input_stream_tu_gen == 0)
		return;
	for (struct ts_attr_undo *u = attr_undo_list; u; u = u->next) {
		if (u->sym == sym)
			return;
	}
	struct ts_attr **tail = &sym->ts_attrs;
	while (*tail)
		tail = &(*tail)->next;
	struct ts_attr_undo *u = ts_xmalloc(sizeof(*u));
	u->sym = sym;
	u->tail_next = tail;
	u->next = attr_undo_list;
	attr_undo_list = u;
}

static void set_decl_ts_cap(struct symbol *decl, bool is_record, struct ts_capability *cap)
{
	if (is_record && decl &&
	    stream_tu_gen(decl->pos.stream) == 0 && input_stream_tu_gen != 0) {
		bool found = false;
		for (struct ts_cap_undo *u = cap_undo_list; u; u = u->next) {
			if (u->record == decl) {
				found = true;
				break;
			}
		}
		if (!found) {
			struct ts_cap_undo *u = ts_xcalloc(1, sizeof(*u));
			u->record = decl;
			u->old_cap = decl->ctype.ts_cap;
			u->next = cap_undo_list;
			cap_undo_list = u;
		}
	}
	decl->ctype.ts_cap = cap;
}

static inline bool is_inline_struct_frame(struct ts_struct_frame *f)
{
	return f >= struct_inline_frames &&
	       f < struct_inline_frames + TS_INLINE_SCOPE_FRAMES;
}

static inline bool is_inline_param_frame(struct ts_param_frame *pf)
{
	return pf >= param_inline_frames &&
	       pf < param_inline_frames + TS_INLINE_SCOPE_FRAMES;
}

void ts_register_inline_fn(struct symbol *fn)
{
	if (fn)
		add_symbol(&ts_inline_fn_list, fn);
}

void ts_clear_tu_state(void)
{
	free_ptr_list(&ts_inline_fn_list);
	ts_inline_fn_list = NULL;
	while (struct_stack) {
		struct ts_struct_frame *f = struct_stack;
		struct_stack = f->parent;
		if (!is_inline_struct_frame(f))
			free(f);
	}
	struct_depth = 0;
	while (deferred_members) {
		struct ts_deferred_member *m = deferred_members;
		deferred_members = m->next;
		ts_free_raw_attrs(m->raw);
		free(m->enclosing);
		free(m);
	}
	deferred_members_tail = &deferred_members;
	while (param_stack) {
		struct ts_param_frame *pf = param_stack;
		param_stack = pf->parent;
		while (pf->deferred) {
			struct ts_deferred_param *dp = pf->deferred;
			pf->deferred = dp->next;
			ts_free_raw_attrs(dp->raw);
			free(dp);
		}
		if (!is_inline_param_frame(pf))
			free(pf);
	}
	param_depth = 0;
	while (cap_undo_list) {
		struct ts_cap_undo *u = cap_undo_list;
		cap_undo_list = u->next;
		u->record->ctype.ts_cap = u->old_cap;
		if (u->restore_def) {
			u->record->pos = u->old_pos;
			u->record->endpos = u->old_endpos;
			u->record->defined = u->old_defined;
			u->record->examined = u->old_examined;
			u->record->evaluated = u->old_evaluated;
			u->record->packed = u->old_packed;
			u->record->has_aligned = u->old_has_aligned;
			u->record->has_flex_array = u->old_has_flex_array;
			u->record->designated_init = u->old_designated_init;
			u->record->transparent_union = u->old_transparent_union;
			u->record->fixed_type = u->old_fixed_type;
			u->record->has_mode = u->old_has_mode;
			u->record->rank = u->old_rank;
			u->record->bit_size = u->old_bit_size;
			u->record->explicit_alignment = u->old_explicit_alignment;
			u->record->ctype.alignment = u->old_alignment;
			u->record->ctype.modifiers = u->old_modifiers;
			u->record->ctype.as = u->old_as;
			u->record->ctype.contexts = u->old_contexts;
			u->record->ctype.base_type = u->old_base_type;
			u->record->symbol_list = u->old_symbol_list;
			u->record->ts_parent = u->old_ts_parent;
		}
		free(u);
	}
	while (attr_undo_list) {
		struct ts_attr_undo *u = attr_undo_list;
		attr_undo_list = u->next;
		*u->tail_next = NULL;
		free(u);
	}
	while (type_node_undo_list) {
		struct ts_type_node_undo *tu = type_node_undo_list;
		type_node_undo_list = tu->next;
		tu->sym->type = tu->old_type;
		tu->sym->examined = tu->old_examined;
		tu->sym->evaluated = tu->old_evaluated;
		tu->sym->rank = tu->old_rank;
		tu->sym->bit_size = tu->old_bit_size;
		tu->sym->ctype.alignment = tu->old_alignment;
		tu->sym->ctype.modifiers = tu->old_modifiers;
		tu->sym->ctype.as = tu->old_as;
		tu->sym->ctype.contexts = tu->old_contexts;
		tu->sym->ctype.ts_cap = tu->old_ts_cap;
		tu->sym->ctype.base_type = tu->old_base_type;
		tu->sym->array_size = tu->old_array_size;
		tu->sym->initializer = tu->old_initializer;
		free(tu);
	}
	/* After the type nodes: those restore the arguments' evaluated bit. */
	while (fn_args_undo_list) {
		struct ts_fn_args_undo *fu = fn_args_undo_list;
		struct symbol *arg;

		fn_args_undo_list = fu->next;
		fu->fn->fn_args_examined = 0;
		/* examine_fn_arguments() relies on evaluate_symbol() */
		FOR_EACH_PTR(fu->fn->arguments, arg) {
			arg->evaluated = 0;
		} END_FOR_EACH_PTR(arg);
		fu->fn->has_pass_obj_size = fu->old_has_pass_obj_size;
		free(fu);
	}
	ts_attr_pos = (struct position){ 0 };
	ts_tu_had_error = false;
	ts_eval_attr_depth = 0;
	ts_prov_clear();
	ts_clear_analysis_caches();
	ts_clear_value_caches();
}

/* ========================================================================
 * Raw attribute token capture during parsing
 * ======================================================================== */

static struct token *clone_token_range(struct token *start, struct token *end)
{
	struct token *head = NULL;
	struct token **tail = &head;
	struct token *t = start;

	while (t && t != end && !eof_token(t)) {
		struct token *copy = __alloc_token(0);
		*copy = *t;
		copy->next = NULL;
		*tail = copy;
		tail = &copy->next;
		t = t->next;
	}
	*tail = &eof_token_entry;
	return head;
}

struct token *ts_parse_attribute(struct token *token, struct symbol *attr, struct decl_state *ctx)
{
	struct ts_raw_attr *raw = ts_xcalloc(1, sizeof(*raw));
	struct ts_raw_attr **tail;

	raw->kind = (enum ts_attr_kind)attr->op->class;
	raw->spelling = attr->ident ? attr->ident->name : "";
	raw->pos = ts_attr_pos.line ? ts_attr_pos : token->pos;

	if (match_op(token, '(')) {
		struct token *start = token->next;
		struct token *cur = start;
		int depth = 1;

		raw->has_parens = true;
		while (depth > 0 && !eof_token(cur)) {
			if (match_op(cur, '('))
				depth++;
			else if (match_op(cur, ')')) {
				depth--;
				if (depth == 0)
					break;
			}
			cur = cur->next;
		}
		raw->arg_tokens = clone_token_range(start, cur);
		if (match_op(cur, ')'))
			token = cur->next;
		else
			token = cur;
	} else {
		raw->has_parens = false;
		raw->arg_tokens = &eof_token_entry;
	}

	tail = &ctx->ts_raw_attrs;
	while (*tail)
		tail = &(*tail)->next;
	*tail = raw;
	return token;
}

struct ts_raw_attr *ts_clone_raw_attrs(struct ts_raw_attr *list)
{
	struct ts_raw_attr *head = NULL;
	struct ts_raw_attr **tail = &head;

	for (; list; list = list->next) {
		struct ts_raw_attr *c = ts_xmalloc(sizeof(*c));
		*c = *list;
		c->next = NULL;
		*tail = c;
		tail = &c->next;
	}
	return head;
}

void ts_free_raw_attrs(struct ts_raw_attr *list)
{
	while (list) {
		struct ts_raw_attr *next = list->next;
		free(list);
		list = next;
	}
}

void ts_append_raw_attrs(struct ts_raw_attr **dst, struct ts_raw_attr *src)
{
	while (*dst)
		dst = &(*dst)->next;
	*dst = src;
}

/* ========================================================================
 * Temporary lexical scoping without mutating sparse's permanent scopes
 * ======================================================================== */

struct ts_temp_bind {
	struct symbol *sym;
	struct symbol *saved_next_id;
	struct scope *saved_scope;
	enum namespace saved_ns;
};

struct ts_bind_stack {
	struct ts_temp_bind *items;
	unsigned int nr;
	unsigned int cap;
};

static void bind_stack_push_sym(struct ts_bind_stack *bs, struct symbol *sym)
{
	if (!sym || !sym->ident)
		return;
	for (unsigned int i = 0; i < bs->nr; i++) {
		if (bs->items[i].sym == sym)
			return;
	}
	for (struct symbol *s = sym->ident->symbols; s; s = s->next_id) {
		if (s == sym)
			return;
	}
	if (bs->nr == bs->cap) {
		bs->cap = bs->cap ? bs->cap * 2 : 16;
		bs->items = ts_xrealloc(bs->items, bs->cap * sizeof(*bs->items));
	}
	struct ts_temp_bind *b = &bs->items[bs->nr++];
	b->sym = sym;
	b->saved_next_id = sym->next_id;
	b->saved_scope = sym->scope;
	b->saved_ns = sym->namespace;

	sym->namespace = NS_SYMBOL;
	if (!sym->scope)
		sym->scope = block_scope ? block_scope : file_scope;
	sym->next_id = sym->ident->symbols;
	sym->ident->symbols = sym;
}

struct ts_visited_vec {
	struct symbol **items;
	unsigned int nr;
	unsigned int cap;
	struct symbol *inline_buf[256];
};

static void bind_stack_push_record_fields_rec(struct ts_bind_stack *bs,
					      struct symbol *record,
					      struct ts_visited_vec *visited)
{
	struct symbol *field;

	if (!record || (record->type != SYM_STRUCT && record->type != SYM_UNION))
		return;
	for (unsigned int i = 0; i < visited->nr; i++) {
		if (visited->items[i] == record)
			return;
	}
	if (visited->nr == visited->cap) {
		unsigned int new_cap = visited->cap * 2;
		struct symbol **new_items;
		if (visited->items == visited->inline_buf) {
			new_items = ts_xmalloc(new_cap * sizeof(*new_items));
			memcpy(new_items, visited->inline_buf,
			       visited->nr * sizeof(*new_items));
		} else {
			new_items = ts_xrealloc(visited->items,
					    new_cap * sizeof(*new_items));
		}
		visited->items = new_items;
		visited->cap = new_cap;
	}
	visited->items[visited->nr++] = record;

	FOR_EACH_PTR(record->symbol_list, field) {
		if (!field)
			continue;
		if (field->ident) {
			bind_stack_push_sym(bs, field);
		} else {
			struct symbol *sub = cbase_type(field);
			if (sub && (sub->type == SYM_STRUCT || sub->type == SYM_UNION))
				bind_stack_push_record_fields_rec(bs, sub, visited);
		}
	} END_FOR_EACH_PTR(field);
}

static void bind_stack_push_record_fields(struct ts_bind_stack *bs, struct symbol *record)
{
	struct ts_visited_vec visited;
	visited.items = visited.inline_buf;
	visited.nr = 0;
	visited.cap = ARRAY_SIZE(visited.inline_buf);

	bind_stack_push_record_fields_rec(bs, record, &visited);
	if (visited.items != visited.inline_buf)
		free(visited.items);
}

static void bind_stack_push_params(struct ts_bind_stack *bs, struct symbol *fn)
{
	struct symbol *p;

	if (!fn || fn->type != SYM_FN)
		return;
	FOR_EACH_PTR(fn->arguments, p) {
		if (p && p->ident && p->ctype.base_type != &incomplete_ctype)
			bind_stack_push_sym(bs, p);
	} END_FOR_EACH_PTR(p);
}

static void bind_stack_pop_all(struct ts_bind_stack *bs)
{
	while (bs->nr > 0) {
		struct ts_temp_bind *b = &bs->items[--bs->nr];
		struct symbol *sym = b->sym;
		struct symbol **pp = &sym->ident->symbols;
		while (*pp && *pp != sym)
			pp = &(*pp)->next_id;
		if (*pp == sym)
			*pp = sym->next_id;
		sym->next_id = b->saved_next_id;
		sym->scope = b->saved_scope;
		sym->namespace = b->saved_ns;
	}
	free(bs->items);
	bs->items = NULL;
	bs->cap = 0;
}

/* ========================================================================
 * Type & capability queries
 * ======================================================================== */

static void reset_incomplete_examined_sym(struct symbol *sym, int depth);
static void reset_incomplete_examined(struct expression *expr);

/*
 * Attribute checking examines types earlier than the code that uses them
 * would. Symbols that are still incomplete at that point must not stay
 * marked examined with an unknown size: a later definition has to be able
 * to complete them. Expressions evaluated directly are reset by the
 * caller; the operands of the typeofs resolved along the way are collected
 * here, as an examined typeof no longer leads back to its operand.
 */
static unsigned int typeof_operand_scope;
static struct expression_list *typeof_operands;

void ts_note_typeof_operand(struct expression *operand)
{
	if (typeof_operand_scope && operand)
		add_expression(&typeof_operands, operand);
}

static void typeof_operand_scope_begin(void)
{
	typeof_operand_scope++;
}

static void typeof_operand_scope_end(void)
{
	struct expression *operand;

	if (--typeof_operand_scope)
		return;
	FOR_EACH_PTR(typeof_operands, operand) {
		reset_incomplete_examined(operand);
	} END_FOR_EACH_PTR(operand);
	free_ptr_list(&typeof_operands);
}

static void examine_typeof_sym(struct symbol *t)
{
	typeof_operand_scope_begin();
	examine_symbol_type(t);
	typeof_operand_scope_end();
	reset_incomplete_examined_sym(t, 0);
}

static struct symbol *resolve_base_type(struct symbol *t)
{
	int depth = 0;

	while (t && depth++ < 64) {
		if (t->type == SYM_TYPEOF || t->type == SYM_TYPEOF_UNQUAL) {
			examine_typeof_sym(t);
			continue;
		}
		if (t->type == SYM_NODE) {
			t = t->ctype.base_type;
			continue;
		}
		break;
	}
	return t;
}

static void resolve_typeof_in_type(struct symbol *t)
{
	int depth = 0;

	while (t && depth++ < 64) {
		if (t->type == SYM_TYPEOF || t->type == SYM_TYPEOF_UNQUAL) {
			examine_typeof_sym(t);
			continue;
		}
		if (t->type == SYM_NODE || t->type == SYM_PTR || t->type == SYM_ARRAY) {
			t = t->ctype.base_type;
			continue;
		}
		break;
	}
}

static struct ts_capability *alloc_ts_cap(const char *name, bool has_capability,
					  bool is_shared, bool is_reentrant,
					  bool is_scoped)
{
	struct ts_capability *cap = __alloc_ts_capability(0);
	const char *s = name ? name : "mutex";
	size_t len = strlen(s);
	struct string *str = __alloc_string(len + 1);

	str->length = len + 1;
	memcpy(str->data, s, len + 1);
	cap->name = str->data;
	cap->has_capability = has_capability;
	cap->is_shared = is_shared;
	cap->is_reentrant = is_reentrant;
	cap->is_scoped = is_scoped;
	return cap;
}

struct ts_capability *ts_get_type_capability(struct symbol *type)
{
	struct symbol *t = type;
	int depth = 0;

	while (t && depth++ < 64) {
		if (t->type == SYM_TYPEOF || t->type == SYM_TYPEOF_UNQUAL) {
			examine_symbol_type(t);
			continue;
		}
		if (t->type == SYM_NODE) {
			if (t->ctype.ts_cap && t->ctype.ts_cap->has_capability)
				return t->ctype.ts_cap;
			t = t->ctype.base_type;
			continue;
		}
		/*
		 * For SYM_PTR, SYM_ARRAY, and SYM_FN, ctype.ts_cap carries
		 * the capability of the pointee / element / return type, not
		 * of the pointer, array, or function type itself.
		 */
		if (t->type == SYM_PTR || t->type == SYM_ARRAY || t->type == SYM_FN)
			return NULL;
		return (t->ctype.ts_cap && t->ctype.ts_cap->has_capability)
			       ? t->ctype.ts_cap : NULL;
	}
	return NULL;
}

struct ts_capability *ts_get_pointee_capability(struct symbol *type)
{
	struct symbol *t = type;
	int depth = 0;

	while (t && depth++ < 64) {
		if (t->type == SYM_TYPEOF || t->type == SYM_TYPEOF_UNQUAL) {
			examine_symbol_type(t);
			continue;
		}
		if (t->type == SYM_NODE) {
			if (t->ctype.ts_cap && t->ctype.ts_cap->has_capability)
				return t->ctype.ts_cap;
			t = t->ctype.base_type;
			continue;
		}
		break;
	}
	if (!t)
		return NULL;
	if (t->type == SYM_FN)
		return NULL;
	if (t->type == SYM_PTR || t->type == SYM_ARRAY) {
		if (t->ctype.ts_cap && t->ctype.ts_cap->has_capability)
			return t->ctype.ts_cap;
		return ts_get_type_capability(t->ctype.base_type);
	}
	return (t->ctype.ts_cap && t->ctype.ts_cap->has_capability)
		       ? t->ctype.ts_cap : NULL;
}

static struct ts_capability *ts_get_expr_capability_rec(struct expression *expr, int depth)
{
	if (!expr || depth > 64)
		return NULL;
	while (expr && expr->type == EXPR_PREOP && expr->op == '(')
		expr = expr->unop;
	if (!expr)
		return NULL;
	if (expr->ctype) {
		struct ts_capability *cap = ts_get_pointee_capability(expr->ctype);
		if (cap)
			return cap;
	}
	if (expr->type == EXPR_CALL && expr->fn && expr->fn->ctype) {
		struct symbol *ft = resolve_base_type(expr->fn->ctype);
		if (ft && ft->type == SYM_PTR)
			ft = resolve_base_type(ft->ctype.base_type);
		if (ft && ft->type == SYM_FN && ft->ctype.ts_cap &&
		    ft->ctype.ts_cap->has_capability)
			return ft->ctype.ts_cap;
	}
	if (expr->type == EXPR_CAST || expr->type == EXPR_FORCE_CAST ||
	    expr->type == EXPR_IMPLIED_CAST) {
		if (expr->cast_type) {
			struct ts_capability *cap = ts_get_pointee_capability(expr->cast_type);
			if (cap)
				return cap;
		}
		if (expr->type == EXPR_IMPLIED_CAST)
			return ts_get_expr_capability_rec(expr->cast_expression, depth + 1);
	}
	if (expr->type == EXPR_CONDITIONAL || expr->type == EXPR_SELECT) {
		struct expression *t_arm = expr->cond_true ? expr->cond_true : expr->conditional;
		struct ts_capability *cap = ts_get_expr_capability_rec(t_arm, depth + 1);
		if (cap)
			return cap;
		return ts_get_expr_capability_rec(expr->cond_false, depth + 1);
	}
	return NULL;
}

struct ts_capability *ts_get_expr_capability(struct expression *expr)
{
	return ts_get_expr_capability_rec(expr, 0);
}

static bool is_incomplete_record_or_ptr_to_it(struct symbol *type)
{
	struct symbol *t = resolve_base_type(type);
	if (!t)
		return false;
	if (t->type == SYM_PTR)
		t = resolve_base_type(t->ctype.base_type);
	if (!t)
		return false;
	if (t->type == SYM_STRUCT || t->type == SYM_UNION)
		return !t->defined;
	return false;
}

bool ts_is_capability_type(struct symbol *type)
{
	if (!type || type == &bad_ctype)
		return false;
	if (ts_get_pointee_capability(type))
		return true;
	if (is_incomplete_record_or_ptr_to_it(type))
		return true;
	return false;
}

static bool is_capability_expr_rec(struct expression *expr, int depth)
{
	if (!expr || depth > 64)
		return false;
	if (expr->ctype && ts_is_capability_type(expr->ctype))
		return true;

	switch (expr->type) {
	case EXPR_IMPLIED_CAST:
		return is_capability_expr_rec(expr->cast_expression, depth + 1);
	case EXPR_PREOP:
		if (expr->op == '(' || expr->op == '!')
			return is_capability_expr_rec(expr->unop, depth + 1);
		break;
	case EXPR_LOGICAL:
		if (expr->op == SPECIAL_LOGICAL_AND || expr->op == SPECIAL_LOGICAL_OR)
			return is_capability_expr_rec(expr->left, depth + 1) &&
			       is_capability_expr_rec(expr->right, depth + 1);
		break;
	case EXPR_CONDITIONAL:
	case EXPR_SELECT: {
		struct expression *t_arm = expr->cond_true ? expr->cond_true : expr->conditional;
		return is_capability_expr_rec(t_arm, depth + 1) &&
		       is_capability_expr_rec(expr->cond_false, depth + 1);
	}
	default:
		break;
	}
	return ts_get_expr_capability(expr) != NULL;
}

/* ========================================================================
 * Function / function-pointer inspection helpers
 * ======================================================================== */

static struct symbol *get_callable_fn_type(struct symbol *decl)
{
	struct symbol *t;
	if (!decl)
		return NULL;
	t = resolve_base_type(decl);
	if (!t)
		return NULL;
	if (t->type == SYM_FN)
		return t;
	if (t->type == SYM_PTR) {
		struct symbol *pt = resolve_base_type(t->ctype.base_type);
		if (pt && pt->type == SYM_FN)
			return pt;
	}
	return NULL;
}

static bool is_pointer_var_type(struct symbol *decl)
{
	struct symbol *t = resolve_base_type(decl);
	return t && t->type == SYM_PTR;
}

static bool is_call_effect_attr_kind(enum ts_attr_kind kind)
{
	switch (kind) {
	case TS_ATTR_REQUIRES_CAPABILITY:
	case TS_ATTR_REQUIRES_SHARED_CAPABILITY:
	case TS_ATTR_ACQUIRE_CAPABILITY:
	case TS_ATTR_ACQUIRE_SHARED_CAPABILITY:
	case TS_ATTR_RELEASE_CAPABILITY:
	case TS_ATTR_RELEASE_SHARED_CAPABILITY:
	case TS_ATTR_RELEASE_GENERIC_CAPABILITY:
	case TS_ATTR_TRY_ACQUIRE_CAPABILITY:
	case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY:
	case TS_ATTR_TRY_ACQUIRE_CAPABILITY_RANGE:
	case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE:
	case TS_ATTR_ASSERT_CAPABILITY:
	case TS_ATTR_ASSERT_SHARED_CAPABILITY:
	case TS_ATTR_LOCKS_EXCLUDED:
	case TS_ATTR_LOCK_RETURNED:
	case TS_ATTR_NO_THREAD_SAFETY_ANALYSIS:
		return true;
	default:
		return false;
	}
}

bool ts_is_trylock_attr(const struct ts_attr *a)
{
	if (!a)
		return false;
	switch (a->kind) {
	case TS_ATTR_TRY_ACQUIRE_CAPABILITY:
	case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY:
	case TS_ATTR_TRY_ACQUIRE_CAPABILITY_RANGE:
	case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE:
		return true;
	default:
		return false;
	}
}

bool ts_is_try_return_type(struct symbol *type)
{
	struct ts_domain dom;
	struct symbol *bt;

	if (!type || type == &bad_ctype)
		return false;
	if (ts_domain_for_scalar(type, &dom))
		return true;
	bt = unwrap_node(type);
	if (bt && is_float_type(bt))
		return true;
	return false;
}

bool ts_trylock_attr_applies_to(const struct ts_attr *a, struct symbol *ret_type)
{
	if (!a)
		return false;
	if (a->kind == TS_ATTR_TRY_ACQUIRE_CAPABILITY_RANGE ||
	    a->kind == TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE)
		return ts_is_range_trylock_return_type(ret_type);
	return ts_is_trylock_attr(a) && ts_is_try_return_type(ret_type);
}

bool ts_get_trylock_success_set(const struct ts_attr *a, const struct ts_domain *dom,
				struct ts_range_set *out)
{
	if (!a || !dom || !out)
		return false;
	if (a->kind == TS_ATTR_TRY_ACQUIRE_CAPABILITY ||
	    a->kind == TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY) {
		*out = ts_rs_truth(dom, a->trylock_success);
		return true;
	}
	if (a->kind == TS_ATTR_TRY_ACQUIRE_CAPABILITY_RANGE ||
	    a->kind == TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE) {
		*out = ts_rs_closed(dom, a->range_lo, a->range_hi);
		return true;
	}
	return false;
}

static bool same_tu_sym(const struct symbol *a, const struct symbol *b)
{
	if (!a || !b)
		return false;
	return same_tu_pos(a->pos, b->pos);
}

static bool attr_sym_has_redecl_chain(const struct symbol *s)
{
	return s && s->namespace == NS_SYMBOL &&
	       !(s->ts_parent && (s->ts_parent->type == SYM_STRUCT ||
				  s->ts_parent->type == SYM_UNION));
}

struct symbol *ts_canonical_sym(struct symbol *sym)
{
	struct symbol *root = sym;
	struct symbol *canon = sym;

	while (sym && attr_sym_has_redecl_chain(sym) && sym->same_symbol) {
		sym = sym->same_symbol;
		if (same_tu_pos(root->pos, sym->pos))
			canon = sym;
	}
	return canon;
}

static struct symbol *decl_in_current_tu(struct symbol *decl)
{
	if (!decl || !attr_sym_has_redecl_chain(decl) ||
	    stream_in_current_tu(decl->pos.stream))
		return decl;
	for (struct symbol *s = decl->same_symbol; s;
	     s = attr_sym_has_redecl_chain(s) ? s->same_symbol : NULL) {
		if (stream_in_current_tu(s->pos.stream))
			return s;
	}
	return NULL;
}

struct ts_attr *ts_get_decl_attrs(struct symbol *decl)
{
	struct symbol *s;
	decl = decl_in_current_tu(decl);
	if (!decl)
		return NULL;
	if (decl->ts_attrs)
		return decl->ts_attrs;
	if (!attr_sym_has_redecl_chain(decl))
		return NULL;
	for (s = decl->same_symbol; s;
	     s = attr_sym_has_redecl_chain(s) ? s->same_symbol : NULL) {
		if (!same_tu_sym(decl, s))
			continue;
		if (s->ts_attrs)
			return s->ts_attrs;
	}
	return NULL;
}

bool ts_attr_list_has(struct ts_attr *list, enum ts_attr_kind kind)
{
	for (; list; list = list->next) {
		if (list->kind == kind)
			return true;
	}
	return false;
}

bool ts_has_trylock_attr(struct symbol *decl)
{
	for (struct ts_attr *a = ts_get_decl_attrs(decl); a; a = a->next) {
		if (ts_is_trylock_attr(a))
			return true;
	}
	return false;
}

bool ts_has_call_effects(struct symbol *decl)
{
	decl = decl_in_current_tu(decl);
	if (!decl)
		return false;
	for (struct ts_attr *a = ts_get_decl_attrs(decl); a; a = a->next) {
		switch (a->kind) {
		case TS_ATTR_ACQUIRE_CAPABILITY:
		case TS_ATTR_ACQUIRE_SHARED_CAPABILITY:
		case TS_ATTR_RELEASE_CAPABILITY:
		case TS_ATTR_RELEASE_SHARED_CAPABILITY:
		case TS_ATTR_RELEASE_GENERIC_CAPABILITY:
		case TS_ATTR_TRY_ACQUIRE_CAPABILITY:
		case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY:
		case TS_ATTR_TRY_ACQUIRE_CAPABILITY_RANGE:
		case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE:
		case TS_ATTR_ASSERT_CAPABILITY:
		case TS_ATTR_ASSERT_SHARED_CAPABILITY:
		case TS_ATTR_LOCKS_EXCLUDED:
		case TS_ATTR_REQUIRES_CAPABILITY:
		case TS_ATTR_REQUIRES_SHARED_CAPABILITY:
			return true;
		default:
			break;
		}
	}
	struct symbol *fn = get_callable_fn_type(decl);
	if (fn) {
		struct symbol *p;
		FOR_EACH_PTR(fn->arguments, p) {
			if (p && p->ts_attrs)
				return true;
		} END_FOR_EACH_PTR(p);
	}
	return false;
}

/* ========================================================================
 * Try-acquire attribute comparison & conflict checking
 * ======================================================================== */

static struct expression *strip_cap_wrapper(struct expression *e, bool strip_addr_deref)
{
	bool stripped_indirection = false;

	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if (e->type == EXPR_IMPLIED_CAST) {
			e = e->cast_expression;
			continue;
		}
		if (e->ts_is_array_decay && expr_ts_orig_base(e)) {
			e = expr_ts_orig_base(e);
			continue;
		}
		if (strip_addr_deref && !stripped_indirection) {
			if (e->ts_is_addrof && expr_ts_orig_base(e)) {
				e = expr_ts_orig_base(e);
				stripped_indirection = true;
				continue;
			}
			if (e->type == EXPR_PREOP && e->op == '*' &&
			    !e->ts_is_lval_deref && !e->ts_is_member_deref && !e->ts_is_subscript) {
				e = e->unop;
				stripped_indirection = true;
				continue;
			}
		}
		break;
	}
	return e;
}

static int get_param_index_in_decl(struct symbol *sym, struct symbol *owner1, struct symbol *owner2)
{
	struct symbol *owners[2] = { owner1, owner2 };
	for (int k = 0; k < 2; k++) {
		struct symbol *root = owners[k];
		for (struct symbol *o = root; o;
		     o = attr_sym_has_redecl_chain(o) ? o->same_symbol : NULL) {
			if (!same_tu_sym(root, o))
				continue;
			struct symbol *fn = get_callable_fn_type(o);
			if (!fn)
				continue;
			int idx = 0;
			struct symbol *p;
			FOR_EACH_PTR(fn->arguments, p) {
				if (p == sym)
					return idx;
				idx++;
			} END_FOR_EACH_PTR(p);
		}
	}
	return -1;
}

static struct symbol *canonical_decl(struct symbol *s)
{
	struct symbol *root = s;
	struct symbol *canon = s;
	if (!s)
		return NULL;
	while (attr_sym_has_redecl_chain(s) && s->same_symbol) {
		s = s->same_symbol;
		if (same_tu_sym(root, s))
			canon = s;
	}
	return canon;
}

static bool is_string_literal_expr(struct expression *expr, const char **str_out,
				   size_t *len_out, bool allow_parens);

static bool same_cast_type(struct symbol *t1, struct symbol *t2)
{
	if (!t1 || !t2)
		return t1 == t2;
	struct ctype c1 = { .base_type = t1 };
	struct ctype c2 = { .base_type = t2 };
	return !type_difference(&c1, &c2, 0, 0);
}

static bool same_cap_arg(struct expression *e1, struct expression *e2,
			 struct symbol *owner1, struct symbol *owner2,
			 bool top_level, int depth)
{
	const char *str1 = NULL, *str2 = NULL;
	size_t len1 = 0, len2 = 0;

	if (depth > 64)
		return false;

	e1 = strip_cap_wrapper(e1, top_level);
	e2 = strip_cap_wrapper(e2, top_level);
	if (!e1 || !e2)
		return e1 == e2;

	/* String literals (e.g. "*" universal lock or "") */
	bool is_s1 = is_string_literal_expr(e1, &str1, &len1, false);
	bool is_s2 = is_string_literal_expr(e2, &str2, &len2, false);
	if (is_s1 || is_s2)
		return is_s1 && is_s2 && len1 == len2 &&
		       (len1 == 0 || memcmp(str1, str2, len1) == 0);

	/* Non-top-level address-of (e.g. id_mu(&u->a) vs id_mu(&u->b)) */
	if (!top_level && (e1->ts_is_addrof || e2->ts_is_addrof)) {
		struct expression *b1, *b2;
		if (!e1->ts_is_addrof || !e2->ts_is_addrof)
			return false;
		b1 = expr_ts_orig_base(e1);
		b2 = expr_ts_orig_base(e2);
		if (!b1 || !b2)
			return false;
		return same_cap_arg(b1, b2, owner1, owner2, false, depth + 1);
	}

	/* Variable reference: EXPR_PREOP('*') with ts_is_lval_deref wrapping EXPR_SYMBOL */
	struct symbol *s1 = NULL, *s2 = NULL;
	if (e1->type == EXPR_PREOP && e1->op == '*' && e1->ts_is_lval_deref &&
	    e1->unop && e1->unop->type == EXPR_SYMBOL)
		s1 = e1->unop->symbol;
	else if (e1->type == EXPR_SYMBOL)
		s1 = e1->symbol;

	if (e2->type == EXPR_PREOP && e2->op == '*' && e2->ts_is_lval_deref &&
	    e2->unop && e2->unop->type == EXPR_SYMBOL)
		s2 = e2->unop->symbol;
	else if (e2->type == EXPR_SYMBOL)
		s2 = e2->symbol;

	if (s1 || s2) {
		if (s1 && s2) {
			int i1 = get_param_index_in_decl(s1, owner1, owner2);
			int i2 = get_param_index_in_decl(s2, owner1, owner2);
			if (i1 >= 0 || i2 >= 0)
				return i1 == i2;
			return canonical_decl(s1) == canonical_decl(s2);
		}
		if (top_level) {
			if (s1 && e2->type == EXPR_VALUE && e2->ts_is_param_idx &&
			    !e2->value_hi && e2->value >= 1) {
				int i1 = get_param_index_in_decl(s1, owner1, owner2);
				return i1 >= 0 && (unsigned long long)(i1 + 1) == e2->value;
			}
			if (s2 && e1->type == EXPR_VALUE && e1->ts_is_param_idx &&
			    !e1->value_hi && e1->value >= 1) {
				int i2 = get_param_index_in_decl(s2, owner1, owner2);
				return i2 >= 0 && (unsigned long long)(i2 + 1) == e1->value;
			}
		}
		return false;
	}

	/* Member access */
	if ((e1->ts_is_member_deref && (e1->type == EXPR_PREOP || e1->type == EXPR_SLICE)) ||
	    (e2->ts_is_member_deref && (e2->type == EXPR_PREOP || e2->type == EXPR_SLICE))) {
		if (!e1->ts_is_member_deref || !e2->ts_is_member_deref ||
		    (e1->type != EXPR_PREOP && e1->type != EXPR_SLICE) ||
		    (e2->type != EXPR_PREOP && e2->type != EXPR_SLICE))
			return false;
		struct symbol *m1 = expr_ts_member_sym(e1);
		struct symbol *m2 = expr_ts_member_sym(e2);
		struct expression *b1 = expr_ts_orig_base(e1);
		struct expression *b2 = expr_ts_orig_base(e2);
		bool arrow1 = e1->ts_is_arrow;
		bool arrow2 = e2->ts_is_arrow;

		if (!arrow1 && b1) {
			struct expression *u = strip_cap_wrapper(b1, false);
			if (u && u->type == EXPR_PREOP && u->op == '*' &&
			    !u->ts_is_lval_deref && !u->ts_is_member_deref &&
			    !u->ts_is_subscript && u->unop) {
				b1 = u->unop;
				arrow1 = true;
			}
		}
		if (!arrow2 && b2) {
			struct expression *u = strip_cap_wrapper(b2, false);
			if (u && u->type == EXPR_PREOP && u->op == '*' &&
			    !u->ts_is_lval_deref && !u->ts_is_member_deref &&
			    !u->ts_is_subscript && u->unop) {
				b2 = u->unop;
				arrow2 = true;
			}
		}
		return arrow1 == arrow2 &&
		       m1 && m1 == m2 && b1 && b2 &&
		       same_cap_arg(b1, b2, owner1, owner2, false, depth + 1);
	}

	/* Array subscript */
	if ((e1->ts_is_subscript && e1->type == EXPR_PREOP && e1->op == '*') ||
	    (e2->ts_is_subscript && e2->type == EXPR_PREOP && e2->op == '*')) {
		if (!e1->ts_is_subscript || !e2->ts_is_subscript ||
		    e1->type != EXPR_PREOP || e1->op != '*' ||
		    e2->type != EXPR_PREOP || e2->op != '*' ||
		    !e1->unop || !e2->unop ||
		    e1->unop->type != EXPR_BINOP || e2->unop->type != EXPR_BINOP)
			return false;
		struct expression *idx1 = expr_ts_orig_index(e1->unop)
						  ? expr_ts_orig_index(e1->unop)
						  : e1->unop->right;
		struct expression *idx2 = expr_ts_orig_index(e2->unop)
						  ? expr_ts_orig_index(e2->unop)
						  : e2->unop->right;
		return same_cap_arg(e1->unop->left, e2->unop->left,
				    owner1, owner2, false, depth + 1) &&
		       same_cap_arg(idx1, idx2, owner1, owner2, false, depth + 1);
	}

	/* Explicit casts */
	if ((e1->type == EXPR_CAST || e1->type == EXPR_FORCE_CAST) &&
	    (e2->type == EXPR_CAST || e2->type == EXPR_FORCE_CAST)) {
		if (e1->type != e2->type)
			return false;
		struct symbol *t1 = e1->cast_type ? e1->cast_type : e1->ctype;
		struct symbol *t2 = e2->cast_type ? e2->cast_type : e2->ctype;
		return same_cast_type(t1, t2) &&
		       same_cap_arg(e1->cast_expression, e2->cast_expression,
				    owner1, owner2, false, depth + 1);
	}

	/* Equivalent ICEs and integer literals (including parameter indices) */
	if (!e1->ts_is_param_idx && !e2->ts_is_param_idx) {
		struct ts_int iv1, iv2;
		if (ts_eval_ice(e1, &iv1, NULL) && ts_eval_ice(e2, &iv2, NULL))
			return ts_int_eq(iv1, iv2);
	}
	if (e1->type == EXPR_VALUE && e2->type == EXPR_VALUE)
		return e1->value == e2->value && e1->value_hi == e2->value_hi &&
		       e1->value_neg == e2->value_neg &&
		       e1->ts_is_param_idx == e2->ts_is_param_idx;

	/* Floating-point literals */
	if (e1->type == EXPR_FVALUE && e2->type == EXPR_FVALUE)
		return e1->fvalue == e2->fvalue;

	/* Unary / postfix ops */
	if ((e1->type == EXPR_PREOP || e1->type == EXPR_POSTOP) &&
	    e1->type == e2->type && e1->op == e2->op)
		return same_cap_arg(e1->unop, e2->unop, owner1, owner2,
				    e1->type == EXPR_PREOP && e1->op == '!',
				    depth + 1);

	/* sizeof / _Alignof */
	if ((e1->type == EXPR_SIZEOF || e1->type == EXPR_ALIGNOF) &&
	    e1->type == e2->type) {
		if (e1->cast_type || e2->cast_type)
			return same_cast_type(e1->cast_type, e2->cast_type);
		return same_cap_arg(e1->cast_expression, e2->cast_expression,
				    owner1, owner2, false, depth + 1);
	}

	/* Binary / comma / assignment ops */
	if (e1->type == e2->type && e1->op == e2->op &&
	    (e1->type == EXPR_BINOP || e1->type == EXPR_LOGICAL ||
	     e1->type == EXPR_COMPARE || e1->type == EXPR_COMMA ||
	     e1->type == EXPR_ASSIGNMENT))
		return same_cap_arg(e1->left, e2->left, owner1, owner2,
				    false, depth + 1) &&
		       same_cap_arg(e1->right, e2->right, owner1, owner2,
				    e1->type == EXPR_COMMA ? top_level : false,
				    depth + 1);

	/* Conditional / select */
	if (e1->type == e2->type &&
	    (e1->type == EXPR_CONDITIONAL || e1->type == EXPR_SELECT))
		return same_cap_arg(e1->conditional, e2->conditional,
				    owner1, owner2, false, depth + 1) &&
		       same_cap_arg(e1->cond_true, e2->cond_true,
				    owner1, owner2, top_level, depth + 1) &&
		       same_cap_arg(e1->cond_false, e2->cond_false,
				    owner1, owner2, top_level, depth + 1);

	/* Function calls (e.g. get_mu(w)) */
	if (e1->type == EXPR_CALL && e2->type == EXPR_CALL) {
		if (!same_cap_arg(e1->fn, e2->fn, owner1, owner2, false, depth + 1))
			return false;
		if (expression_list_size(e1->args) != expression_list_size(e2->args))
			return false;
		struct expression *a1, *a2;
		bool ok = true;
		PREPARE_PTR_LIST(e1->args, a1);
		PREPARE_PTR_LIST(e2->args, a2);
		while (a1 && a2) {
			if (!same_cap_arg(a1, a2, owner1, owner2, false, depth + 1)) {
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

	return false;
}

static bool is_range_kind(enum ts_attr_kind k)
{
	return k == TS_ATTR_TRY_ACQUIRE_CAPABILITY_RANGE ||
	       k == TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE;
}

static bool have_common_success_value(struct symbol *decl,
				      const struct ts_attr *a1,
				      const struct ts_attr *a2)
{
	struct symbol *fn = decl ? get_callable_fn_type(decl) : NULL;
	struct symbol *ret_type = fn ? fn->ctype.base_type : NULL;
	struct ts_domain dom;

	if (ret_type && ts_domain_for_type(ret_type, &dom)) {
		struct ts_range_set s1, s2;
		ts_rs_init(&s1);
		ts_rs_init(&s2);
		if (ts_get_trylock_success_set(a1, &dom, &s1) &&
		    ts_get_trylock_success_set(a2, &dom, &s2)) {
			bool overlap = ts_rs_intersects_set(&s1, &s2);
			ts_rs_free(&s1);
			ts_rs_free(&s2);
			return overlap;
		}
		ts_rs_free(&s1);
		ts_rs_free(&s2);
	}

	bool nz1 = !is_range_kind(a1->kind) && a1->trylock_success;
	bool nz2 = !is_range_kind(a2->kind) && a2->trylock_success;
	struct ts_int zero = ts_int_from_u64(0);

	if (nz1) {
		if (nz2)
			return true;
		if (!is_range_kind(a2->kind))
			return false;
		return !(ts_int_eq(a2->range_lo, zero) && ts_int_eq(a2->range_hi, zero));
	}
	if (nz2) {
		if (!is_range_kind(a1->kind))
			return false;
		return !(ts_int_eq(a1->range_lo, zero) && ts_int_eq(a1->range_hi, zero));
	}
	struct ts_int lo1 = is_range_kind(a1->kind) ? a1->range_lo : zero;
	struct ts_int hi1 = is_range_kind(a1->kind) ? a1->range_hi : zero;
	struct ts_int lo2 = is_range_kind(a2->kind) ? a2->range_lo : zero;
	struct ts_int hi2 = is_range_kind(a2->kind) ? a2->range_hi : zero;
	struct ts_int lo = ts_int_cmp(lo1, lo2) < 0 ? lo2 : lo1;
	struct ts_int hi = ts_int_cmp(hi1, hi2) < 0 ? hi1 : hi2;
	return ts_int_cmp(lo, hi) <= 0;
}

static bool try_acquire_args_overlap(const struct ts_attr *a1, const struct ts_attr *a2,
				     struct symbol *owner1, struct symbol *owner2)
{
	struct expression_list *l1 = a1->args;
	struct expression_list *l2 = a2->args;
	struct expression *c1, *c2;
	if (!l1 && !l2)
		return true;
	FOR_EACH_PTR(l1, c1) {
		FOR_EACH_PTR(l2, c2) {
			if (same_cap_arg(c1, c2, owner1, owner2, true, 0))
				return true;
		} END_FOR_EACH_PTR(c2);
	} END_FOR_EACH_PTR(c1);
	return false;
}

static bool attr_args_subset(const struct ts_attr *sub, const struct ts_attr *sup,
			     struct symbol *owner1, struct symbol *owner2)
{
	struct expression_list *l1 = sub->args;
	struct expression_list *l2 = sup->args;
	struct expression *c1, *c2;
	FOR_EACH_PTR(l1, c1) {
		bool found = false;
		FOR_EACH_PTR(l2, c2) {
			if (same_cap_arg(c1, c2, owner1, owner2, true, 0)) {
				found = true;
				break;
			}
		} END_FOR_EACH_PTR(c2);
		if (!found)
			return false;
	} END_FOR_EACH_PTR(c1);
	return true;
}

static bool attr_args_equal(struct symbol *owner1, struct symbol *owner2,
			    const struct ts_attr *a1, const struct ts_attr *a2)
{
	return attr_args_subset(a1, a2, owner1, owner2) &&
	       attr_args_subset(a2, a1, owner1, owner2);
}

static bool are_identical_try_acquire(struct symbol *new_decl, struct symbol *old_decl,
				      const struct ts_attr *a1, const struct ts_attr *a2)
{
	if (is_range_kind(a1->kind) != is_range_kind(a2->kind))
		return false;
	if (a1->is_shared != a2->is_shared)
		return false;
	if (is_range_kind(a1->kind)) {
		if (!ts_int_eq(a1->range_lo, a2->range_lo) ||
		    !ts_int_eq(a1->range_hi, a2->range_hi))
			return false;
	} else {
		if (a1->trylock_success != a2->trylock_success)
			return false;
	}
	return attr_args_equal(new_decl, old_decl, a1, a2);
}

static bool are_contradictory_try_acquire(struct symbol *decl,
					  const struct ts_attr *a1, const struct ts_attr *a2)
{
	if (a1->is_shared == a2->is_shared) {
		if (is_range_kind(a1->kind) || is_range_kind(a2->kind) ||
		    a1->trylock_success == a2->trylock_success)
			return false;
	} else if (!have_common_success_value(decl, a1, a2)) {
		return false;
	}
	return try_acquire_args_overlap(a1, a2, decl, decl);
}

static bool check_contradictory_same_decl(struct symbol *decl, struct ts_attr *existing_list,
					  const struct ts_attr *new_attr)
{
	for (struct ts_attr *a = existing_list; a; a = a->next) {
		if (a->is_inherited || !ts_is_trylock_attr(a))
			continue;
		if (are_contradictory_try_acquire(decl, a, new_attr)) {
			ts_attr_warn(new_attr->pos,
				     "'%s' attribute conflicts with previous attribute; ignoring the attribute",
				     ts_clean_spelling(new_attr->spelling));
			if (diag_is_enabled(new_attr->pos, DIAG_TS_ATTRIBUTES, Wthread_safety_attributes))
				info(a->pos, "note: previous attribute is here");
			return true;
		}
	}
	return false;
}

/* ========================================================================
 * Attribute argument parsing & semantic validation
 * ======================================================================== */

static bool __parse_attr_expr_args(struct ts_raw_attr *raw,
				   struct expression_list **args_out, int *count_out)
{
	struct expression_list *list = NULL;
	struct token *tok = raw->arg_tokens;
	int count = 0;

	*args_out = NULL;
	*count_out = 0;
	if (!raw->has_parens || !tok || eof_token(tok))
		return true;

	for (;;) {
		struct expression *expr = NULL;
		tok = assignment_expression(tok, &expr);
		if (!expr) {
			struct position err_pos = (eof_token(tok) || token_type(tok) == TOKEN_BAD)
							  ? raw->pos : tok->pos;
			ts_attr_error(err_pos,
				      "expected expression in '%s' attribute argument list",
				      ts_clean_spelling(raw->spelling));
			free_ptr_list(&list);
			return false;
		}
		add_expression(&list, expr);
		count++;
		if (!match_op(tok, ','))
			break;
		tok = tok->next;
	}
	if (!eof_token(tok)) {
		if (token_type(tok) != TOKEN_BAD) {
			ts_attr_error(tok->pos,
				      "expected ')' or ',' in '%s' attribute argument list, got '%s'",
				      ts_clean_spelling(raw->spelling), show_token(tok));
		}
		free_ptr_list(&list);
		return false;
	}
	*args_out = list;
	*count_out = count;
	return true;
}

static bool parse_attr_expr_args(struct ts_raw_attr *raw,
				 struct expression_list **args_out, int *count_out)
{
	/* raw->arg_tokens is a detached copy: keep the main stream's resume point. */
	struct token *saved = save_bad_token_next();
	bool ret = __parse_attr_expr_args(raw, args_out, count_out);

	restore_bad_token_next(saved);
	return ret;
}

/* Bounds the walk below: provenance links can share subexpressions. */
static unsigned int reset_incomplete_budget;

static void reset_incomplete_examined_sym(struct symbol *sym, int depth)
{
	while (sym && depth++ < 64) {
		if (sym->examined && sym->bit_size < 0 &&
		    (sym->type == SYM_NODE || sym->type == SYM_ARRAY ||
		     sym->type == SYM_STRUCT || sym->type == SYM_UNION ||
		     sym->type == SYM_ENUM)) {
			if (sym->type == SYM_ARRAY && sym->array_size &&
			    sym->ctype.base_type &&
			    sym->ctype.base_type->bit_size >= 0) {
				sym = sym->ctype.base_type;
				continue;
			}
			sym->examined = 0;
			sym->bit_size = 0;
		}
		if (sym->type == SYM_BASETYPE || sym->type == SYM_FN)
			break;
		sym = sym->ctype.base_type;
	}
}

static void reset_incomplete_examined_expr(struct expression *expr, int depth);

static void reset_incomplete_examined_stmt(struct statement *stmt, int depth)
{
	struct statement *s;
	struct symbol *sym;

	if (!stmt || depth > 64)
		return;
	switch (stmt->type) {
	case STMT_COMPOUND:
		FOR_EACH_PTR(stmt->stmts, s) {
			reset_incomplete_examined_stmt(s, depth + 1);
		} END_FOR_EACH_PTR(s);
		break;
	case STMT_EXPRESSION:
		reset_incomplete_examined_expr(stmt->expression, depth + 1);
		break;
	case STMT_DECLARATION:
		FOR_EACH_PTR(stmt->declaration, sym) {
			reset_incomplete_examined_sym(sym, 0);
			reset_incomplete_examined_expr(sym->initializer, depth + 1);
		} END_FOR_EACH_PTR(sym);
		break;
	default:
		break;
	}
}

static void reset_incomplete_examined_expr(struct expression *expr, int depth)
{
	if (!expr || depth > 64 || !reset_incomplete_budget)
		return;
	reset_incomplete_budget--;
	if (expr->ctype)
		reset_incomplete_examined_sym(expr->ctype, 0);
	/* Folded expressions keep their operands as provenance. */
	if (expr->ts_has_prov) {
		reset_incomplete_examined_expr(expr_ts_orig_base(expr), depth + 1);
		reset_incomplete_examined_expr(expr_ts_orig_index(expr), depth + 1);
	}
	switch (expr->type) {
	case EXPR_SYMBOL:
		if (expr->symbol)
			reset_incomplete_examined_sym(expr->symbol, 0);
		break;
	case EXPR_PREOP:
	case EXPR_POSTOP:
		reset_incomplete_examined_expr(expr->unop, depth + 1);
		break;
	case EXPR_BINOP:
	case EXPR_LOGICAL:
	case EXPR_COMPARE:
	case EXPR_ASSIGNMENT:
	case EXPR_COMMA:
		reset_incomplete_examined_expr(expr->left, depth + 1);
		reset_incomplete_examined_expr(expr->right, depth + 1);
		break;
	case EXPR_DEREF:
		reset_incomplete_examined_expr(expr->deref, depth + 1);
		break;
	case EXPR_SLICE:
		reset_incomplete_examined_expr(expr->base, depth + 1);
		break;
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		if (expr->cast_type)
			reset_incomplete_examined_sym(expr->cast_type, 0);
		reset_incomplete_examined_expr(expr->cast_expression, depth + 1);
		break;
	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		reset_incomplete_examined_expr(expr->conditional, depth + 1);
		reset_incomplete_examined_expr(expr->cond_true, depth + 1);
		reset_incomplete_examined_expr(expr->cond_false, depth + 1);
		break;
	case EXPR_CALL: {
		struct expression *arg;
		reset_incomplete_examined_expr(expr->fn, depth + 1);
		FOR_EACH_PTR(expr->args, arg) {
			reset_incomplete_examined_expr(arg, depth + 1);
		} END_FOR_EACH_PTR(arg);
		break;
	}
	case EXPR_STATEMENT:
		reset_incomplete_examined_stmt(expr->statement, depth + 1);
		break;
	default:
		break;
	}
}

static void reset_incomplete_examined(struct expression *expr)
{
	reset_incomplete_budget = 4096;
	reset_incomplete_examined_expr(expr, 0);
}

static void eval_attr_expr_unevaluated(struct expression *expr, struct symbol *decl)
{
	int saved_has_error = has_error;
	if (!expr)
		return;
	has_error = 0;
	typeof_operand_scope_begin();
	ts_eval_attr_depth++;
	evaluate_expression(expr);
	ts_eval_attr_depth--;
	if (has_error && decl)
		decl->ts_had_error = 1;
	/*
	 * Do not leave incomplete symbols permanently marked examined with
	 * bit_size == -1; a later struct/union/array definition in the same TU
	 * must be able to re-examine them for sizeof() / _Static_assert().
	 */
	reset_incomplete_examined(expr);
	typeof_operand_scope_end();
	/* Keep die_if_error set on real undefined-identifier errors,
	 * but don't silence subsequent thread-safety warnings on other decls. */
	has_error = saved_has_error;
}

static bool is_string_literal_expr(struct expression *expr, const char **str_out,
				   size_t *len_out, bool allow_parens)
{
	if (allow_parens) {
		while (expr && expr->type == EXPR_PREOP && expr->op == '(')
			expr = expr->unop;
	}
	if (expr && expr->type == EXPR_STRING && expr->string) {
		if (expr->wide || expr->utf8)
			return false;
		if (str_out)
			*str_out = expr->string->data;
		if (len_out)
			*len_out = expr->string->length > 0 ? expr->string->length - 1 : 0;
		return true;
	}
	/* After evaluate_string, EXPR_STRING becomes EXPR_PREOP('*', EXPR_SYMBOL(str_sym)) */
	if (expr && expr->type == EXPR_PREOP && expr->op == '*' &&
	    expr->unop && expr->unop->type == EXPR_SYMBOL && expr->unop->symbol &&
	    expr->unop->symbol->string && expr->unop->symbol->initializer &&
	    expr->unop->symbol->initializer->type == EXPR_STRING &&
	    expr->unop->symbol->initializer->string) {
		struct expression *init = expr->unop->symbol->initializer;
		if (init->wide || init->utf8)
			return false;
		struct string *s = init->string;
		if (str_out)
			*str_out = s->data;
		if (len_out)
			*len_out = s->length > 0 ? s->length - 1 : 0;
		return true;
	}
	return false;
}

static bool parse_capability_name_arg(struct ts_raw_attr *raw, const char *spell,
				      struct expression *arg0, const char **sdata_out)
{
	const char *sdata = NULL;

	if (!is_string_literal_expr(arg0, &sdata, NULL, true)) {
		struct expression *u = arg0;
		struct expression *str_e = NULL;
		while (u && u->type == EXPR_PREOP && u->op == '(')
			u = u->unop;
		if (u && u->type == EXPR_STRING && u->string && (u->wide || u->utf8))
			str_e = u;
		else if (u && u->type == EXPR_PREOP && u->op == '*' &&
			 u->unop && u->unop->type == EXPR_SYMBOL &&
			 u->unop->symbol && u->unop->symbol->string &&
			 u->unop->symbol->initializer &&
			 u->unop->symbol->initializer->type == EXPR_STRING &&
			 u->unop->symbol->initializer->string &&
			 (u->unop->symbol->initializer->wide ||
			  u->unop->symbol->initializer->utf8))
			str_e = u->unop->symbol->initializer;
		if (str_e) {
			ts_attr_warn(raw->pos,
				     "invalid string literal encoding in '%s' attribute",
				     spell);
			sdata = str_e->string->data;
		} else {
			ts_attr_error(raw->pos,
				      "expected string literal as argument of '%s' attribute",
				      spell);
			return false;
		}
	}
	if (sdata_out)
		*sdata_out = sdata;
	return true;
}

static void append_ts_attr(struct symbol *sym, struct ts_attr *a)
{
	struct ts_attr **tail = &sym->ts_attrs;
	while (*tail)
		tail = &(*tail)->next;
	*tail = a;
}

static bool is_cap_or_scoped_record(struct symbol *record)
{
	return record && record->ctype.ts_cap &&
	       (record->ctype.ts_cap->has_capability ||
		record->ctype.ts_cap->is_scoped);
}

static bool validate_cap_args(struct symbol *decl, bool is_field,
			      struct symbol *record, struct ts_raw_attr *raw,
			      struct expression_list *raw_args, int start_idx,
			      bool param_idx_ok, struct expression_list **out_args)
{
	const char *spell = ts_clean_spelling(raw->spelling);
	int total = expression_list_size(raw_args);
	int idx = 0;
	struct expression *arg;

	if (start_idx >= total) {
		if (is_field && is_cap_or_scoped_record(record))
			return true;
		/* In C there are no non-static class methods */
		ts_attr_warn(raw->pos,
			     "'%s' attribute without capability arguments can only be applied to non-static methods of a class",
			     spell);
		return false;
	}

	FOR_EACH_PTR(raw_args, arg) {
		if (idx < start_idx) {
			idx++;
			continue;
		}
		const char *sdata = NULL;
		size_t slen = 0;
		if (is_string_literal_expr(arg, &sdata, &slen, false)) {
			if (slen == 0 || (slen == 1 && sdata[0] == '*')) {
				add_expression(out_args, arg);
				idx++;
				continue;
			}
			ts_attr_warn(raw->pos,
				     "ignoring '%s' attribute because its argument is invalid",
				     spell);
			idx++;
			continue;
		}
		if (arg && arg->type == EXPR_STRING && (arg->wide || arg->utf8)) {
			ts_attr_warn(raw->pos,
				     "ignoring '%s' attribute because its argument is invalid",
				     spell);
			idx++;
			continue;
		}

		bool is_plain_int_lit = (arg && arg->type == EXPR_VALUE &&
					 arg->pos.type == TOKEN_NUMBER);
		eval_attr_expr_unevaluated(arg, decl);
		if (!arg->ctype || arg->ctype == &bad_ctype) {
			idx++;
			continue;
		}

		struct symbol *arg_ty = arg->ctype;
		bool handled_param_idx = false;

		if (param_idx_ok && is_plain_int_lit && !ts_is_capability_type(arg_ty) &&
		    arg->type == EXPR_VALUE && is_int_type(arg_ty) && !ts_is_bool_type(arg_ty)) {
			struct symbol *dt = resolve_base_type(decl);
			struct symbol *fn = (dt && dt->type == SYM_FN) ? dt : NULL;
			if (fn) {
				int nparams = symbol_list_size(fn->arguments);
				struct ts_int iv;
				if (ts_eval_ice(arg, &iv, NULL)) {
					if (ts_int_cmp(iv, ts_int_from_u64(1)) < 0 ||
					    ts_int_cmp(iv, ts_int_from_u64((uint64_t)nparams)) > 0) {
						ts_attr_error(raw->pos,
							      "'%s' attribute parameter %d is out of bounds",
							      spell, idx + 1);
						idx++;
						continue;
					}
					int p_idx = (int)iv.w[0] - 1;
					struct symbol *param = ptr_list_nth(fn->arguments, p_idx);
					if (param) {
						arg_ty = param;
						handled_param_idx = true;
						arg->ts_is_param_idx = 1;
					}
				}
			}
		}

		resolve_typeof_in_type(arg_ty);
		if (!ts_is_capability_type(arg_ty) &&
		    (handled_param_idx || !is_capability_expr_rec(arg, 0))) {
			struct symbol *show_ty = arg_ty->type == SYM_NODE
							 ? arg_ty->ctype.base_type : arg_ty;
			ts_attr_warn(raw->pos,
				     "'%s' attribute requires arguments whose type is annotated with 'capability' attribute; type here is '%s'",
				     spell, show_typename(show_ty ? show_ty : arg_ty));
			/* Like Clang, warn but keep the argument. */
		}
		add_expression(out_args, arg);
		idx++;
	} END_FOR_EACH_PTR(arg);

	return true;
}

static bool check_callable_subject(struct symbol *decl, bool is_field, bool is_typedef,
				   struct ts_raw_attr *raw)
{
	const char *spell = ts_clean_spelling(raw->spelling);
	if (is_typedef) {
		ts_attr_warn(raw->pos, "'%s' attribute only applies to functions and function pointers",
			     spell);
		return false;
	}
	if (get_callable_fn_type(decl))
		return true;
	ts_attr_warn(raw->pos,
		     "'%s' attribute on a %s requires the %s to be of function pointer type",
		     spell, is_field ? "field" : "variable", is_field ? "field" : "variable");
	return false;
}

static bool is_valid_data_member_or_global(struct symbol *decl, bool is_field,
					   bool is_typedef, bool is_param)
{
	struct symbol *bt = resolve_base_type(decl);
	if (bt && bt->type == SYM_FN)
		return false;
	if (is_field)
		return true;
	if (is_param || is_typedef)
		return false;
	if (decl->ctype.modifiers & MOD_TLS)
		return false;
	return toplevel(block_scope) ||
	       (decl->ctype.modifiers & (MOD_TOPLEVEL | MOD_STATIC | MOD_EXTERN)) != 0;
}

static bool is_direct_bool_type(const struct symbol *t)
{
	while (t && (t->type == SYM_NODE || t->type == SYM_BITFIELD ||
		     t->type == SYM_RESTRICT))
		t = t->ctype.base_type;
	return t == &bool_ctype;
}

static bool is_direct_bool_expr(const struct expression *e)
{
	while (e && e->type == EXPR_PREOP && e->op == '(')
		e = e->unop;
	if (!e || !e->ctype)
		return false;
	if (e->flags & CEF_ENUM)
		return false;
	return is_direct_bool_type(e->ctype);
}

static void process_one_attr(struct symbol *decl, bool is_record, bool is_field,
			     bool is_typedef, bool is_param, bool has_direct_params,
			     struct ts_raw_attr *raw,
			     struct symbol **enclosing, unsigned int nr_enclosing,
			     struct symbol *outer_fn, bool *saw_cap_on_decl)
{
	const char *spell = ts_clean_spelling(raw->spelling);
	enum ts_attr_kind kind = raw->kind;

	/* ---- Capability type attributes ---- */
	if (kind == TS_ATTR_CAPABILITY || kind == TS_ATTR_SHARED_CAPABILITY) {
		int nargs = 0;
		struct expression_list *args = NULL;
		if (!parse_attr_expr_args(raw, &args, &nargs))
			return;
		if (nargs != 1) {
			ts_attr_error(raw->pos, "'%s' attribute takes one argument", spell);
			free_ptr_list(&args);
			return;
		}
		const char *sdata = NULL;
		if (!parse_capability_name_arg(raw, spell, first_expression(args), &sdata)) {
			free_ptr_list(&args);
			return;
		}
		if (!is_record && !is_typedef) {
			ts_attr_error(raw->pos,
				      "'%s' attribute only applies to structs, unions, classes, and typedefs",
				      spell);
			free_ptr_list(&args);
			return;
		}
		bool keep_prev = is_record || (saw_cap_on_decl && *saw_cap_on_decl);
		bool prev_reentrant = keep_prev && decl->ctype.ts_cap && decl->ctype.ts_cap->is_reentrant;
		bool prev_scoped = keep_prev && decl->ctype.ts_cap && decl->ctype.ts_cap->is_scoped;
		set_decl_ts_cap(decl, is_record,
				alloc_ts_cap(sdata, true, kind == TS_ATTR_SHARED_CAPABILITY,
					     prev_reentrant, prev_scoped));
		if (saw_cap_on_decl)
			*saw_cap_on_decl = true;
		free_ptr_list(&args);
		return;
	}

	if (kind == TS_ATTR_LOCKABLE) {
		int nargs = 0;
		struct expression_list *args = NULL;
		if (!parse_attr_expr_args(raw, &args, &nargs))
			return;
		free_ptr_list(&args);
		if (nargs != 0) {
			ts_attr_error(raw->pos, "'%s' attribute takes no arguments", spell);
			return;
		}
		if (!is_record) {
			ts_attr_warn(raw->pos,
				     "'%s' attribute only applies to structs and unions",
				     spell);
			return;
		}
		if (!decl->ctype.ts_cap || !decl->ctype.ts_cap->has_capability) {
			bool prev_scoped = decl->ctype.ts_cap && decl->ctype.ts_cap->is_scoped;
			set_decl_ts_cap(decl, is_record,
					alloc_ts_cap("mutex", true, false, false, prev_scoped));
		}
		if (saw_cap_on_decl)
			*saw_cap_on_decl = true;
		return;
	}

	if (kind == TS_ATTR_SCOPED_LOCKABLE) {
		int nargs = 0;
		struct expression_list *args = NULL;
		if (!parse_attr_expr_args(raw, &args, &nargs))
			return;
		free_ptr_list(&args);
		if (nargs != 0) {
			ts_attr_error(raw->pos, "'%s' attribute takes no arguments", spell);
			return;
		}
		if (!is_record) {
			ts_attr_warn(raw->pos, "'%s' attribute only applies to structs and unions",
				     spell);
			return;
		}
		if (decl->ctype.ts_cap) {
			struct ts_capability *c = alloc_ts_cap(decl->ctype.ts_cap->name,
							       decl->ctype.ts_cap->has_capability,
							       decl->ctype.ts_cap->is_shared,
							       decl->ctype.ts_cap->is_reentrant,
							       true);
			set_decl_ts_cap(decl, is_record, c);
		} else {
			set_decl_ts_cap(decl, is_record,
					alloc_ts_cap("mutex", false, false, false, true));
		}
		return;
	}

	if (kind == TS_ATTR_REENTRANT_CAPABILITY) {
		int nargs = 0;
		struct expression_list *args = NULL;
		if (!parse_attr_expr_args(raw, &args, &nargs))
			return;
		free_ptr_list(&args);
		if (nargs != 0) {
			ts_attr_error(raw->pos, "'%s' attribute takes no arguments", spell);
			return;
		}
		if (!is_record && !is_typedef) {
			ts_attr_warn(raw->pos,
				     "'%s' attribute only applies to structs, unions, classes, and typedefs",
				     spell);
			return;
		}
		struct ts_capability *existing = decl->ctype.ts_cap;
		if (!existing || !existing->has_capability ||
		    !saw_cap_on_decl || !*saw_cap_on_decl) {
			ts_attr_warn(raw->pos,
				     "'%s' attribute on '%s' must be preceded by 'capability' attribute",
				     spell, decl->ident ? show_ident(decl->ident) : "");
			return;
		}
		set_decl_ts_cap(decl, is_record,
				alloc_ts_cap(existing->name, true, existing->is_shared,
					     true, existing->is_scoped));
		return;
	}

	if (is_record) {
		ts_attr_warn(raw->pos, "'%s' attribute does not apply to structs or unions", spell);
		return;
	}

	resolve_typeof_in_type(decl);

	if (kind == TS_ATTR_NO_THREAD_SAFETY_ANALYSIS) {
		int nargs = 0;
		struct expression_list *args = NULL;
		if (!parse_attr_expr_args(raw, &args, &nargs))
			return;
		free_ptr_list(&args);
		if (nargs != 0) {
			ts_attr_error(raw->pos, "'%s' attribute takes no arguments", spell);
			return;
		}
		struct symbol *bt = resolve_base_type(decl);
		if (is_typedef || is_param || !bt || bt->type != SYM_FN) {
			ts_attr_warn(raw->pos, "'%s' attribute only applies to functions", spell);
			return;
		}
		struct ts_attr *a = __alloc_ts_attr(0);
		a->kind = kind;
		a->spelling = raw->spelling;
		a->pos = raw->pos;
		append_ts_attr(decl, a);
		return;
	}

	/* ---- Set up lexical scope for parsing capability argument expressions ---- */
	struct ts_bind_stack bs = { 0 };
	/* 1. Enclosing structs outermost -> innermost */
	for (unsigned int i = 0; i < nr_enclosing; i++)
		bind_stack_push_record_fields(&bs, enclosing[i]);
	/* 2. Outer prototype parameters (when attribute is on a parameter) */
	if (outer_fn)
		bind_stack_push_params(&bs, outer_fn);
	/* 3. Function itself (e.g. lock_returned(get_lock(i))) before params */
	if (!is_field && !is_typedef && !is_param && decl && decl->ident) {
		struct symbol *bt = resolve_base_type(decl);
		if (bt && bt->type == SYM_FN)
			bind_stack_push_sym(&bs, decl);
	}
	/* 4. Own / pointee function parameters ONLY for call-effect attributes
	 *    on declarations whose direct declarator parsed its own parameter
	 *    list (NOT guarded_by / pt_guarded_by / acquired_before /
	 *    acquired_after, and NOT typedef / typeof callables!) */
	if (has_direct_params && is_call_effect_attr_kind(kind)) {
		struct symbol *fn = get_callable_fn_type(decl);
		if (fn)
			bind_stack_push_params(&bs, fn);
	}

	struct symbol *record = is_field
					? ((nr_enclosing > 0) ? enclosing[nr_enclosing - 1]
							      : decl->ts_parent)
					: NULL;

	int nargs = 0;
	struct expression_list *raw_args = NULL;
	if (!parse_attr_expr_args(raw, &raw_args, &nargs))
		goto done;

	/* ---- Variable / Field attributes ---- */
	if (kind == TS_ATTR_GUARDED_VAR || kind == TS_ATTR_PT_GUARDED_VAR) {
		if (nargs != 0) {
			ts_attr_error(raw->pos, "'%s' attribute takes no arguments", spell);
			goto done;
		}
		if (!is_valid_data_member_or_global(decl, is_field, is_typedef, is_param)) {
			ts_attr_warn(raw->pos,
				     "'%s' attribute only applies to non-static data members and global variables", spell);
			goto done;
		}
		if (kind == TS_ATTR_PT_GUARDED_VAR && !is_pointer_var_type(decl)) {
			ts_attr_warn(raw->pos,
				     "'%s' attribute only applies to pointer types; type here is '%s'",
				     spell, show_typename(decl));
			goto done;
		}
		struct ts_attr *a = __alloc_ts_attr(0);
		a->kind = kind;
		a->spelling = raw->spelling;
		a->pos = raw->pos;
		append_ts_attr(decl, a);
		goto done;
	}

	if (kind == TS_ATTR_GUARDED_BY || kind == TS_ATTR_PT_GUARDED_BY) {
		if (nargs < 1) {
			ts_attr_error(raw->pos, "'%s' attribute takes at least 1 argument", spell);
			goto done;
		}
		if (!is_valid_data_member_or_global(decl, is_field, is_typedef, is_param)) {
			ts_attr_warn(raw->pos,
				     "'%s' attribute only applies to non-static data members and global variables", spell);
			goto done;
		}
		if (kind == TS_ATTR_PT_GUARDED_BY && !is_pointer_var_type(decl)) {
			ts_attr_warn(raw->pos,
				     "'%s' attribute only applies to pointer types; type here is '%s'",
				     spell, show_typename(decl));
			goto done;
		}
		struct expression_list *cap_args = NULL;
		validate_cap_args(decl, is_field, record, raw, raw_args, 0, false, &cap_args);
		if (cap_args) {
			struct ts_attr *a = __alloc_ts_attr(0);
			a->kind = kind;
			a->spelling = raw->spelling;
			a->pos = raw->pos;
			a->args = cap_args;
			append_ts_attr(decl, a);
		}
		goto done;
	}

	if (kind == TS_ATTR_ACQUIRED_BEFORE || kind == TS_ATTR_ACQUIRED_AFTER) {
		if (nargs < 1) {
			ts_attr_error(raw->pos, "'%s' attribute takes at least 1 argument", spell);
			goto done;
		}
		if (!is_valid_data_member_or_global(decl, is_field, is_typedef, is_param)) {
			ts_attr_warn(raw->pos,
				     "'%s' attribute only applies to non-static data members and global variables", spell);
			goto done;
		}
		struct symbol *dt = resolve_base_type(decl);
		if (!ts_is_capability_type(decl) || (dt && dt->type == SYM_ARRAY)) {
			/* Evaluate arguments first so undeclared identifiers report errors like Clang */
			bool bad_arg = false;
			struct expression *arg;
			FOR_EACH_PTR(raw_args, arg) {
				eval_attr_expr_unevaluated(arg, decl);
				if (!arg->ctype || arg->ctype == &bad_ctype)
					bad_arg = true;
			} END_FOR_EACH_PTR(arg);
			if (!bad_arg)
				ts_attr_warn(raw->pos,
					     "'%s' attribute can only be applied in a context annotated with 'capability' attribute",
					     spell);
			goto done;
		}
		struct expression_list *cap_args = NULL;
		validate_cap_args(decl, is_field, record, raw, raw_args, 0, false, &cap_args);
		if (cap_args) {
			struct ts_attr *a = __alloc_ts_attr(0);
			a->kind = kind;
			a->spelling = raw->spelling;
			a->pos = raw->pos;
			a->args = cap_args;
			append_ts_attr(decl, a);
		}
		goto done;
	}

	/* ---- Function / Function-pointer attributes ---- */
	if (!check_callable_subject(decl, is_field, is_typedef, raw))
		goto done;

	struct symbol *owner_fn = get_callable_fn_type(decl);

	switch (kind) {
	case TS_ATTR_REQUIRES_CAPABILITY:
	case TS_ATTR_REQUIRES_SHARED_CAPABILITY: {
		if (nargs < 1) {
			ts_attr_error(raw->pos, "'%s' attribute takes at least 1 argument", spell);
			goto done;
		}
		struct expression_list *cap_args = NULL;
		validate_cap_args(decl, is_field, record, raw, raw_args, 0, false, &cap_args);
		if (cap_args) {
			struct ts_attr *a = __alloc_ts_attr(0);
			a->kind = kind;
			a->spelling = raw->spelling;
			a->pos = raw->pos;
			a->is_shared = (kind == TS_ATTR_REQUIRES_SHARED_CAPABILITY);
			a->owner_fn = owner_fn;
			a->args = cap_args;
			append_ts_attr(decl, a);
		}
		break;
	}

	case TS_ATTR_ACQUIRE_CAPABILITY:
	case TS_ATTR_ACQUIRE_SHARED_CAPABILITY:
	case TS_ATTR_RELEASE_CAPABILITY:
	case TS_ATTR_RELEASE_SHARED_CAPABILITY:
	case TS_ATTR_RELEASE_GENERIC_CAPABILITY:
	case TS_ATTR_ASSERT_CAPABILITY:
	case TS_ATTR_ASSERT_SHARED_CAPABILITY: {
		struct expression_list *cap_args = NULL;
		bool ok = validate_cap_args(decl, is_field, record, raw, raw_args, 0, true, &cap_args);
		if (!ok) {
			/* Keep empty acquire/release attr on functions so analyzer
			 * skips primitive lock/unlock bodies with 0 args if any */
			if (nargs == 0 && (kind == TS_ATTR_ACQUIRE_CAPABILITY ||
					   kind == TS_ATTR_ACQUIRE_SHARED_CAPABILITY ||
					   kind == TS_ATTR_RELEASE_CAPABILITY ||
					   kind == TS_ATTR_RELEASE_SHARED_CAPABILITY ||
					   kind == TS_ATTR_RELEASE_GENERIC_CAPABILITY)) {
				struct ts_attr *a = __alloc_ts_attr(0);
				a->kind = kind;
				a->spelling = raw->spelling;
				a->pos = raw->pos;
				a->is_shared = (kind == TS_ATTR_ACQUIRE_SHARED_CAPABILITY ||
						kind == TS_ATTR_RELEASE_SHARED_CAPABILITY);
				a->is_generic = (kind == TS_ATTR_RELEASE_GENERIC_CAPABILITY);
				a->owner_fn = owner_fn;
				append_ts_attr(decl, a);
			}
			goto done;
		}
		if (cap_args || nargs == 0) {
			struct ts_attr *a = __alloc_ts_attr(0);
			a->kind = kind;
			a->spelling = raw->spelling;
			a->pos = raw->pos;
			a->is_shared = (kind == TS_ATTR_ACQUIRE_SHARED_CAPABILITY ||
					kind == TS_ATTR_RELEASE_SHARED_CAPABILITY ||
					kind == TS_ATTR_ASSERT_SHARED_CAPABILITY);
			a->is_generic = (kind == TS_ATTR_RELEASE_GENERIC_CAPABILITY);
			a->owner_fn = owner_fn;
			a->args = cap_args;
			append_ts_attr(decl, a);
		}
		break;
	}

	case TS_ATTR_TRY_ACQUIRE_CAPABILITY:
	case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY: {
		if (nargs < 1) {
			ts_attr_error(raw->pos, "'%s' attribute takes at least 1 argument", spell);
			goto done;
		}
		struct expression *succ_expr = first_expression(raw_args);
		eval_attr_expr_unevaluated(succ_expr, decl);
		struct ts_int sval;
		bool is_bool = false;
		if (!succ_expr || !succ_expr->ctype || succ_expr->ctype == &bad_ctype)
			goto done;
		{
			struct symbol *st = resolve_base_type(succ_expr->ctype);
			if (!is_int_type(succ_expr->ctype) && !ts_is_bool_type(succ_expr->ctype) &&
			    (!st || (st->type != SYM_RESTRICT && st->type != SYM_FOULED))) {
				ts_attr_error(raw->pos,
					      "'%s' attribute requires parameter 1 to be int or bool",
					      spell);
				goto done;
			}
		}
		if (!ts_eval_ice(succ_expr, &sval, &is_bool)) {
			ts_attr_warn(raw->pos,
				     "'%s' attribute success value is not a constant expression; ignoring the attribute",
				     spell);
			goto done;
		}
		if (!is_bool && !ts_int_eq(sval, ts_int_from_u64(0)) &&
		    !ts_int_eq(sval, ts_int_from_u64(1))) {
			char vbuf[80];
			ts_int_format(sval, vbuf, sizeof(vbuf));
			ts_attr_warn(raw->pos,
				     "'%s' attribute success value %s is treated as 'true'",
				     spell, vbuf);
		}
		struct expression_list *cap_args = NULL;
		if (!validate_cap_args(decl, is_field, record, raw, raw_args, 1, false, &cap_args) ||
		    (!cap_args && nargs > 1))
			goto done;
		struct ts_attr *a = __alloc_ts_attr(0);
		a->kind = kind;
		a->spelling = raw->spelling;
		a->pos = raw->pos;
		a->is_shared = (kind == TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY);
		a->trylock_success = !ts_int_is_zero(sval);
		a->owner_fn = owner_fn;
		a->args = cap_args;
		if (check_contradictory_same_decl(decl, decl->ts_attrs, a)) {
			free_ptr_list(&a->args);
			__free_ts_attr(a);
			goto done;
		}
		append_ts_attr(decl, a);
		break;
	}

	case TS_ATTR_TRY_ACQUIRE_CAPABILITY_RANGE:
	case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE: {
		if (nargs < 2) {
			ts_attr_error(raw->pos, "'%s' attribute takes at least 2 arguments", spell);
			goto done;
		}
		struct expression *lo_expr = ptr_list_nth(raw_args, 0);
		struct expression *hi_expr = ptr_list_nth(raw_args, 1);
		struct ts_int lo_val, hi_val;

		eval_attr_expr_unevaluated(lo_expr, decl);
		if (!lo_expr || !lo_expr->ctype || lo_expr->ctype == &bad_ctype)
			goto done;
		if (is_direct_bool_expr(lo_expr) ||
		    !ts_eval_ice(lo_expr, &lo_val, NULL)) {
			ts_attr_error(raw->pos,
				      "'%s' attribute requires parameter 1 to be an integer constant",
				      spell);
			goto done;
		}
		eval_attr_expr_unevaluated(hi_expr, decl);
		if (!hi_expr || !hi_expr->ctype || hi_expr->ctype == &bad_ctype)
			goto done;
		if (is_direct_bool_expr(hi_expr) ||
		    !ts_eval_ice(hi_expr, &hi_val, NULL)) {
			ts_attr_error(raw->pos,
				      "'%s' attribute requires parameter 2 to be an integer constant",
				      spell);
			goto done;
		}
		if (ts_int_cmp(lo_val, hi_val) > 0) {
			char lobuf[80], hibuf[80];
			ts_int_format(lo_val, lobuf, sizeof(lobuf));
			ts_int_format(hi_val, hibuf, sizeof(hibuf));
			ts_attr_error(raw->pos, "'%s' attribute range [%s, %s] is empty",
				      spell, lobuf, hibuf);
			goto done;
		}
		struct symbol *fn = owner_fn;
		struct symbol *ret_type = fn ? fn->ctype.base_type : NULL;
		resolve_typeof_in_type(ret_type);
		if (!ts_is_range_trylock_return_type(ret_type)) {
			const char *tname = "void";
			if (ret_type) {
				struct symbol *rt = resolve_base_type(ret_type);
				tname = (rt && is_bool_type(rt)) ? "_Bool" : show_typename(ret_type);
			}
			ts_attr_warn(raw->pos,
				     "'%s' attribute only applies to functions and function pointers or references that return a non-boolean integer, unscoped enumeration, or pointer type; type here is '%s'; ignoring the attribute",
				     spell, tname);
			goto done;
		}
		struct ts_domain ret_dom;
		if (ts_domain_for_type(ret_type, &ret_dom)) {
			struct ts_range_set r = ts_rs_closed(&ret_dom, lo_val, hi_val);
			bool empty = ts_rs_empty(&r);
			ts_rs_free(&r);
			if (empty) {
				char lobuf[80], hibuf[80];
				ts_int_format(lo_val, lobuf, sizeof(lobuf));
				ts_int_format(hi_val, hibuf, sizeof(hibuf));
				ts_attr_warn(raw->pos,
					     "'%s' attribute range [%s, %s] does not contain any value of return type '%s'; ignoring the attribute",
					     spell, lobuf, hibuf, show_typename(ret_type));
				goto done;
			}
		}
		struct expression_list *cap_args = NULL;
		if (!validate_cap_args(decl, is_field, record, raw, raw_args, 2, false, &cap_args) ||
		    (!cap_args && nargs > 2))
			goto done;
		struct ts_attr *a = __alloc_ts_attr(0);
		a->kind = kind;
		a->spelling = raw->spelling;
		a->pos = raw->pos;
		a->is_shared = (kind == TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE);
		a->range_lo = lo_val;
		a->range_hi = hi_val;
		a->owner_fn = owner_fn;
		a->args = cap_args;
		if (check_contradictory_same_decl(decl, decl->ts_attrs, a)) {
			free_ptr_list(&a->args);
			__free_ts_attr(a);
			goto done;
		}
		append_ts_attr(decl, a);
		break;
	}

	case TS_ATTR_LOCKS_EXCLUDED: {
		if (nargs < 1) {
			ts_attr_error(raw->pos, "'%s' attribute takes at least 1 argument", spell);
			goto done;
		}
		struct expression_list *cap_args = NULL;
		validate_cap_args(decl, is_field, record, raw, raw_args, 0, false, &cap_args);
		if (cap_args) {
			struct ts_attr *a = __alloc_ts_attr(0);
			a->kind = kind;
			a->spelling = raw->spelling;
			a->pos = raw->pos;
			a->owner_fn = owner_fn;
			a->args = cap_args;
			append_ts_attr(decl, a);
		}
		break;
	}

	case TS_ATTR_LOCK_RETURNED: {
		if (nargs != 1) {
			ts_attr_error(raw->pos, "'%s' attribute takes one argument", spell);
			goto done;
		}
		struct expression_list *cap_args = NULL;
		validate_cap_args(decl, is_field, record, raw, raw_args, 0, false, &cap_args);
		if (cap_args) {
			struct ts_attr *a = __alloc_ts_attr(0);
			a->kind = kind;
			a->spelling = raw->spelling;
			a->pos = raw->pos;
			a->owner_fn = owner_fn;
			a->args = cap_args;
			append_ts_attr(decl, a);
		}
		break;
	}

	default:
		break;
	}

done:
	free_ptr_list(&raw_args);
	bind_stack_pop_all(&bs);
}

static bool process_raw_list(struct symbol *decl, bool is_record, bool is_field,
			     bool is_typedef, bool is_param, bool has_direct_params,
			     bool init_saw_cap, struct ts_raw_attr *raw,
			     struct symbol **enclosing, unsigned int nr_enclosing,
			     struct symbol *outer_fn)
{
	bool saw_cap_on_decl = init_saw_cap;
	while (raw) {
		struct ts_raw_attr *next = raw->next;
		process_one_attr(decl, is_record, is_field, is_typedef, is_param,
				 has_direct_params, raw, enclosing, nr_enclosing,
				 outer_fn, &saw_cap_on_decl);
		free(raw);
		raw = next;
	}
	return saw_cap_on_decl;
}

/* ========================================================================
 * Public hooks called from parse.c and symbol.c
 * ======================================================================== */

static struct symbol **snapshot_struct_stack(unsigned int *nr_out)
{
	unsigned int n = 0;
	for (struct ts_struct_frame *f = struct_stack; f; f = f->parent)
		n++;
	*nr_out = n;
	if (n == 0)
		return NULL;
	struct symbol **arr = ts_xmalloc(n * sizeof(*arr));
	unsigned int i = n;
	for (struct ts_struct_frame *f = struct_stack; f; f = f->parent)
		arr[--i] = f->record; /* outermost at index 0 */
	return arr;
}

void ts_push_struct_scope(struct symbol *record)
{
	struct ts_struct_frame *f;
	if (struct_depth < TS_INLINE_SCOPE_FRAMES)
		f = &struct_inline_frames[struct_depth];
	else
		f = ts_xmalloc(sizeof(*f));
	struct_depth++;
	if (record && struct_stack && !record->ts_parent)
		record->ts_parent = struct_stack->record;
	f->record = record;
	f->had_lead_cap = false;
	f->parent = struct_stack;
	struct_stack = f;
}

void ts_pop_struct_scope(struct symbol *record)
{
	if (!struct_stack)
		return;
	struct ts_struct_frame *f = struct_stack;
	if (!record)
		record = f->record;
	struct_stack = f->parent;
	if (struct_depth > 0)
		struct_depth--;
	if (!is_inline_struct_frame(f))
		free(f);

	/* Flush deferred member attributes belonging to this record now */
	if (deferred_members) {
		struct ts_deferred_member **pp = &deferred_members;
		struct ts_deferred_member *flush_head = NULL;
		struct ts_deferred_member **flush_tail = &flush_head;

		while (*pp) {
			struct ts_deferred_member *m = *pp;
			if (!struct_stack || (m->field && m->field->ts_parent == record)) {
				*pp = m->next;
				m->next = NULL;
				*flush_tail = m;
				flush_tail = &m->next;
			} else {
				pp = &m->next;
			}
		}
		deferred_members_tail = pp;

		while (flush_head) {
			struct ts_deferred_member *next = flush_head->next;
			process_raw_list(flush_head->field, false, true, false, false,
					 flush_head->has_direct_params, false,
					 flush_head->raw, flush_head->enclosing,
					 flush_head->nr_enclosing, NULL);
			free(flush_head->enclosing);
			free(flush_head);
			flush_head = next;
		}
	}
}

static void diagnose_non_record_attrs(struct ts_raw_attr *raw)
{
	while (raw) {
		struct ts_raw_attr *next = raw->next;
		const char *spell = ts_clean_spelling(raw->spelling);
		enum ts_attr_kind kind = raw->kind;
		int nargs = 0;
		struct expression_list *args = NULL;

		switch (kind) {
		case TS_ATTR_CAPABILITY:
		case TS_ATTR_SHARED_CAPABILITY:
			if (parse_attr_expr_args(raw, &args, &nargs)) {
				if (nargs != 1) {
					ts_attr_error(raw->pos, "'%s' attribute takes one argument", spell);
				} else if (parse_capability_name_arg(raw, spell,
								     first_expression(args),
								     NULL)) {
					ts_attr_error(raw->pos,
						      "'%s' attribute only applies to structs, unions, classes, and typedefs",
						      spell);
				}
				free_ptr_list(&args);
			}
			break;
		case TS_ATTR_REENTRANT_CAPABILITY:
			if (parse_attr_expr_args(raw, &args, &nargs)) {
				free_ptr_list(&args);
				if (nargs != 0)
					ts_attr_error(raw->pos, "'%s' attribute takes no arguments", spell);
				else
					ts_attr_warn(raw->pos,
						     "'%s' attribute only applies to structs, unions, classes, and typedefs",
						     spell);
			}
			break;
		case TS_ATTR_LOCKABLE:
		case TS_ATTR_SCOPED_LOCKABLE:
			if (parse_attr_expr_args(raw, &args, &nargs)) {
				free_ptr_list(&args);
				if (nargs != 0)
					ts_attr_error(raw->pos, "'%s' attribute takes no arguments", spell);
				else
					ts_attr_warn(raw->pos, "'%s' attribute only applies to structs and unions", spell);
			}
			break;
		case TS_ATTR_NO_THREAD_SAFETY_ANALYSIS:
			if (parse_attr_expr_args(raw, &args, &nargs)) {
				free_ptr_list(&args);
				if (nargs != 0)
					ts_attr_error(raw->pos, "'%s' attribute takes no arguments", spell);
				else
					ts_attr_warn(raw->pos, "'%s' attribute only applies to functions", spell);
			}
			break;
		case TS_ATTR_GUARDED_BY:
		case TS_ATTR_PT_GUARDED_BY:
		case TS_ATTR_GUARDED_VAR:
		case TS_ATTR_PT_GUARDED_VAR:
		case TS_ATTR_ACQUIRED_BEFORE:
		case TS_ATTR_ACQUIRED_AFTER:
			ts_attr_warn(raw->pos,
				     "'%s' attribute only applies to non-static data members and global variables",
				     spell);
			break;
		default:
			ts_attr_warn(raw->pos,
				     "'%s' attribute only applies to functions and function pointers",
				     spell);
			break;
		}
		free(raw);
		raw = next;
	}
}

bool ts_attach_record_attrs(struct symbol *record, struct ts_raw_attr *raw,
			    bool init_saw_cap)
{
	if (!raw)
		return init_saw_cap;
	if (!record || (record->type != SYM_STRUCT && record->type != SYM_UNION)) {
		diagnose_non_record_attrs(raw);
		return false;
	}
	return process_raw_list(record, true, false, false, false, false,
				init_saw_cap, raw, NULL, 0, NULL);
}

void ts_warn_post_def_record_attrs(struct ts_raw_attr *raw)
{
	for (struct ts_raw_attr *r = raw; r; r = r->next)
		ts_attr_warn(r->pos, "attribute declaration must precede definition");
	ts_free_raw_attrs(raw);
}

void ts_warn_ignored_record_attrs(struct symbol *record, struct ts_raw_attr *raw)
{
	const char *kw = (record && record->type == SYM_UNION) ? "union" : "struct";
	for (struct ts_raw_attr *r = raw; r; r = r->next)
		ts_attr_warn(r->pos,
			     "attribute '%s' is ignored, place it after \"%s\" to apply attribute to type declaration",
			     ts_clean_spelling(r->spelling), kw);
	ts_free_raw_attrs(raw);
}

void ts_warn_ignored_attrs(struct ts_raw_attr *raw)
{
	for (struct ts_raw_attr *r = raw; r; r = r->next)
		ts_attr_warn(r->pos, "'%s' attribute ignored",
			     ts_clean_spelling(r->spelling));
	ts_free_raw_attrs(raw);
}

static bool raw_needs_trailing_record_cap(const struct ts_raw_attr *raw)
{
	for (const struct ts_raw_attr *r = raw; r; r = r->next) {
		int min_commas;
		switch (r->kind) {
		case TS_ATTR_ACQUIRE_CAPABILITY:
		case TS_ATTR_ACQUIRE_SHARED_CAPABILITY:
		case TS_ATTR_RELEASE_CAPABILITY:
		case TS_ATTR_RELEASE_SHARED_CAPABILITY:
		case TS_ATTR_RELEASE_GENERIC_CAPABILITY:
		case TS_ATTR_REQUIRES_CAPABILITY:
		case TS_ATTR_REQUIRES_SHARED_CAPABILITY:
		case TS_ATTR_LOCKS_EXCLUDED:
		case TS_ATTR_ASSERT_CAPABILITY:
		case TS_ATTR_ASSERT_SHARED_CAPABILITY:
			if (!r->arg_tokens || eof_token(r->arg_tokens))
				return true;
			break;
		case TS_ATTR_TRY_ACQUIRE_CAPABILITY:
		case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY:
			min_commas = 1;
			goto count_commas;
		case TS_ATTR_TRY_ACQUIRE_CAPABILITY_RANGE:
		case TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE:
			min_commas = 2;
		count_commas: {
			int depth = 0, commas = 0;
			for (struct token *t = r->arg_tokens; t && !eof_token(t); t = t->next) {
				if (match_op(t, '(') || match_op(t, '[') || match_op(t, '{'))
					depth++;
				else if ((match_op(t, ')') || match_op(t, ']') || match_op(t, '}')) &&
					 depth > 0)
					depth--;
				else if (depth == 0 && match_op(t, ','))
					commas++;
			}
			if (commas < min_commas)
				return true;
			break;
		}
		default:
			break;
		}
	}
	return false;
}

void ts_attach_field_attrs(struct symbol *field, struct symbol *record,
			   struct ts_raw_attr *raw, bool has_direct_params)
{
	if (!field) {
		ts_free_raw_attrs(raw);
		return;
	}
	if (!record && struct_stack)
		record = struct_stack->record;
	if (record)
		field->ts_parent = record;
	if (!raw)
		return;

	unsigned int nr = 0;
	struct symbol **enclosing = snapshot_struct_stack(&nr);
	bool defer_for_record_cap = struct_stack && record &&
		!(record->ctype.ts_cap &&
		  (record->ctype.ts_cap->has_capability ||
		   record->ctype.ts_cap->is_scoped)) &&
		raw_needs_trailing_record_cap(raw);
	if ((fexperimental_late_parse_attributes || defer_for_record_cap) && struct_stack) {
		struct ts_deferred_member *m = ts_xcalloc(1, sizeof(*m));
		m->field = field;
		m->raw = raw;
		m->enclosing = enclosing;
		m->nr_enclosing = nr;
		m->has_direct_params = has_direct_params;
		*deferred_members_tail = m;
		deferred_members_tail = &m->next;
		return;
	}
	process_raw_list(field, false, true, false, false, has_direct_params,
			 false, raw, enclosing, nr, NULL);
	free(enclosing);
}

static void push_param_scope_inner(struct symbol *fn, bool force_defer)
{
	struct ts_param_frame *pf;
	if (param_depth < TS_INLINE_SCOPE_FRAMES) {
		pf = &param_inline_frames[param_depth];
		memset(pf, 0, sizeof(*pf));
	} else {
		pf = ts_xcalloc(1, sizeof(*pf));
	}
	param_depth++;
	pf->fn = fn;
	pf->force_defer = force_defer;
	pf->deferred_tail = &pf->deferred;
	pf->parent = param_stack;
	param_stack = pf;
}

void ts_push_param_scope(struct symbol *fn)
{
	push_param_scope_inner(fn, false);
}

void ts_push_kr_param_scope(struct symbol *fn)
{
	push_param_scope_inner(fn, true);
}

void ts_attach_param_attrs(struct symbol *param, struct symbol *fn,
			   struct ts_raw_attr *raw, bool has_direct_params)
{
	if (!param) {
		ts_free_raw_attrs(raw);
		return;
	}
	if (!fn && param_stack)
		fn = param_stack->fn;
	if (fn)
		param->ts_parent = fn;
	if (!raw)
		return;
	if ((fexperimental_late_parse_attributes || (param_stack && param_stack->force_defer)) &&
	    param_stack && param_stack->fn == fn) {
		struct ts_deferred_param *dp = ts_xcalloc(1, sizeof(*dp));
		dp->param = param;
		dp->raw = raw;
		dp->has_direct_params = has_direct_params;
		*param_stack->deferred_tail = dp;
		param_stack->deferred_tail = &dp->next;
		return;
	}
	unsigned int nr = 0;
	struct symbol **enclosing = snapshot_struct_stack(&nr);
	process_raw_list(param, false, false, false, true, has_direct_params,
			 false, raw, enclosing, nr, fn);
	free(enclosing);
}

void ts_pop_param_scope(struct symbol *fn)
{
	(void)fn;
	if (!param_stack)
		return;
	struct ts_param_frame *pf = param_stack;
	struct ts_deferred_param *dp = pf->deferred;
	struct symbol *pf_fn = pf->fn;
	param_stack = pf->parent;
	if (param_depth > 0)
		param_depth--;
	if (!is_inline_param_frame(pf))
		free(pf);

	if (dp) {
		unsigned int nr = 0;
		struct symbol **enclosing = snapshot_struct_stack(&nr);
		while (dp) {
			struct ts_deferred_param *next = dp->next;
			process_raw_list(dp->param, false, false, false, true,
					 dp->has_direct_params, false, dp->raw,
					 enclosing, nr, pf_fn);
			free(dp);
			dp = next;
		}
		free(enclosing);
	}
}

void ts_attach_decl_attrs(struct symbol *decl, bool is_typedef,
			  struct ts_raw_attr *raw, bool has_direct_params)
{
	if (!raw)
		return;
	if (!decl) {
		ts_free_raw_attrs(raw);
		return;
	}
	unsigned int nr = 0;
	struct symbol **enclosing = snapshot_struct_stack(&nr);
	process_raw_list(decl, false, false, is_typedef, false, has_direct_params,
			 false, raw, enclosing, nr, NULL);
	free(enclosing);
}

/* ========================================================================
 * Redeclaration attribute inheritance & conflicting trylock checks
 * ======================================================================== */

static struct ts_attr *clone_ts_attr(const struct ts_attr *a, bool inherited)
{
	struct ts_attr *c = __alloc_ts_attr(0);
	*c = *a;
	c->is_inherited = inherited;
	c->next = NULL;
	return c;
}

static bool attr_list_covers_cap(struct symbol *sym, struct symbol *prev,
				 enum ts_attr_kind kind, struct expression *cap)
{
	for (struct ts_attr *na = sym->ts_attrs; na; na = na->next) {
		if (na->kind != kind)
			continue;
		struct expression *na_arg;
		FOR_EACH_PTR(na->args, na_arg) {
			if (same_cap_arg(na_arg, cap, sym, prev, true, 0))
				return true;
		} END_FOR_EACH_PTR(na_arg);
	}
	return false;
}

void ts_inherit_attrs(struct symbol *sym, struct symbol *prev)
{
	if (!sym)
		return;
	if (sym->namespace == NS_TYPEDEF) {
		while (prev && !same_tu_sym(sym, prev))
			prev = (prev->namespace == NS_TYPEDEF) ? prev->same_symbol : NULL;
		if (prev && !sym->ctype.ts_cap && prev->ctype.ts_cap)
			sym->ctype.ts_cap = prev->ctype.ts_cap;
		return;
	}
	while (prev && !same_tu_sym(sym, prev))
		prev = attr_sym_has_redecl_chain(prev) ? prev->same_symbol : NULL;
	if (!prev)
		return;

	bool prev_has_lr = prev->ts_attrs &&
			   ts_attr_list_has(prev->ts_attrs, TS_ATTR_LOCK_RETURNED);

	/* First declaration's lock_returned takes precedence over later ones */
	if (prev_has_lr && sym->ts_attrs) {
		struct ts_attr **pp = &sym->ts_attrs;
		while (*pp) {
			struct ts_attr *na = *pp;
			if (na->kind == TS_ATTR_LOCK_RETURNED) {
				*pp = na->next;
				if (!na->is_inherited)
					free_ptr_list(&na->args);
				__free_ts_attr(na);
				continue;
			}
			pp = &na->next;
		}
	}

	/* First check every newly written trylock attr on sym against prev's trylock attrs */
	if (prev->ts_attrs && sym->ts_attrs) {
		struct ts_attr **pp = &sym->ts_attrs;
		while (*pp) {
			struct ts_attr *na = *pp;
			if (!ts_is_trylock_attr(na) || na->is_inherited) {
				pp = &na->next;
				continue;
			}
			const struct ts_attr *first_old = NULL;
			bool matched = false;
			for (struct ts_attr *oa = prev->ts_attrs; oa; oa = oa->next) {
				if (!ts_is_trylock_attr(oa))
					continue;
				if (are_identical_try_acquire(sym, prev, oa, na)) {
					na->pos = oa->pos;
					matched = true;
					break;
				}
				if (!first_old)
					first_old = oa;
			}
			if (!matched && first_old) {
				ts_attr_warn(na->pos,
					     "'%s' attribute on redeclaration conflicts with previous declaration; ignoring the attribute",
					     ts_clean_spelling(na->spelling));
				if (diag_is_enabled(na->pos, DIAG_TS_ATTRIBUTES, Wthread_safety_attributes))
					info(first_old->pos, "note: previous attribute is here");
				*pp = na->next;
				free_ptr_list(&na->args);
				__free_ts_attr(na);
				continue;
			}
			pp = &na->next;
		}
	}

	/* Inherit non-duplicate, non-conflicting attributes from prev onto sym */
	if (prev->ts_attrs) {
		struct ts_attr *inherited_head = NULL;
		struct ts_attr **tail = &inherited_head;
		for (struct ts_attr *oa = prev->ts_attrs; oa; oa = oa->next) {
			if (ts_is_trylock_attr(oa)) {
				bool dup = false;
				for (struct ts_attr *na = sym->ts_attrs; na; na = na->next) {
					if (ts_is_trylock_attr(na) &&
					    are_identical_try_acquire(sym, prev, oa, na)) {
						dup = true;
						break;
					}
				}
				if (!dup) {
					*tail = clone_ts_attr(oa, true);
					tail = &(*tail)->next;
				}
				continue;
			}
			if (oa->kind == TS_ATTR_LOCK_RETURNED) {
				if (!ts_attr_list_has(inherited_head, TS_ATTR_LOCK_RETURNED) &&
				    !ts_attr_list_has(sym->ts_attrs, TS_ATTR_LOCK_RETURNED)) {
					*tail = clone_ts_attr(oa, true);
					tail = &(*tail)->next;
				}
				continue;
			}
			if (oa->kind == TS_ATTR_NO_THREAD_SAFETY_ANALYSIS ||
			    oa->kind == TS_ATTR_GUARDED_VAR ||
			    oa->kind == TS_ATTR_PT_GUARDED_VAR) {
				if (!ts_attr_list_has(sym->ts_attrs, oa->kind)) {
					*tail = clone_ts_attr(oa, true);
					tail = &(*tail)->next;
				}
				continue;
			}
			if (oa->kind == TS_ATTR_GUARDED_BY || oa->kind == TS_ATTR_PT_GUARDED_BY) {
				bool dup = false;
				for (struct ts_attr *na = sym->ts_attrs; na; na = na->next) {
					if (na->kind == oa->kind &&
					    attr_args_equal(sym, prev, na, oa)) {
						dup = true;
						break;
					}
				}
				if (!dup) {
					*tail = clone_ts_attr(oa, true);
					tail = &(*tail)->next;
				}
				continue;
			}
			if (!oa->args) {
				bool dup = false;
				for (struct ts_attr *na = sym->ts_attrs; na; na = na->next) {
					if (na->kind == oa->kind && !na->args) {
						dup = true;
						break;
					}
				}
				if (!dup) {
					*tail = clone_ts_attr(oa, true);
					tail = &(*tail)->next;
				}
				continue;
			}

			int total = expression_list_size(oa->args);
			int covered = 0;
			struct expression *oa_arg;
			FOR_EACH_PTR(oa->args, oa_arg) {
				if (attr_list_covers_cap(sym, prev, oa->kind, oa_arg))
					covered++;
			} END_FOR_EACH_PTR(oa_arg);

			if (covered == total)
				continue;
			if (covered == 0) {
				*tail = clone_ts_attr(oa, true);
				tail = &(*tail)->next;
				continue;
			}
			struct expression_list *filtered = NULL;
			FOR_EACH_PTR(oa->args, oa_arg) {
				if (!attr_list_covers_cap(sym, prev, oa->kind, oa_arg))
					add_expression(&filtered, oa_arg);
			} END_FOR_EACH_PTR(oa_arg);
			if (filtered) {
				struct ts_attr *c = clone_ts_attr(oa, true);
				c->args = filtered;
				*tail = c;
				tail = &c->next;
			}
		}
		if (inherited_head) {
			*tail = sym->ts_attrs;
			sym->ts_attrs = inherited_head;
		}
	}

	/*
	 * For variable declarations (including function-pointer capability
	 * variables and forward-declared mutexes with mutual
	 * acquired_before/after attributes), propagate acquired_before /
	 * acquired_after attributes back to earlier same-TU declarations
	 * because ts_canonical_sym() maps variable references to the first
	 * declaration. Do not back-propagate guarded_by/pt_guarded_by or
	 * call-effect attributes so earlier uses only see attributes in scope
	 * at the use, matching Clang's single-pass analysis; however, propagate
	 * lock_returned to earlier same-TU callable declarations that lacked
	 * one so forward-declared functions referenced inside earlier
	 * lock_returned(...) attributes resolve it.
	 */
	if (sym->ts_attrs) {
		for (struct ts_attr *a = sym->ts_attrs; a; a = a->next) {
			if (a->is_inherited ||
			    (a->kind != TS_ATTR_ACQUIRED_BEFORE &&
			     a->kind != TS_ATTR_ACQUIRED_AFTER))
				continue;
			for (struct symbol *p = prev;
			     p;
			     p = attr_sym_has_redecl_chain(p) ? p->same_symbol : NULL) {
				if (!same_tu_sym(sym, p))
					continue;
				bool dup = false;
				for (struct ts_attr *pa = p->ts_attrs; pa; pa = pa->next) {
					if (pa->kind != a->kind)
						continue;
					if (expression_list_size(pa->args) !=
					    expression_list_size(a->args))
						continue;
					struct expression *ea, *eb;
					bool match = true;
					PREPARE_PTR_LIST(pa->args, ea);
					PREPARE_PTR_LIST(a->args, eb);
					while (ea && eb) {
						if (!same_cap_arg(ea, eb, p, sym, true, 0)) {
							match = false;
							break;
						}
						NEXT_PTR_LIST(ea);
						NEXT_PTR_LIST(eb);
					}
					FINISH_PTR_LIST(eb);
					FINISH_PTR_LIST(ea);
					if (match) {
						dup = true;
						break;
					}
				}
				if (dup)
					continue;
				record_gen0_attr_undo(p);
				append_ts_attr(p, clone_ts_attr(a, true));
			}
		}
	}
	if (!prev_has_lr && sym->ts_attrs && get_callable_fn_type(sym)) {
		struct ts_attr *sym_lr = NULL;
		for (struct ts_attr *a = sym->ts_attrs; a; a = a->next) {
			if (a->kind == TS_ATTR_LOCK_RETURNED) {
				sym_lr = a;
				break;
			}
		}
		if (sym_lr) {
			for (struct symbol *p = prev;
			     p;
			     p = attr_sym_has_redecl_chain(p) ? p->same_symbol : NULL) {
				if (!same_tu_sym(sym, p))
					continue;
				if (!ts_attr_list_has(p->ts_attrs, TS_ATTR_LOCK_RETURNED)) {
					record_gen0_attr_undo(p);
					append_ts_attr(p, clone_ts_attr(sym_lr, true));
				}
			}
		}
	}
}
