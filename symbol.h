#ifndef SYMBOL_H
#define SYMBOL_H
/*
 * Basic symbol and namespace definitions.
 *
 * Copyright (C) 2003 Transmeta Corp.
 *               2003 Linus Torvalds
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

#include "token.h"
#include "target.h"

/*
 * An identifier with semantic meaning is a "symbol".
 *
 * There's a 1:n relationship: each symbol is always
 * associated with one identifier, while each identifier
 * can have one or more semantic meanings due to C scope
 * rules.
 *
 * The progression is symbol -> token -> identifier. The
 * token contains the information on where the symbol was
 * declared.
 */
enum namespace {
	NS_NONE = 0,
	NS_MACRO = 1,
	NS_TYPEDEF = 2,
	NS_STRUCT = 4,  // Also used for unions and enums.
	NS_LABEL = 8,
	NS_SYMBOL = 16,
	NS_ITERATOR = 32,
	NS_PREPROCESSOR = 64,
	NS_UNDEF = 128,
	NS_KEYWORD = 256,
	NS_BLOCK_EXTERN = 512,	// See also check_declaration().
};

enum type {
	SYM_UNINITIALIZED,
	SYM_PREPROCESSOR,
	SYM_BASETYPE,
	SYM_NODE,
	SYM_PTR,
	SYM_FN,
	SYM_ARRAY,
	SYM_STRUCT,
	SYM_UNION,
	SYM_ENUM,
	SYM_TYPEOF,
	SYM_TYPEOF_UNQUAL,
	SYM_BITFIELD,
	SYM_LABEL,
	SYM_RESTRICT,
	SYM_FOULED,
	SYM_KEYWORD,
	SYM_BAD,
};

enum keyword {
	KW_SPECIFIER 	= 1 << 0,
	KW_MODIFIER	= 1 << 1,
	KW_QUALIFIER	= 1 << 2,
	KW_ATTRIBUTE	= 1 << 3,
	KW_BUILTIN	= 1 << 4,
	KW_ASM		= 1 << 5,
	KW_MODE		= 1 << 6,
	KW_STATIC	= 1 << 7,
     // KW UNUSED	= 1 << 8,
	KW_EXACT	= 1 << 9,
};

struct range {
	long long		neg;
	unsigned long long	pos;
};

struct context {
	struct expression *context;
	unsigned int in, out;
};

extern struct context *alloc_context(void);

DECLARE_PTR_LIST(context_list, struct context);

struct ctype {
	struct symbol *base_type;
	unsigned long modifiers;
	unsigned long alignment;
	struct context_list *contexts;
	struct ident *as;
};

struct decl_state {
	struct ctype ctype;
	struct ident **ident;
	struct symbol_op *mode;
	struct symbol *typeof_target;		// object named by typeof(typeof(x))
	struct symbol *typeof_base;		// base type set by that typeof()
	struct expression *cleanup;
	struct symbol_list *type_accessed_syms;
	unsigned long f_modifiers;		// function attributes
	unsigned long inner_f_modifiers;	// parenthesized inner function attributes
	unsigned long deferred_f_fallback_mods;	// fallback for deferred typeof ptr attrs
	unsigned long ident_modifiers;		// declarator-id C23 attributes
	unsigned long storage_class;
	unsigned long typedef_mods;
	unsigned int explicit_alignment;
	unsigned int typedef_alignment;
	unsigned char prefer_abstract;
	unsigned char autotype;
	unsigned char forced;
	unsigned char packed;
	unsigned char has_aligned;
	unsigned char typedef_align_locked;
	unsigned char has_auto;
	unsigned char has_alignas;
	unsigned char is_constexpr;
	unsigned char designated_init;
	unsigned char transparent_union;
	unsigned char opaque_fixed_enum;
	unsigned char has_enum_spec;
	struct symbol *td_source;
	struct symbol *td_base;
	long long bitint_width;
	struct position bitint_pos;
	struct position opaque_fixed_enum_pos;
};

struct pseudo;
struct entrypoint;
struct arg;

struct symbol_op {
	enum keyword type;
	int (*evaluate)(struct expression *);
	int (*expand)(struct expression *, int);
	int (*args)(struct expression *);
	struct pseudo *(*linearize)(struct entrypoint *, struct expression *);

	/* keywords */
	struct token *(*declarator)(struct token *token, struct symbol *, struct decl_state *ctx);
	struct token *(*statement)(struct token *token, struct statement *stmt);
	struct token *(*toplevel)(struct token *token, struct symbol_list **list);
	struct token *(*attribute)(struct token *token, struct symbol *attr, struct decl_state *ctx);
	struct symbol *(*to_mode)(struct symbol *);
	void (*asm_modifier)(struct token *token, unsigned long *mods, unsigned long mod);

	int test, set, class;
};


#define SYM_ATTR_WEAK		0
#define SYM_ATTR_NORMAL		1
#define SYM_ATTR_STRONG		2

struct symbol_extra {
	unsigned int container_align;
	unsigned int enum_bitwise_tu_gen;
	unsigned int attr_gen;
	unsigned int fn_sig_tu_gen;
	unsigned int fn_sig_tag_gen;
	unsigned int frozen_tu_gen;
	unsigned int replayed_gen;
	unsigned int call_replayed_gen;
	struct expression *array_bitwise_expr;
	struct symbol *orig_array;
	struct symbol_list *vla_freezes;
	struct symbol *decayed_array;
	struct symbol_list *proto_syms;
	struct symbol_list *accessed_syms;
	struct symbol_list *called_syms;
	struct symbol_list *type_accessed_syms;
	struct symbol_list *typedef_users;
	struct symbol *typedef_source;
	struct expression *raw_initializer;
	struct expression *raw_type_expr;
	struct expression *probe_initializer;
	struct expression *folded_initializer;
	struct symbol *typeof_target;
	struct symbol *typeof_warn_src;
	struct symbol_op *typeof_mode;
	unsigned long deferred_f_modifiers;
	unsigned long deferred_f_fallback_mods;
	struct expression *cleanup;
	struct range range;
	struct entrypoint *ep;
	struct symbol *visible_same;
	struct symbol *kr_proto;
	struct symbol *preamble_raw_fn;
	struct symbol *preamble_raw_node;
	struct symbol *preamble_tu0_fn;
	struct symbol *preamble_tu0_node;
	struct symbol *tag_origin;
};

struct symbol {
	enum type type:8;
	unsigned int namespace:10;
	unsigned char used:1, attr:2, enum_member:1, bound:1, defined:1;
	unsigned int probe_label_gen;
	struct position pos;		/* Where this symbol was declared */
	struct position endpos;		/* Where this symbol ends*/
	struct ident *ident;		/* What identifier this symbol is associated with */
	struct symbol *next_id;		/* Next semantic symbol that shares this identifier */
	struct symbol	*replace;	/* What is this symbol shadowed by in copy-expression */
	struct scope	*scope;
	struct symbol	*block_extern_origin;
	union {
		struct symbol	*same_symbol;
		struct symbol	*next_subobject;
	};

	struct symbol_op *op;

	union {
		struct /* NS_MACRO */ {
			struct token *expansion;
			struct token *arglist;
			struct scope *used_in;
			void (*expand_simple)(struct token *);
			bool (*expand)(struct token *, struct arg *args);
		};
		struct /* NS_PREPROCESSOR */ {
			int (*handler)(struct stream *, struct token **, struct token *);
			int normal;
		};
		struct /* NS_LABEL */ {
			struct scope *label_scope;
			struct position label_pos;
			unsigned long label_modifiers;
		};
		struct /* NS_BLOCK_EXTERN */ {
			struct symbol *block_extern;
		};
		struct /* NS_SYMBOL */ {
			unsigned long	offset;
			int		bit_size;
			int bitint_width;
			int init_cost;
			unsigned int explicit_alignment;
			unsigned int typedef_alignment;
			unsigned int examined_gen;
			unsigned int evaluated_tag_gen;
			unsigned int defined_gen;
			unsigned int probe_clean_tag_gen;
			struct symbol_extra *extra;
			unsigned int bit_offset : 8;
			unsigned int bogus_linear : 1;
			unsigned int variadic : 1;
			unsigned int initialized : 1;
			unsigned int examined : 1;
			unsigned int needs_reexam : 1;
			unsigned int layout_frozen : 1;
			unsigned int uneval_decl : 1;
			unsigned int eval_dup_checked : 1;
			unsigned int suppressed_eval_warn : 1;
			unsigned int suppressed_eval_err : 1;
			unsigned int cl_emitted_warn : 1;
			unsigned int cl_emitted_err : 1;
			unsigned int cl_emitted_type_err : 1;
			unsigned int inline_clone : 1;
			unsigned int inline_arg : 1;
			unsigned int examined_once : 1;
			unsigned int flex_array_warned : 1;
			unsigned int vla_warned : 1;
			unsigned int array_bitwise_warned : 1;
			unsigned int suppressed_type_warn : 1;
			unsigned int nested_flex_warn_pending : 1;
			unsigned int vla_warn_pending : 1;
			unsigned int array_bitwise_warn_pending : 1;
			unsigned int array_flex_warn_pending : 1;
			unsigned int bitfield_warn_pending : 1;
			unsigned int typeof_bitfield_warn_pending : 1;
			unsigned int ptr_cl_pointee : 1;
			unsigned int array_size_vla : 1;
			unsigned int vla_sizing : 1;
			unsigned int array_size_probed : 1;
			unsigned int array_size_probed_error : 1;
			unsigned int reexam_visited : 1;
			unsigned int expanding : 1;
			unsigned int init_expanded : 2;
			unsigned int init_has_wide_cast : 1;
			unsigned int evaluated : 1;
			unsigned int has_flex_array : 1;
			unsigned int string : 1;
			unsigned int designated_init : 1;
			unsigned int forced_arg : 1;
			unsigned int accessed : 1;
			unsigned int builtin : 1;
			unsigned int torename : 1;
			unsigned int packed : 1;
			unsigned int transparent_union : 1;
			unsigned int fixed_type : 1;
			unsigned int enum_bitwise : 1;
			unsigned int enum_mix_bitwise : 1;
			unsigned int enum_tag_restrict : 1;
			unsigned int tu_collapsed_restrict : 1;
			unsigned int preamble_tag_clone : 1;
			unsigned int reuninline_tag_changed : 1;
			unsigned int explicit_typedef : 1;
			unsigned int has_alignas : 1;
			unsigned int kr_args : 1;
			unsigned int no_proto : 1;
			unsigned int is_param : 1;
			unsigned int context_dependent : 1;
			unsigned int underspecified : 1;
			unsigned int c23_auto : 1;
			unsigned int has_mode : 1;
			unsigned int has_aligned : 1;
			unsigned int is_member : 1;
			unsigned int explicit_extern : 1;
			unsigned int extern_def : 1;
			unsigned int preamble_extern_emitted : 1;
			unsigned int typeof_resolved : 1;
			unsigned int typeof_unqual_resolved : 1;
			unsigned int typeof_resolving : 1;
			unsigned int for_loop_decl : 1;
			unsigned int deferred_typeof_check : 1;
			unsigned int live_file_decl : 1;
			unsigned int deferred_dup_done : 1;
			unsigned int had_deferred_f : 1;
			unsigned int deferred_f_was_fn : 1;
			unsigned int typedef_align_locked : 1;
			unsigned int raw_type_err_suppressed : 1;
			unsigned int typedef_user_chain : 1;
			int		rank:3;	// arithmetic's rank
			struct expression *array_size;
			struct ctype ctype;
			struct symbol_list *arguments;
			struct statement *stmt;
			struct symbol_list *symbol_list;
			struct statement *inline_stmt;
			struct symbol_list *inline_symbol_list;
			struct expression *initializer;
			unsigned int probe_init_gen;
			unsigned int probe_unexam_gen;
			struct symbol *definition;
		};
	};
	union /* backend */ {
		struct basic_block *bb_target;	/* label */
		void *aux;			/* Auxiliary info, e.g. backend information */
		struct {
			char kind;		/* used by ctags & dissect */
			unsigned char visited:1;
			unsigned char inspected:1;
			unsigned char reported:1;
		};
	};
	pseudo_t pseudo;
	struct cleanup_scope *cleanup_scope;
};

extern struct symbol_extra *sym_ensure_extra(struct symbol *sym);
extern void sym_copy_extra(struct symbol *dst, const struct symbol *src);
extern unsigned int sym_next_label_gen(void);

static inline void sym_copy(struct symbol *dst, const struct symbol *src)
{
	*dst = *src;
	sym_copy_extra(dst, src);
}

#define sym_extra_get(sym, field) ({					\
	const struct symbol *__s_get = (sym);				\
	__s_get->extra ? __s_get->extra->field :			\
		(__typeof__(__s_get->extra->field))0;			\
})

#define sym_extra_set(sym, field, val) do {				\
	struct symbol *__s_set = (sym);					\
	__typeof__(__s_set->extra->field) __v_set = (val);		\
	if (__v_set || __s_set->extra)					\
		sym_ensure_extra(__s_set)->field = __v_set;		\
} while (0)

#define sym_extra_or(sym, field, val) do {				\
	struct symbol *__s_or = (sym);					\
	__typeof__(__s_or->extra->field) __v_or = (val);		\
	if (__v_or)							\
		sym_ensure_extra(__s_or)->field |= __v_or;		\
} while (0)

static inline struct range sym_get_range(const struct symbol *sym)
{
	return sym->extra ? sym->extra->range : (struct range){ 0 };
}

static inline void sym_set_range(struct symbol *sym, struct range r)
{
	if (r.neg || r.pos || sym->extra)
		sym_ensure_extra(sym)->range = r;
}

/* Modifiers */
#define MOD_AUTO		0x00000001
#define MOD_REGISTER		0x00000002
#define MOD_STATIC		0x00000004
#define MOD_EXTERN		0x00000008
#define MOD_TOPLEVEL		0x00000010	// scoping..
#define MOD_TLS			0x00000020
#define MOD_ASM_GOTO		MOD_TLS		// never used together
#define MOD_INLINE		0x00000040

#define MOD_ASSIGNED		0x00000080
#define MOD_ADDRESSABLE		0x00000100

#define MOD_CONST		0x00000200
#define MOD_VOLATILE		0x00000400
#define MOD_RESTRICT		0x00000800
#define MOD_ATOMIC		0x00001000

#define MOD_SIGNED		0x00002000
#define MOD_UNSIGNED		0x00004000
#define MOD_EXPLICITLY_SIGNED	0x00008000

#define MOD_GNU_INLINE		0x00010000
#define MOD_USERTYPE		0x00020000
#define MOD_CONSTEXPR 0x00040000
#define MOD_BITINT 0x00080000
#define MOD_WEAK		0x00100000
#define MOD_ALIGNED		0x00200000

#define MOD_UNUSED		0x00400000
#define MOD_SAFE		0x00800000	// non-null/non-trapping pointer
#define MOD_PURE		0x01000000
#define MOD_BITWISE		0x02000000
#define MOD_NOCAST		0x04000000
#define MOD_NODEREF		0x08000000
#define MOD_NORETURN		0x10000000
#define MOD_EXT_VISIBLE		0x20000000
#define MOD_NONSTRING		0x40000000
#define MOD_FCONST		0x80000000UL


#define MOD_ACCESS	(MOD_ASSIGNED | MOD_ADDRESSABLE)
#define MOD_NONLOCAL	(MOD_EXTERN | MOD_TOPLEVEL)
#define MOD_STORAGE	(MOD_AUTO | MOD_REGISTER | MOD_STATIC | MOD_EXTERN | MOD_INLINE | MOD_TOPLEVEL)
#define MOD_ESIGNED	(MOD_SIGNED | MOD_EXPLICITLY_SIGNED)
#define MOD_SIGNEDNESS	(MOD_SIGNED | MOD_UNSIGNED | MOD_EXPLICITLY_SIGNED)
#define MOD_SPECIFIER (MOD_SIGNEDNESS | MOD_BITINT)
#define MOD_IGNORE	(MOD_STORAGE | MOD_ACCESS | MOD_USERTYPE | MOD_EXPLICITLY_SIGNED | MOD_EXT_VISIBLE | MOD_UNUSED | MOD_GNU_INLINE | MOD_WEAK | MOD_ALIGNED | MOD_NONSTRING | MOD_CONSTEXPR)
#define MOD_QUALIFIER	(MOD_CONST | MOD_VOLATILE | MOD_RESTRICT)
/* modifiers for function attributes */
#define MOD_FUN_ATTR	(MOD_PURE|MOD_NORETURN|MOD_FCONST)
#define MOD_PTRINHERIT	(MOD_QUALIFIER | MOD_ATOMIC | MOD_NODEREF | MOD_FUN_ATTR | MOD_NOCAST)
/* modifiers preserved by typeof() operator */
#define MOD_TYPEOF	(MOD_QUALIFIER | MOD_ATOMIC | MOD_NOCAST | MOD_SPECIFIER)
/* like cvr-qualifiers but 'reversed' (OK: source <= target) */
#define MOD_REV_QUAL	(MOD_PURE|MOD_NORETURN|MOD_FCONST)
/* do not warn when these are duplicated */
#define MOD_DUP_OK	(MOD_UNUSED|MOD_GNU_INLINE|MOD_WEAK|MOD_ALIGNED|MOD_USERTYPE|MOD_NONSTRING|MOD_FUN_ATTR)
/* must be part of the declared symbol, not its type */
#define MOD_DECLARE                                                         \
	(MOD_STORAGE | MOD_INLINE | MOD_TLS | MOD_GNU_INLINE | MOD_UNUSED | \
	 MOD_PURE | MOD_NORETURN | MOD_FCONST | MOD_EXT_VISIBLE |           \
	 MOD_CONSTEXPR | MOD_WEAK | MOD_ALIGNED | MOD_NONSTRING)

/* Current parsing/evaluation function */
extern struct symbol *current_fn;

/* Abstract types */
extern struct symbol	int_type,
			fp_type;

/* C types */
extern struct symbol	bool_ctype, void_ctype, type_ctype,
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
extern struct symbol	autotype_ctype;
extern struct symbol	schar_ptr_ctype, short_ptr_ctype;
extern struct symbol	int_ptr_ctype, uint_ptr_ctype;
extern struct symbol	long_ptr_ctype, ulong_ptr_ctype;
extern struct symbol	llong_ptr_ctype, ullong_ptr_ctype;
extern struct symbol	size_t_ptr_ctype, intmax_ptr_ctype, ptrdiff_ptr_ctype;
extern struct symbol	float32_ctype, float32x_ctype;
extern struct symbol	float64_ctype, float64x_ctype;
extern struct symbol	float128_ctype;
extern struct symbol	const_void_ctype, const_char_ctype;
extern struct symbol	const_ptr_ctype, const_string_ctype;
extern struct symbol	const_wchar_ctype, const_wstring_ctype;
extern struct symbol	volatile_void_ctype, volatile_ptr_ctype;
extern struct symbol	const_volatile_void_ctype, const_volatile_ptr_ctype;
extern struct symbol	volatile_bool_ctype, volatile_bool_ptr_ctype;

/* Special internal symbols */
extern struct symbol	zero_int;

#define __IDENT(n,str,res) \
	extern struct ident n
#include "ident-list.h"


extern struct symbol_list *translation_unit_used_list;
extern struct symbol_list *translation_unit_replayed_list;
extern bool deferring_duplicate_checks;

struct access_frame {
	struct symbol_list *saved_syms;
	unsigned int saved_depth;
	bool active;
	bool save_on_sym;
};

extern void record_access_frames(struct symbol *sym);
extern void record_call_frames(struct symbol *sym);
extern void replay_called_symbol(struct symbol *sym);
extern void track_preamble_static_access(struct symbol *sym, bool replay);
extern void push_eval_access_frame(struct access_frame *frame,
				   const struct symbol *sym);
extern void pop_eval_access_frame(struct access_frame *frame,
				  struct symbol *sym);
extern void push_eval_call_frame(struct access_frame *frame,
				 const struct symbol *sym);
extern void pop_eval_call_frame(struct access_frame *frame,
				struct symbol *sym);
struct access_frame_state {
	struct access_frame eval;
	struct access_frame call;
	struct access_frame type;
};

extern void isolate_access_frames(struct access_frame_state *state);
extern void restore_access_frames(const struct access_frame_state *state);

static inline void clear_suppressed_type_warnings(struct symbol *sym)
{
	sym->suppressed_type_warn = 0;
	sym->nested_flex_warn_pending = 0;
	sym->vla_warn_pending = 0;
	sym->array_bitwise_warn_pending = 0;
	sym->array_flex_warn_pending = 0;
	sym->bitfield_warn_pending = 0;
	sym->typeof_bitfield_warn_pending = 0;
	sym->raw_type_err_suppressed = 0;
	sym_extra_set(sym, raw_type_expr, NULL);
	sym_extra_set(sym, typeof_warn_src, NULL);
}

/*
 * Stream numbers are assigned in increasing order. Hence, a stream number
 * tells whether a symbol has been declared in the preamble (builtins and
 * files included with -include), in an earlier translation unit or in the
 * current translation unit.
 */
extern int first_file_stream;	/* first stream that follows the preamble */
extern int tu_first_stream;	/* first stream of the current translation unit */

static inline bool in_preamble(const struct symbol *sym)
{
	return sym->pos.stream < first_file_stream;
}

static inline bool in_earlier_translation_unit(const struct symbol *sym)
{
	return sym->pos.stream >= first_file_stream &&
	       sym->pos.stream < tu_first_stream;
}

/*
 * Stack-allocated chain of the struct or union types that a recursive walker
 * is currently visiting. Invalid self-containing types (e.g. an anonymous
 * member of the enclosing struct type) make such walkers recurse forever;
 * sym_visit_active() lets them detect and break these cycles.
 */
struct sym_visit_frame {
	const struct symbol *sym;
	const struct sym_visit_frame *prev;
};

static inline bool sym_visit_active(const struct sym_visit_frame *f,
				    const struct symbol *sym)
{
	for (; f; f = f->prev) {
		if (f->sym == sym)
			return true;
	}
	return false;
}

/* Open-addressed visited-symbol set for DAG/cycle traversals. */
struct sym_visit_set {
	struct symbol **slots;
	struct symbol *inline_buf[64];
	unsigned int cap;
	unsigned int count;
};

extern void sym_visit_init(struct sym_visit_set *set);
extern void sym_visit_free(struct sym_visit_set *set);
extern bool sym_visit_insert(struct sym_visit_set *set, struct symbol *sym);

extern void access_symbol(struct symbol *);

extern const char * type_difference(struct ctype *c1, struct ctype *c2,
	unsigned long mod1, unsigned long mod2);

extern struct symbol *lookup_symbol(struct ident *, enum namespace);
extern struct symbol *create_symbol(int stream, const char *name, int type, int namespace);
extern void init_symbols(void);
extern void init_builtins(int stream);
extern void init_linearized_builtins(int stream);
extern void init_ctype(void);
extern struct symbol *alloc_symbol(struct position, int type);
extern void show_type(struct symbol *);
extern const char *modifier_name(unsigned long mod);
extern const char *modifier_string(unsigned long mod);
extern void show_symbol(struct symbol *);
extern int show_symbol_expr_init(struct symbol *sym);
extern void show_type_list(struct symbol *);
extern void show_symbol_list(struct symbol_list *);
extern void add_symbol(struct symbol_list **, struct symbol *);
extern struct symbol_list *dup_symbol_list(struct symbol_list *);
extern void bind_symbol(struct symbol *, struct ident *, enum namespace);
extern void bind_symbol_with_scope(struct symbol *, struct ident *, enum namespace, struct scope *);

extern struct symbol *strip_array_qualifiers(struct symbol *);
extern struct symbol *examine_symbol_type(struct symbol *);
extern bool has_deferred_typeof_restrict(struct symbol *s, int depth);
extern int type_uses_tu_undef_enum_kind(struct symbol *s, int depth);
extern bool type_uses_tu_undef_enum(struct symbol *s, int depth);
extern struct symbol *typeof_unwrap_target(struct symbol *type);
extern bool typeof_reaches_resolving(struct symbol *sym, int depth);
extern unsigned int tag_def_gen;
extern unsigned int preamble_tag_def_gen;
extern void bump_tag_def_gen(void);
extern void unfreeze_tu_layouts(void);
extern void freeze_aggregate_layout(struct symbol *sym, unsigned int tu_gen);
extern bool sym_needs_reexam(struct symbol *sym);
extern bool sym_will_reexamine(const struct symbol *sym);
extern bool expr_has_reexam_type(struct expression *expr);
extern struct symbol_list **sizeof_vla_defer_list;
extern void finish_sizeof_vla_bitwise(struct symbol_list **list,
				      struct symbol *handled_vla,
				      bool handled_unsuppressed,
				      struct symbol_list **outer_list);

static inline bool cast_may_be_union(struct symbol *sym)
{
	struct symbol *base = sym;

	if (!sym || (sym->type != SYM_NODE && sym->type != SYM_TYPEOF &&
		     sym->type != SYM_TYPEOF_UNQUAL))
		return false;
	while (base && base->type == SYM_NODE)
		base = base->ctype.base_type;
	return base && (base->type == SYM_UNION ||
			base->type == SYM_TYPEOF ||
			base->type == SYM_TYPEOF_UNQUAL);
}
extern struct symbol *examine_pointer_target(struct symbol *);
extern struct symbol *get_enum_base_type(struct range range, int packed);
extern const char *show_as(struct ident *as);
extern const char *show_typename(struct symbol *sym);
extern const char *builtin_typename(struct symbol *sym);
extern const char *builtin_type_suffix(struct symbol *sym);
extern const char *builtin_ctypename(struct ctype *ctype);
extern const char* get_type_name(enum type type);

extern void debug_symbol(struct symbol *);
extern void merge_type(struct symbol *sym, struct symbol *base_type);
extern void check_declaration(struct symbol *sym);
extern void add_pending_block_extern(struct symbol *sym);
extern bool has_pending_block_extern(const struct symbol *sym);
extern bool same_block_extern_sym(const struct symbol *a,
				  const struct symbol *b);
extern void update_block_extern_clone(struct symbol *sym);
extern void set_block_extern_definition(struct symbol *decl);
extern struct symbol *current_tu_definition(struct symbol *sym);
extern bool should_bind_in_file_scope(struct symbol *decl);
extern void check_duplicates(struct symbol *sym);
extern void defer_check_duplicates(struct symbol *sym);
extern void clear_deferred_duplicate_checks(void);
extern void queue_promoted_inline_def(struct symbol *sym);
extern void clear_promoted_inline_defs(void);
extern void run_deferred_typedef_checks(void);
extern void run_deferred_duplicate_checks(void);

static inline int valid_type(const struct symbol *ctype)
{
	return ctype && ctype != &bad_ctype;
}

static inline bool node_allows_reduced_align(const struct symbol *sym)
{
	return sym->packed ||
	       (sym->has_aligned && !sym->is_member && !sym->has_alignas);
}

static inline unsigned int node_typedef_alignment(const struct symbol *sym)
{
	if (node_allows_reduced_align(sym))
		return sym->explicit_alignment;
	return sym->explicit_alignment > sym->typedef_alignment ?
	       sym->explicit_alignment : sym->typedef_alignment;
}

static inline unsigned int node_specifier_typedef_alignment(const struct symbol *sym)
{
	if (sym->packed)
		return sym->explicit_alignment;
	return sym->ctype.alignment ? : node_typedef_alignment(sym);
}

static inline unsigned int node_init_alignment(const struct symbol *sym)
{
	if (sym->packed)
		return sym->explicit_alignment ? : 1;
	return node_typedef_alignment(sym);
}

static inline unsigned int
node_resolved_typedef_alignment(const struct symbol *sym)
{
	return sym->typeof_resolved ?
	       node_typedef_alignment(sym) : sym->typedef_alignment;
}

static inline void propagate_typedef_alignment(struct symbol *sym,
					       unsigned int node_align)
{
	if (!node_align || sym->typedef_align_locked)
		return;
	if (!node_allows_reduced_align(sym) &&
	    node_align > sym->ctype.alignment)
		sym->ctype.alignment = node_align;
	if (node_align > sym->typedef_alignment)
		sym->typedef_alignment = node_align;
}

static inline void inherit_target_typedef_alignment(struct symbol *dst,
						  const struct symbol *target,
						  unsigned int td_align,
						  bool td_locked)
{
	if (td_align && target &&
	    target->type != SYM_ARRAY && target->type != SYM_FN &&
	    !dst->typedef_align_locked &&
	    td_align > dst->typedef_alignment) {
		dst->typedef_alignment = td_align;
		if (td_locked)
			dst->typedef_align_locked = 1;
	}
}

static inline void set_node_typedef_alignment(struct symbol *node,
					      unsigned int td_align)
{
	node->typedef_alignment = td_align;
	node->ctype.alignment = td_align;
	node->ctype.modifiers |= MOD_ALIGNED;
}

static inline unsigned long sym_access_align(const struct symbol *ctype)
{
	unsigned long align = 0;
	bool packed = false;
	const struct symbol *s;

	if (!ctype)
		return 0;
	for (s = ctype; s; s = s->ctype.base_type) {
		if (s->packed)
			packed = true;
		if (!align && s->ctype.alignment > 0)
			align = s->ctype.alignment;
		if (s->type != SYM_NODE && s->type != SYM_RESTRICT &&
		    s->type != SYM_FOULED && s->type != SYM_ENUM)
			break;
	}
	if (packed && !ctype->explicit_alignment)
		return 1;
	return align;
}

static inline unsigned long clamp_align_by_offset(unsigned long align,
						  unsigned long long off)
{
	while (align > 1 && off && (off & (align - 1)))
		align >>= 1;
	return align;
}

static inline unsigned int min_nonzero_align(unsigned long a, unsigned long b)
{
	return (unsigned int)((b && (!a || b < a)) ? b : a);
}

static inline unsigned int ptr_target_access_align(const struct symbol *ptr,
						   const struct symbol *target)
{
	unsigned long align = sym_access_align(target);

	if (target)
		align = min_nonzero_align(align, sym_extra_get(target, container_align));
	align = min_nonzero_align(align, ptr->typedef_alignment);
	return min_nonzero_align(align, sym_extra_get(ptr, container_align));
}

static inline bool decl_has_explicit_alignment(const struct symbol *p)
{
	const struct symbol *s;

	for (s = p; s; s = s->ctype.base_type) {
		if (s->explicit_alignment || s->typedef_alignment ||
		    s->has_aligned || s->has_alignas)
			return true;
		if (s->type != SYM_NODE && s->type != SYM_ARRAY)
			break;
	}
	return false;
}

static inline struct symbol *unwrap_examined_typeof_fn_target(struct symbol *target)
{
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
	return target;
}

static inline void set_decayed_array_ptr_align(struct symbol *ptr,
					       const struct symbol *node,
					       const struct symbol *array)
{
	unsigned long arr_align = sym_access_align(array);
	unsigned long elem_align;

	if (array)
		arr_align = min_nonzero_align(arr_align, sym_extra_get(array, container_align));
	if (node && node->type == SYM_NODE) {
		unsigned long nalign = min_nonzero_align(sym_access_align(node),
							 sym_extra_get(node, container_align));

		arr_align = min_nonzero_align(arr_align, nalign);
	}
	if (!arr_align || !array || !array->ctype.base_type)
		return;
	elem_align = sym_access_align(array->ctype.base_type);
	if (arr_align < elem_align)
		sym_extra_set(ptr, container_align, (unsigned int)arr_align);
}

static inline void apply_array_align_overrides(struct symbol *arr,
					       const struct symbol *sym)
{
	if (!sym)
		return;
	if (sym->has_aligned) {
		arr->has_aligned = 1;
		arr->explicit_alignment = sym->explicit_alignment;
	}
	if (sym->has_alignas) {
		arr->has_alignas = 1;
		if (sym->explicit_alignment > arr->explicit_alignment)
			arr->explicit_alignment = sym->explicit_alignment;
	}
	if (sym->packed) {
		unsigned int align = sym->explicit_alignment ?:
				     sym->typedef_alignment;

		arr->packed = 1;
		if (align && (!sym->has_aligned || align > arr->explicit_alignment))
			arr->explicit_alignment = align;
	} else if (!sym->has_aligned && !sym->has_alignas) {
		unsigned int align = sym->explicit_alignment ?:
				     sym->typedef_alignment;

		if (sym->typedef_align_locked && align) {
			arr->has_aligned = 1;
			arr->explicit_alignment = align;
		} else if (align > arr->explicit_alignment) {
			arr->explicit_alignment = align;
		}
	}
	if (sym->typedef_align_locked)
		arr->typedef_align_locked = 1;
}

static inline struct symbol *get_base_type(const struct symbol *sym)
{
	return examine_symbol_type(sym->ctype.base_type);
}

///
// test if type is an integer type
//
// @return: ``1`` for plain integer type, enums & bitfields
//	but ``0`` for bitwise types!
static inline bool is_deferred_typeof(const struct symbol *s)
{
	while (s) {
		if (s->type == SYM_TYPEOF || s->type == SYM_TYPEOF_UNQUAL ||
		    s->typeof_resolved)
			return true;
		if (s->type != SYM_NODE)
			return false;
		s = s->ctype.base_type;
	}
	return false;
}

static inline bool has_deferred_typeof_param_vis(struct symbol *s,
						 struct sym_visit_set *vis,
						 int depth)
{
	struct symbol *arg;

	if (!s || depth > 32)
		return false;
	while (s) {
		if (s->type == SYM_TYPEOF || s->type == SYM_TYPEOF_UNQUAL ||
		    s->typeof_resolved || sym_extra_get(s, typeof_warn_src))
			return true;
		if (s->type == SYM_FN) {
			if (!sym_visit_insert(vis, s))
				return false;
			if (has_deferred_typeof_param_vis(s->ctype.base_type,
							  vis, depth + 1))
				return true;
			FOR_EACH_PTR(s->arguments, arg) {
				if (has_deferred_typeof_param_vis(arg, vis,
								  depth + 1))
					return true;
			} END_FOR_EACH_PTR(arg);
			return false;
		}
		if (s->type != SYM_NODE && s->type != SYM_RESTRICT &&
		    s->type != SYM_PTR && s->type != SYM_ARRAY)
			return false;
		s = s->ctype.base_type;
	}
	return false;
}

static inline bool has_deferred_typeof_param(struct symbol *s)
{
	struct sym_visit_set vis;
	bool res;

	sym_visit_init(&vis);
	res = has_deferred_typeof_param_vis(s, &vis, 0);
	sym_visit_free(&vis);
	return res;
}

static inline int is_int_type(const struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	if (type->type == SYM_ENUM)
		type = type->ctype.base_type;
	return type->type == SYM_BITFIELD ||
	       type->ctype.base_type == &int_type;
}

static inline int is_enum_type(const struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	return (type->type == SYM_ENUM);
}

static inline int is_signed_type(struct symbol *sym)
{
	if (sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	if (sym->type == SYM_PTR)
		return 0;
	return !(sym->ctype.modifiers & MOD_UNSIGNED);
}

static inline int is_bitint_type(const struct symbol *sym)
{
	while (sym && (sym->type == SYM_NODE || sym->type == SYM_RESTRICT ||
		       sym->type == SYM_BITFIELD))
		sym = sym->ctype.base_type;
	return sym && (sym->ctype.modifiers & MOD_BITINT);
}

static inline int effective_int_width(const struct symbol *type)
{
	if (!type)
		return 0;
	while (type->type == SYM_NODE || type->type == SYM_RESTRICT ||
	       (type->type == SYM_ENUM && type->ctype.base_type)) {
		type = type->ctype.base_type;
		if (!type)
			return 0;
	}
	if ((type->ctype.modifiers & MOD_BITINT) && type->bitint_width > 0)
		return type->bitint_width;
	return type->bit_size;
}

extern struct symbol *get_bitint_type(int width, int is_signed);

static inline int is_type_type(struct symbol *type)
{
	return type == &type_ctype;
}

static inline struct symbol *canonical_int_type(struct symbol *sym)
{
	if (sym == &sshort_ctype)
		return &short_ctype;
	if (sym == &sint_ctype)
		return &int_ctype;
	if (sym == &slong_ctype)
		return &long_ctype;
	if (sym == &sllong_ctype)
		return &llong_ctype;
	if (sym == &sint128_ctype)
		return &int128_ctype;
	return sym;
}

static inline int is_ptr_type(struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	return type->type == SYM_PTR || type->type == SYM_ARRAY || type->type == SYM_FN;
}

static inline int is_func_type(struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	return type->type == SYM_FN;
}

static inline struct symbol *cbase_type(struct symbol *sym)
{
	while (sym && sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	return sym;
}

static inline int is_array_type(struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	return type->type == SYM_ARRAY;
}

static inline int is_struct_type(struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	return type->type == SYM_STRUCT;
}

static inline int is_union_type(struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	return type->type == SYM_UNION;
}

static inline int is_float_type(struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	return type->ctype.base_type == &fp_type;
}

static inline struct symbol *kr_promoted_param_type_ex(const struct symbol *sym,
						       bool unwrap_restrict)
{
	while (sym && (sym->type == SYM_NODE ||
		       (unwrap_restrict && sym->type == SYM_RESTRICT)))
		sym = sym->ctype.base_type;
	if (sym && sym->type == SYM_ENUM) {
		sym = sym->ctype.base_type;
		while (sym && (sym->type == SYM_NODE ||
			       (unwrap_restrict && sym->type == SYM_RESTRICT)))
			sym = sym->ctype.base_type;
	}
	if (sym == &float_ctype)
		return &double_ctype;
	if (sym == &bool_ctype ||
	    (sym && sym->ctype.base_type == &int_type &&
	     !(sym->ctype.modifiers & MOD_BITINT) &&
	     sym->bit_size > 0 && sym->bit_size < bits_in_int))
		return &int_ctype;
	return NULL;
}

static inline struct symbol *kr_promoted_param_type(const struct symbol *sym)
{
	return kr_promoted_param_type_ex(sym, false);
}

static inline struct symbol *kr_promoted_param_type_abi(const struct symbol *sym)
{
	return kr_promoted_param_type_ex(sym, true);
}

static inline struct symbol *integer_promotion(struct symbol *type)
{
	unsigned long mod;
	int width;

	while (type->type == SYM_NODE)
		type = type->ctype.base_type;
	mod = type->ctype.modifiers;
	width = type->bit_size;

	/*
	 * Bitfields always promote to the base type,
	 * even if the bitfield might be bigger than
	 * an "int".
	 */
	if (type->type == SYM_BITFIELD) {
		type = type->ctype.base_type;
		while (type->type == SYM_NODE)
			type = type->ctype.base_type;
		mod = type->ctype.modifiers;
	}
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

static inline int is_byte_type(struct symbol *type)
{
	return type->bit_size == bits_in_char && type->type != SYM_BITFIELD &&
	       !is_bitint_type(type);
}

static inline int is_wchar_type(struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	return type == wchar_ctype;
}

static inline int is_void_type(struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	return type == &void_ctype;
}

static inline int is_bool_type(struct symbol *type)
{
	while (type && (type->type == SYM_NODE || type->type == SYM_ENUM ||
			type->type == SYM_BITFIELD))
		type = type->ctype.base_type;
	return type == &bool_ctype;
}

static inline int is_bool_underlying_type(const struct symbol *type)
{
	int depth = 0;

	while (type && depth++ < 64 &&
	       (type->type == SYM_NODE || type->type == SYM_ENUM ||
		type->type == SYM_BITFIELD || type->type == SYM_RESTRICT))
		type = type->ctype.base_type;
	return type == &bool_ctype;
}

static inline int is_nullptr_type(const struct symbol *type)
{
	if (type && type->type == SYM_NODE)
		type = type->ctype.base_type;
	return type == &nullptr_ctype;
}

static inline int is_scalar_type(struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	switch (type->type) {
	case SYM_ENUM:
	case SYM_BITFIELD:
	case SYM_PTR:
	case SYM_RESTRICT:	// OK, always integer types
	case SYM_FOULED:	// idem
		return 1;
	default:
		break;
	}
	if (type->ctype.base_type == &int_type)
		return 1;
	if (type->ctype.base_type == &fp_type)
		return 1;
	if (type == &nullptr_ctype)
		return 1;
	return 0;
}

/// return true for integer & pointer types
static inline bool is_integral_type(struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	switch (type->type) {
	case SYM_ENUM:
	case SYM_PTR:
	case SYM_RESTRICT:	// OK, always integer types
	case SYM_FOULED:	// idem
		return 1;
	default:
		break;
	}
	if (type->ctype.base_type == &int_type)
		return 1;
	if (type == &nullptr_ctype)
		return 1;
	return 0;
}

static inline int is_function(struct symbol *type)
{
	return type && type->type == SYM_FN;
}

extern bool is_function_type_decl(const struct symbol *sym);

static inline int is_extern_inline(struct symbol *sym)
{
	return (sym->ctype.modifiers & MOD_EXTERN) &&
		(sym->ctype.modifiers & MOD_INLINE) &&
		!(sym->ctype.modifiers & MOD_STATIC) &&
		is_function_type_decl(sym);
}

static inline bool is_gnu_inline_extern_def(const struct symbol *sym)
{
	return (sym->ctype.modifiers &
		(MOD_TOPLEVEL | MOD_INLINE | MOD_GNU_INLINE)) ==
		(MOD_TOPLEVEL | MOD_INLINE | MOD_GNU_INLINE) &&
		!(sym->ctype.modifiers & MOD_STATIC) &&
		!sym->explicit_extern &&
		is_function_type_decl(sym);
}

static inline bool is_inline_only_def(struct symbol *sym)
{
	return is_extern_inline(sym) && !sym->extern_def &&
	       !is_gnu_inline_extern_def(sym);
}

static inline bool sym_has_init_or_body(const struct symbol *sym)
{
	return sym &&
	       (sym->initializer ||
		(sym->ctype.base_type &&
		 sym->ctype.base_type->type == SYM_FN &&
		 (sym->ctype.base_type->stmt ||
		  sym->ctype.base_type->inline_stmt)));
}

extern bool is_current_tu_promoted_extern_def(const struct symbol *sym);
extern bool is_inline_only_in_current_tu(struct symbol *sym);

static inline int has_flexible_array(struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	return type->has_flex_array;
}

static inline int get_sym_type(struct symbol *type)
{
	if (type->type == SYM_NODE)
		type = type->ctype.base_type;
	if (type->type == SYM_ENUM)
		type = type->ctype.base_type;
	return type->type;
}

static inline bool is_fn_sym(struct symbol *sym)
{
	while (sym && sym->type == SYM_NODE)
		sym = sym->ctype.base_type;
	return sym && sym->type == SYM_FN;
}

static inline bool in_decl_chain(const struct symbol *head,
				 const struct symbol *target)
{
	const struct symbol *p;

	for (p = head; p; p = p->same_symbol)
		if (p == target)
			return true;
	return false;
}

static inline long long extend_value(long long val, struct symbol *ctype)
{
	int is_signed = !(ctype->ctype.modifiers & MOD_UNSIGNED);
	int size = effective_int_width(ctype);

	if (size <= 0 || size > 64)
		return val;
	return bits_extend(val, (unsigned)size, is_signed);
}

static inline struct symbol *lookup_keyword(struct ident *ident, enum namespace ns)
{
	if (!ident->keyword)
		return NULL;
	return lookup_symbol(ident, ns);
}

#define is_restricted_type(type) (get_sym_type(type) == SYM_RESTRICT)
#define is_fouled_type(type) (get_sym_type(type) == SYM_FOULED)
#define is_bitfield_type(type)   (get_sym_type(type) == SYM_BITFIELD)

static inline bool is_int_or_restricted_type(struct symbol *type)
{
	return type && (is_int_type(type) || is_restricted_type(type) ||
			is_fouled_type(type));
}

void create_fouled(struct symbol *type);
struct symbol *get_lazy_fouled(struct symbol *type);
struct symbol *befoul(struct symbol *type);


extern struct ident bad_address_space;

static inline bool valid_as(struct ident *as)
{
	return as && as != &bad_address_space;
}

static inline void combine_address_space(struct position pos,
	struct ident **tas, struct ident *sas)
{
	struct ident *as;
	if (!sas)
		return;
	as = *tas;
	if (!as)
		*tas = sas;
	else if (as != sas) {
		if (as != &bad_address_space && sas != &bad_address_space)
			sparse_error(pos, "multiple address spaces given");
		*tas = &bad_address_space;
	}
}

/* Populate a SYM_PTR produced by array-to-pointer decay. */
static inline void init_decayed_array_ptr(struct symbol *ptr,
					  struct position pos,
					  const struct symbol *node,
					  struct symbol *array)
{
	ptr->ctype.base_type = array->ctype.base_type;
	combine_address_space(pos, &ptr->ctype.as, array->ctype.as);
	ptr->ctype.modifiers |= array->ctype.modifiers & MOD_PTRINHERIT;
	if (node && node->type == SYM_NODE) {
		combine_address_space(pos, &ptr->ctype.as, node->ctype.as);
		ptr->ctype.modifiers |= node->ctype.modifiers & MOD_PTRINHERIT;
	}
	ptr->bit_size = bits_in_pointer;
	ptr->ctype.alignment = pointer_alignment;
	inherit_target_typedef_alignment(ptr, array->ctype.base_type,
					 array->typedef_alignment,
					 array->typedef_align_locked);
	set_decayed_array_ptr_align(ptr, node, array);
}

static inline bool is_aggregate_type(struct symbol *ctype)
{
	if (!ctype)
		return false;
	if (ctype->type == SYM_NODE)
		ctype = ctype->ctype.base_type;
	return ctype && (ctype->type == SYM_STRUCT ||
			 ctype->type == SYM_UNION ||
			 ctype->type == SYM_ARRAY);
}

#endif /* SYMBOL_H */
