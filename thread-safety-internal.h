#ifndef THREAD_SAFETY_INTERNAL_H
#define THREAD_SAFETY_INTERNAL_H

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>

#include "expression.h"
#include "parse.h"
#include "symbol.h"
#include "diag.h"
#include "thread-safety.h"

static inline void *ts_xmalloc(size_t sz)
{
	void *p = malloc(sz);
	if (!p && sz)
		die("out of memory");
	return p;
}

static inline void *ts_xcalloc(size_t nmemb, size_t sz)
{
	void *p = calloc(nmemb, sz);
	if (!p && nmemb && sz)
		die("out of memory");
	return p;
}

static inline void *ts_xrealloc(void *ptr, size_t sz)
{
	void *p = realloc(ptr, sz);
	if (!p && sz)
		die("out of memory");
	return p;
}

static inline char *ts_xstrdup(const char *s)
{
	size_t len = strlen(s) + 1;
	char *p = ts_xmalloc(len);
	memcpy(p, s, len);
	return p;
}

extern struct symbol_list *ts_inline_fn_list;

/* ========================================================================
 * AST-level Control Flow Graph & Parent Map (thread-safety-cfg.c)
 * ======================================================================== */

enum ts_elem_kind {
	TS_ELEM_EXPR,
	TS_ELEM_DECL,
	TS_ELEM_STMT,
	TS_ELEM_CLEANUP,
};

struct ts_cfg_elem {
	enum ts_elem_kind kind;
	struct expression *expr;
	struct symbol *decl;
	struct statement *stmt;
};

enum ts_term_kind {
	TS_TERM_NONE = 0,
	TS_TERM_BRANCH,
	TS_TERM_SWITCH,
	TS_TERM_LOGICAL_AND,
	TS_TERM_LOGICAL_OR,
	TS_TERM_COND,
	TS_TERM_GOTO,
	TS_TERM_CONTINUE,
	TS_TERM_INDIRECT_GOTO,
};

struct ts_cfg_block {
	unsigned int id;
	struct ts_cfg_elem *elems;
	unsigned int nr_elems;
	unsigned int cap_elems;

	enum ts_term_kind term_kind;
	struct expression *term_cond;
	struct expression *term_expr;   /* enclosing &&, ||, or ?: expr if any */
	struct expression *term_logical; /* enclosing &&/|| when this block is its RHS leaf */
	struct statement *term_stmt;
	bool never_returns;

	struct ts_cfg_block **succs;
	struct statement **switch_cases; /* parallel to succs for TS_TERM_SWITCH */
	unsigned int nr_succs;
	unsigned int cap_succs;

	struct ts_cfg_block **preds;
	unsigned int nr_preds;
	unsigned int cap_preds;

	struct position entry_pos;
	struct position exit_pos;
	/* Used as entry_pos if the block has no elements nor terminator. */
	struct position fallback_pos;
	/* Loop transition block: keep it if it joins multiple paths. */
	bool loop_latch;
};

struct ts_parent_slot {
	const void *key;
	void *parent;
	bool parent_is_stmt;
};

struct ts_scope_slot {
	struct symbol *var;
	void *scope_node;       /* STMT_COMPOUND, STMT_ITERATOR, or EXPR_STATEMENT */
	bool scope_is_expr;
};

struct ts_logical_term_slot {
	struct expression *term_expr;
	unsigned int block_id;  /* block id, or UINT_MAX - 1 if duplicate */
};

struct ts_cfg {
	struct symbol *fn_sym;
	struct ts_cfg_block **blocks;
	unsigned int nr_blocks;
	unsigned int cap_blocks;
	struct ts_cfg_block *entry;
	struct ts_cfg_block *exit;
	bool depth_exceeded;

	struct ts_cfg_block **rpo;
	unsigned int nr_rpo;
	unsigned int *rpo_idx;

	/* Parent map (open-addressing hash table) */
	struct ts_parent_slot *pmap;
	unsigned int pmap_cap;
	unsigned int pmap_nr;

	/* Local variable enclosing scope map */
	struct ts_scope_slot *vscopes;
	unsigned int vscopes_nr;
	unsigned int vscopes_cap;

	/* Bitset / marker for unevaluated expressions */
	const void **uneval;
	unsigned int uneval_cap;
	unsigned int uneval_nr;

	/* Lazy index of TS_TERM_LOGICAL_AND/OR term_expr -> unique block id */
	struct ts_logical_term_slot *logical_terms;
	unsigned int logical_terms_cap;
	bool logical_terms_built;

	bool has_trylock_call;
};

struct expression *ts_unwrap_callee_expr(struct expression *fn);
struct ts_cfg *ts_cfg_build(struct symbol *fn_sym, struct statement *body);
void ts_cfg_free(struct ts_cfg *cfg);
void *ts_cfg_get_parent(const struct ts_cfg *cfg, const void *node, bool *is_stmt_out);
void *ts_cfg_get_var_scope(const struct ts_cfg *cfg, struct symbol *var, bool *is_expr_out);
bool ts_cfg_is_unevaluated(const struct ts_cfg *cfg, const void *node);
bool ts_is_unevaluated_builtin_call(struct expression *expr);
bool ts_is_builtin_expect_call(struct expression *expr);
bool ts_is_overflow_p_builtin_call(struct expression *expr);
bool ts_static_bool_value(struct expression *expr, bool *val_out);
void ts_collect_type_vla_exprs(struct symbol *type, bool include_top_vla,
			       struct expression_list **out);

/* ========================================================================
 * Canonical Capability Expression (TIL-like SExpr)
 * ======================================================================== */

enum ts_sexpr_kind {
	TS_SE_LIT_VAR,       /* Named declaration (global, local, param, func) */
	TS_SE_PROJECT,       /* Member access: rec.field or rec->field */
	TS_SE_ARRAY_INDEX,   /* base[index] */
	TS_SE_CALL,          /* fn(args...) */
	TS_SE_UNOP,          /* !, -, ~ */
	TS_SE_BINOP,         /* +, -, &&, ||, etc. */
	TS_SE_CAST,          /* (type)sub (used for array decay / objToPtr) */
	TS_SE_COND,          /* cond ? t : f */
	TS_SE_LIT_INT,       /* Integer constant */
	TS_SE_LIT_STR,       /* String literal */
	TS_SE_WILDCARD,      /* Unknown/unresolved part (partial match) */
	TS_SE_UNIVERSAL,     /* "*" universal lock */
	TS_SE_UNDEFINED,     /* Invalid / unresolvable expression */
};

struct ts_sexpr {
	enum ts_sexpr_kind kind;
	struct symbol *decl;          /* TS_SE_LIT_VAR, TS_SE_PROJECT (field) */
	struct symbol *parent_record; /* TS_SE_PROJECT enclosing record */
	struct expression *call_expr; /* TS_SE_CALL original AST call */
	const struct string *str;     /* TS_SE_LIT_STR */
	struct ts_sexpr *sub1;        /* base / unop / left / fn / cond */
	struct ts_sexpr *sub2;        /* index / right / true_arm */
	struct ts_sexpr *sub3;        /* false_arm */
	struct ts_sexpr **args;       /* TS_SE_CALL arguments */
	unsigned int nr_args;
	unsigned int def_id;          /* TS_SE_LIT_VAR canonical SSA def_id (0 = none/clobbered) */
	int op;                       /* TS_SE_UNOP, TS_SE_BINOP */
	struct ts_int ival;           /* TS_SE_LIT_INT */
	bool is_arrow;                /* TS_SE_PROJECT */
	bool is_qualified;            /* TS_SE_PROJECT: Owner::field */
	bool is_obj_to_ptr;           /* TS_SE_CAST: array decay */
};

struct ts_cap_expr {
	struct ts_sexpr *sexpr;
	const char *cap_kind; /* "mutex", "role", etc. */
	bool neg;             /* negative capability !mu */
	bool reentrant;       /* reentrant_capability */
};

/* ========================================================================
 * Lock / Fact Representation
 * ======================================================================== */

enum ts_lock_kind {
	TS_LK_SHARED = 0,
	TS_LK_EXCLUSIVE = 1,
	TS_LK_GENERIC = 2,
};

enum ts_access_kind {
	TS_AK_READ = 0,
	TS_AK_WRITTEN = 1,
};

enum ts_pok {
	TS_POK_VAR_ACCESS,
	TS_POK_VAR_DEREF,
	TS_POK_FUNC_CALL,
	TS_POK_PASS_PTR,
	TS_POK_PT_PASS_PTR,
	TS_POK_RETURN_PTR,
	TS_POK_PT_RETURN_PTR,
};

enum ts_lek {
	TS_LEK_LOCKED_SOME_PREDECESSORS,
	TS_LEK_LOCKED_SOME_LOOP_ITERATIONS,
	TS_LEK_LOCKED_AT_END_OF_FUNCTION,
	TS_LEK_NOT_LOCKED_AT_END_OF_FUNCTION,
};

enum ts_fact_source {
	TS_FS_ACQUIRED = 0,
	TS_FS_ASSERTED = 1,
	TS_FS_DECLARED = 2,
};

struct ts_fact {
	struct ts_cap_expr cap;
	enum ts_lock_kind kind;
	enum ts_fact_source source;
	struct position loc;
	const struct expression *origin_call;
	unsigned int depth;          /* extra reentrancy depth (0 = held once) */
	bool asserted;
	bool declared;
};

struct ts_fact_set {
	unsigned int *ids;           /* indices into analyzer->facts[] */
	unsigned int nr;
	unsigned int cap;
};

/* ========================================================================
 * Local Variable SSA / Alias Map
 * ======================================================================== */

struct ts_var_def {
	struct symbol *decl;
	struct expression *exp;       /* NULL for reference / phi / undef */
	unsigned int direct_ref;
	unsigned int *phi_refs;
	unsigned int nr_phi_refs;
	unsigned int cap_phi_refs;
	unsigned int def_ctx;
	bool clobbered;
	bool opaque;
};

struct ts_var_entry {
	struct symbol *var;           /* canonical var symbol */
	unsigned int def_id;          /* index into vmap->defs[] */
};

struct ts_var_node {
	struct symbol *var;           /* canonical var symbol */
	unsigned int def_id;          /* index into vmap->defs[] */
	unsigned int left;            /* left child index in ctx_nodes[] (0 = empty) */
	unsigned int right;           /* right child index in ctx_nodes[] (0 = empty) */
	unsigned int size;            /* subtree entry count */
	unsigned char height;         /* AVL subtree height (0 for sentinel 0) */
};

struct ts_var_update {
	const void *stmt_or_expr;
	unsigned int next_ctx;
};

struct ts_local_var_map {
	struct ts_var_def *defs;
	unsigned int nr_defs;
	unsigned int cap_defs;

	/* Persistent AVL tree nodes; node 0 is the empty context sentinel */
	struct ts_var_node *ctx_nodes;
	unsigned int nr_ctx_nodes;
	unsigned int cap_ctx_nodes;

	struct ts_var_update *updates;
	unsigned int nr_updates;
	unsigned int cap_updates;

	/* Per-block entry/exit context IDs and update start index */
	unsigned int *block_entry_ctx;
	unsigned int *block_exit_ctx;
	unsigned int *block_entry_upd;

	/* Per-block modified vars (for TrylockBodyVerifier) */
	struct symbol_list **block_mod_vars;

	/* Escaped local vars (address taken / non-const pointer passed) */
	struct symbol **escaped_vars;
	unsigned int nr_escaped;
	unsigned int cap_escaped;
};

/* ========================================================================
 * Diagnostics Buffer (sorted by source location, with optional dedup)
 * ======================================================================== */

struct ts_diag_note {
	struct position pos;
	char *msg;
};

struct ts_diag {
	struct position pos;
	char *msg;
	struct ts_diag_note *notes;
	unsigned int nr_notes;
	unsigned int seq;
	enum diag_action action;
};

struct ts_diag_list {
	struct ts_diag *items;
	unsigned int nr;
	unsigned int cap;
	bool dedup;
};

/* ========================================================================
 * Caller-Side Pending Trylock Range State
 * ======================================================================== */

struct ts_attr_range_entry {
	const struct ts_attr *attr;
	unsigned int cap_idx;
	struct ts_range_set values;
};

struct ts_pending_trylock {
	struct expression *call;
	unsigned int call_ctx;
	struct ts_domain dom;
	struct ts_range_set values;
	struct ts_range_set pre_logical_values;
	bool has_pre_logical;
	struct ts_attr_range_entry *acquired;
	unsigned int nr_acquired;
	struct ts_attr_range_entry *held;
	unsigned int nr_held;
	struct ts_attr_range_entry *may_consumed;
	unsigned int nr_may_consumed;
	struct ts_attr_range_entry *must_consumed;
	unsigned int nr_must_consumed;
	struct ts_attr_range_entry *unreleased;
	unsigned int nr_unreleased;
};

struct ts_pending_list {
	struct ts_pending_trylock *items;
	unsigned int nr;
	unsigned int cap;
};

/* ========================================================================
 * Value State & Inline Helper Analysis (used by both caller & callee)
 * ======================================================================== */

#define TS_MAX_STATE_RANGE_INTERVALS 16
#define TS_MAX_INLINE_EXPANSIONS     512
#define TS_MAX_EVAL_STEPS            2048
#define TS_MAX_CONSTRAIN_DEPTH       24
#define TS_MAX_RANGE_COND_DEPTH      256

struct ts_trivial_inline {
	struct symbol *def_fn;
	struct expression *single_ret;
	struct expression *cond_expr;
	struct expression *then_ret;
	struct expression *else_ret;
	struct symbol **callee_escaped;
	unsigned int nr_callee_escaped;
	int identity_param; /* -2 = uncomputed, -1 = none, >= 0 = param idx */
};

#define TS_CONSUMED_ALL_CAPS (-1)

struct ts_acquired_key {
	struct expression *call;
	const struct ts_attr *attr;
};

struct ts_consumed_key {
	struct expression *call;
	const struct ts_attr *attr;
	int cap_idx; /* TS_CONSUMED_ALL_CAPS (-1) for whole attr, >= 0 for single cap */
};

struct ts_mat_attr_cov {
	struct expression *call;
	const struct ts_attr *attr;
	struct ts_range_set covered;
};

struct ts_var_range_entry {
	struct symbol *var;
	struct ts_range_set range;
};

struct ts_expr_range_entry {
	struct expression *expr;
	struct ts_range_set range;
};

struct ts_sc_op_entry {
	struct expression *expr;
	bool val;
};

struct ts_unmat_def_entry {
	struct symbol *var;
	struct expression *def_expr;
	unsigned int def_ctx;
};

struct ts_overwritten_def {
	struct expression *def_expr;
	unsigned int def_ctx;
	struct symbol *type;
	bool has_allowed;
	struct ts_range_set allowed;
	bool from_earlier_iter;
};

struct ts_val_state {
	bool infeasible;

	struct ts_var_range_entry *var_ranges;
	unsigned int nr_var_ranges;
	unsigned int cap_var_ranges;

	struct ts_expr_range_entry *expr_ranges;
	unsigned int nr_expr_ranges;
	unsigned int cap_expr_ranges;

	struct ts_sc_op_entry *sc_ops;
	unsigned int nr_sc_ops;

	struct ts_acquired_key *acquired_attrs;
	unsigned int nr_acquired_attrs;

	struct ts_consumed_key *consumed_attrs;
	unsigned int nr_consumed_attrs;

	struct ts_mat_attr_cov *mat_attr_cov;
	unsigned int nr_mat_attr_cov;

	struct expression **discarded_calls;
	unsigned int nr_discarded_calls;

	struct ts_unmat_def_entry *unmat_defs;
	unsigned int nr_unmat_defs;

	struct ts_overwritten_def *overwritten_defs;
	unsigned int nr_overwritten_defs;

	struct symbol **deref_nonnull;
	unsigned int nr_deref_nonnull;
};

struct ts_trylock_cond_res {
	struct expression *call;
	struct symbol *callee;
	unsigned int call_ctx;
	struct ts_domain dom;
	struct ts_range_set true_set;
	struct ts_range_set false_set;
	struct ts_range_set short_circuit_true;
	struct ts_range_set short_circuit_false;
	bool valid;
};

struct ts_switch_case_entry {
	struct statement *case_stmt;
	struct ts_range_set set;
};

struct ts_switch_succ_entry {
	const struct ts_cfg_block *succ;
	struct ts_range_set set;
};

struct ts_switch_table {
	bool valid;
	struct ts_switch_case_entry *cases;
	unsigned int nr_cases;
	struct ts_range_set default_set;
	const struct ts_cfg_block *succ_pred;
	struct ts_switch_succ_entry *succ_edges;
	unsigned int nr_succ_edges;
};

struct ts_trylock_exit_spec {
	struct ts_cap_expr cap;
	enum ts_lock_kind kind;
	struct ts_range_set success_set;
	struct position loc;
};

struct ts_block_info {
	struct ts_fact_set entry_set;
	struct ts_fact_set exit_set;
	bool reachable;
	struct position entry_pos;
	struct position exit_pos;
};

/* ========================================================================
 * Main Analyzer Context
 * ======================================================================== */

struct ts_verifier;
struct ts_deref_ctx;

struct ts_var_trans_frame {
	struct symbol *sym;
	unsigned int def_id;
};

struct ts_analyzer {
	struct symbol *cur_fn;
	struct ts_cfg *cfg;
	struct ts_block_info *binfo;

	/* Fact manager */
	struct ts_fact *facts;
	unsigned int nr_facts;
	unsigned int cap_facts;

	/* SExpr pool (freed at end of function) */
	struct ts_sexpr **sexpr_pool;
	unsigned int nr_sexprs;
	unsigned int cap_sexprs;

	/* Local variable SSA map & active lookup context */
	struct ts_local_var_map vmap;
	bool use_var_lookup;
	unsigned int lookup_ctx;
	unsigned int *lookup_ctx_ptr;
	struct ts_deref_ctx *active_deref_ctx;

	/* Statement-expression local tracking during variable translation */
	struct ts_var_trans_frame *vars_being_translated;
	unsigned int nr_vars_being_translated;
	unsigned int cap_vars_being_translated;
	unsigned int translate_depth;
	unsigned int translate_nodes;
	unsigned int lock_returned_depth;
	struct expression **ref_stmt_exprs;
	unsigned int nr_ref_stmt_exprs;
	unsigned int cap_ref_stmt_exprs;

	/* Diagnostics */
	struct ts_diag_list diags;

	/* Inline expansion budget & recursion guard */
	unsigned int inline_expansion_count;
	unsigned int inline_depth;
	unsigned int eval_step_count;
	bool inline_hit_cutoff;
	struct symbol *active_inline_fns[64];
	unsigned int nr_active_inline_fns;

	/* Per-function switch case table cache */
	struct {
		const struct ts_cfg_block *sw_bb;
		struct ts_domain dom;
		struct ts_switch_table *table;
	} *switch_cache;
	unsigned int nr_switch_cache;
	unsigned int cap_switch_cache;

	/* Per-function terminator condition cache */
	struct {
		const struct ts_cfg_block *bb;
		unsigned int ctx_id;
		struct ts_trylock_cond_res res;
	} *term_cond_cache;
	unsigned int nr_term_cond_cache;
	unsigned int cap_term_cond_cache;

	/* Last block testing each trylock call (caller side) */
	struct expression **last_cond_calls;
	struct ts_cfg_block **last_cond_blocks;
	bool *last_cond_in_loop;
	unsigned int nr_last_conds;
	unsigned int cap_last_conds;

	/* Callee trylock verifier (non-NULL under -Wthread-safety-beta) */
	struct ts_verifier *verifier;
};

/* ========================================================================
 * Shared analyzer APIs (thread-safety.c, thread-safety-value.c,
 * thread-safety-verify.c)
 * ======================================================================== */

void ts_clear_analysis_caches(void);
void ts_clear_value_caches(void);

/* Expression & declaration helpers */
struct symbol *ts_canonical_sym(struct symbol *sym);
bool ts_is_local_var(struct symbol *sym);
bool ts_is_param_sym(struct symbol *sym);
bool ts_is_callback_param(struct symbol *param);
struct symbol *ts_get_callable_fn(struct symbol *sym);
struct expression *ts_strip_noop_wrappers(struct expression *e);
struct expression *ts_unwrap_direct_lval_sym(struct expression *e, struct symbol **sym_out);
bool ts_is_lval_read_expr(const struct ts_cfg *cfg, struct expression *e);

static inline struct statement *ts_unwrap_labeled_stmt(struct statement *s)
{
	while (s && (s->type == STMT_LABEL || s->type == STMT_CASE))
		s = (s->type == STMT_LABEL) ? s->label_statement : s->case_statement;
	return s;
}
struct symbol *ts_get_direct_callee(struct expression *call);
struct symbol *ts_get_call_decl(struct expression *call);
struct symbol *ts_get_trylock_callee(struct expression *call);
bool ts_is_try_return_type(struct symbol *type);
struct ts_domain ts_get_trylock_call_domain(struct expression *call);
bool ts_refers_to_bitfield(struct expression *e, unsigned int *width_out);
bool ts_is_null_pointer_const_expr(struct expression *e);
bool ts_is_value_preserving_cast(struct expression *cast);
bool ts_is_bijective_reinterpret_cast(struct expression *cast);
bool ts_is_range_mappable_cast(struct expression *cast);
struct ts_range_set ts_apply_cast_range(struct expression *cast, const struct ts_range_set *src,
					const struct ts_domain *dst_dom);
struct ts_range_set ts_map_backward_bijective(const struct ts_range_set *set,
					      struct expression **casts, unsigned int nr_casts,
					      const struct ts_domain *var_dom);

/* SExpr & CapabilityExpr APIs */
bool ts_cap_equals(const struct ts_cap_expr *a, const struct ts_cap_expr *b);
bool ts_cap_matches(const struct ts_cap_expr *a, const struct ts_cap_expr *b);
bool ts_cap_matches_univ(const struct ts_cap_expr *a, const struct ts_cap_expr *b);
bool ts_cap_partially_matches(const struct ts_cap_expr *a, const struct ts_cap_expr *b);
bool ts_cap_should_ignore(const struct ts_cap_expr *c);
bool ts_cap_is_invalid(const struct ts_cap_expr *c);
bool ts_cap_is_universal(const struct ts_cap_expr *c);
struct symbol *ts_cap_value_decl(const struct ts_cap_expr *c);
struct ts_cap_expr ts_cap_negate(struct ts_cap_expr c);
void ts_cap_to_string(const struct ts_cap_expr *c, char *buf, size_t len);
struct ts_sexpr *ts_translate_var_sexpr(struct ts_analyzer *a, struct symbol *var);
struct ts_cap_expr ts_translate_attr_expr_self(struct ts_analyzer *a, struct expression *attr_expr,
					       struct symbol *decl, struct expression *decl_expr,
					       struct ts_sexpr *self_sexpr);
struct ts_cap_expr ts_translate_attr_expr(struct ts_analyzer *a, struct expression *attr_expr,
					  struct symbol *decl, struct expression *call_expr);

/* FactSet APIs */
unsigned int ts_fact_create(struct ts_analyzer *a, struct ts_cap_expr cap,
			    enum ts_lock_kind kind, struct position loc,
			    enum ts_fact_source src, unsigned int depth);
void ts_fset_init(struct ts_fact_set *fs);
void ts_fset_free(struct ts_fact_set *fs);
struct ts_fact_set ts_fset_clone(const struct ts_fact_set *fs);
bool ts_fset_is_empty(const struct ts_analyzer *a, const struct ts_fact_set *fs);
int ts_fset_find(const struct ts_analyzer *a, const struct ts_fact_set *fs,
		 const struct ts_cap_expr *cap);
int ts_fset_find_univ(const struct ts_analyzer *a, const struct ts_fact_set *fs,
		      const struct ts_cap_expr *cap);
void ts_fset_add_id(struct ts_fact_set *fs, unsigned int id);
bool ts_fset_remove(const struct ts_analyzer *a, struct ts_fact_set *fs,
		    const struct ts_cap_expr *cap);
void ts_fset_replace(struct ts_fact_set *fs, int idx, unsigned int new_id);

void ts_add_lock(struct ts_analyzer *a, struct ts_fact_set *fset, unsigned int fact_id,
		 bool req_attr, struct ts_diag_list *diag_override);
void ts_remove_lock(struct ts_analyzer *a, struct ts_fact_set *fset, const struct ts_cap_expr *cap,
		    enum ts_lock_kind kind, struct position loc,
		    struct ts_diag_list *diag_override);
void ts_intersect_and_warn(struct ts_analyzer *a, struct ts_fact_set *fset1,
			   const struct ts_fact_set *fset2, struct position join_loc,
			   enum ts_lek lek1, enum ts_lek lek2,
			   struct ts_cap_expr *ignored_caps, unsigned int nr_ignored,
			   bool rebranch_ignores_depth, bool report_missing_acquires,
			   struct ts_diag_list *diag_override);

void ts_get_attr_caps_self(struct ts_analyzer *a, const struct ts_attr *attr,
			   struct expression *call_expr, struct symbol *callee,
			   struct ts_sexpr *self_sexpr,
			   struct ts_cap_expr **out_caps, unsigned int *out_nr);
void ts_get_attr_caps(struct ts_analyzer *a, const struct ts_attr *attr,
		      struct expression *call_expr, struct symbol *callee,
		      struct ts_cap_expr **out_caps, unsigned int *out_nr);
bool ts_collect_trylock_caps(struct ts_analyzer *a, const struct ts_attr *attr,
			     struct expression *call_expr, struct symbol *callee,
			     struct ts_cap_expr **excl_out, unsigned int *nr_excl_out,
			     struct ts_cap_expr **sh_out, unsigned int *nr_sh_out);
bool ts_get_combined_trylock_success_set(struct ts_analyzer *a, const struct ts_attr *attr,
					 struct expression *call_expr, struct symbol *callee,
					 const struct ts_domain *dom, bool exact_int,
					 struct ts_range_set *out);
void ts_add_trylock_facts(struct ts_analyzer *a, struct ts_fact_set *fset,
			  struct ts_cap_expr *excl, unsigned int nr_excl,
			  struct ts_cap_expr *sh, unsigned int nr_sh,
			  struct position loc, const struct expression *call_expr);

/* LocalVarMap APIs */
struct expression *ts_vmap_lookup_value_expr(const struct ts_analyzer *a, struct symbol *var,
					     unsigned int *ctx_inout);
unsigned int ts_vmap_lookup_def_id(const struct ts_analyzer *a, struct symbol *var,
				   unsigned int ctx_id);
struct expression *ts_vmap_lookup_expr(const struct ts_analyzer *a, struct symbol *var,
				       unsigned int *ctx_inout);
unsigned int ts_vmap_clear_def_if_set(struct ts_analyzer *a, struct symbol *var, unsigned int ctx_id);
unsigned int ts_vmap_next_ctx(const struct ts_analyzer *a, unsigned int block_id,
			      unsigned int *upd_idx, const void *node, unsigned int cur_ctx);
void ts_vmap_collect_defs(const struct ts_analyzer *a, struct symbol *var, unsigned int ctx_id,
			  struct expression ***exprs_out, unsigned int **ctxs_out,
			  unsigned int *nr_out);
bool ts_vmap_is_escaped(const struct ts_analyzer *a, struct symbol *var);
bool ts_is_trackable_local_var(struct symbol *var, struct symbol **escaped, unsigned int nr_escaped);
struct symbol *ts_extract_trackable_var(struct expression *e,
					struct symbol **escaped, unsigned int nr_escaped);
bool ts_scan_trylock_vars(struct statement *root_stmt, struct expression *root_expr,
			  struct symbol ***escaped_out, unsigned int *nr_escaped_out,
			  struct symbol ***mod_out, unsigned int *nr_mod_out);
void ts_collect_mod_lval_vars(struct expression *lv, struct symbol ***out, unsigned int *nr_out);
void ts_collect_addrof_vars(struct expression *e, struct symbol ***out, unsigned int *nr_out,
			    bool *found_addrof);
bool ts_stmt_contains_expr(struct statement *s, struct expression *root,
			   struct expression *target, bool on_overflow);
bool ts_expr_refs_any_var(struct expression *e, struct symbol **vars, unsigned int nr_vars);
bool ts_expr_refs_mod_vars(struct expression *e, struct expression *mod_side);

/* Diagnostics APIs */
void ts_diag_list_init(struct ts_diag_list *dl, bool dedup);
void ts_diag_list_free(struct ts_diag_list *dl);
void ts_diag_merge_into(struct ts_diag_list *dst, struct ts_diag_list *src);
void ts_warn_mutex_held_end_of_scope(struct ts_analyzer *a, const char *kind, const char *name,
				     struct position lock_loc, struct position end_loc,
				     enum ts_lek lek, bool reentrancy_mismatch,
				     struct ts_diag_list *dl);
void ts_warn_fun_excludes_lock(struct ts_analyzer *a, const char *kind, const char *fn_name,
			       const char *lock_name, struct position loc,
			       struct ts_diag_list *dl);

/* Shared type & growth helpers */
static inline struct symbol *unwrap_node(struct symbol *t)
{
	while (t && t->type == SYM_NODE)
		t = t->ctype.base_type;
	return t;
}

static inline bool is_bool_sym(struct symbol *t)
{
	return ts_is_bool_type(t);
}

static inline bool is_ptr_sym(struct symbol *t)
{
	t = unwrap_node(t);
	return t && t->type == SYM_PTR;
}

static inline bool is_const_pointee_sym(struct symbol *t)
{
	t = unwrap_node(t);
	if (!t || t->type != SYM_PTR)
		return false;
	if (t->ctype.modifiers & MOD_CONST)
		return true;
	for (struct symbol *b = t->ctype.base_type; b; b = b->ctype.base_type) {
		if (b->type != SYM_NODE && b->type != SYM_ARRAY)
			break;
		if (b->ctype.modifiers & MOD_CONST)
			return true;
	}
	return false;
}

static inline bool is_int_or_enum_sym(struct symbol *t)
{
	t = unwrap_node(t);
	if (!t)
		return false;
	return t->type == SYM_ENUM || t->type == SYM_BITFIELD ||
	       t->type == SYM_RESTRICT || t->type == SYM_FOULED ||
	       is_int_type(t);
}

static inline unsigned int ts_pow2_cap(unsigned int n)
{
	unsigned int cap = 4;
	if (n == 0)
		return 0;
	if (n > (1u << 31))
		die("thread-safety: buffer capacity overflow");
	while (cap < n)
		cap *= 2;
	return cap;
}

/*
 * Grow a power-of-two capacity buffer in place without storing an explicit cap.
 * INVARIANT: every buffer managed by ts_pow2_grow_buf() MUST be allocated with
 * ts_pow2_cap(nr) elements (or NULL when nr == 0) and must never shrink below
 * its allocated power-of-two capacity without reallocating to ts_pow2_cap(nr).
 */
static inline void *ts_pow2_grow_buf(void *ptr, unsigned int nr, size_t elem_size)
{
	if (nr == 0)
		return ptr ? ptr : ts_xmalloc(4 * elem_size);
	if (nr >= 4 && (nr & (nr - 1)) == 0)
		return ts_xrealloc(ptr, (size_t)nr * 2 * elem_size);
	return ptr;
}

void ts_switch_promoted_domain(struct symbol *sw_type, const struct ts_domain *sw_dom,
			       unsigned int *promo_bits, bool *promo_unsigned);

/* Value state & range evaluation APIs (thread-safety-value.c) */
void ts_val_state_init(struct ts_val_state *s);
void ts_val_state_free(struct ts_val_state *s);
struct ts_val_state ts_val_state_clone(const struct ts_val_state *s);
void ts_val_state_set_var(struct ts_val_state *s, struct symbol *var, struct ts_range_set r);
struct ts_range_set *ts_val_state_find_var(struct ts_val_state *s, struct symbol *var);
const struct ts_range_set *ts_val_state_find_var_const(const struct ts_val_state *s,
						       struct symbol *var);
void ts_val_state_erase_var(struct ts_val_state *s, struct symbol *var);
void ts_val_state_set_expr(struct ts_val_state *s, struct expression *e, struct ts_range_set r);
struct ts_range_set *ts_val_state_find_expr(struct ts_val_state *s, struct expression *e);
const struct ts_range_set *ts_val_state_find_expr_const(const struct ts_val_state *s,
							struct expression *e);
void ts_val_state_erase_expr(struct ts_val_state *s, struct expression *e);
bool ts_val_state_has_acquired(const struct ts_val_state *s, struct expression *call,
			       const struct ts_attr *attr);
void ts_val_state_add_acquired(struct ts_val_state *s, struct expression *call,
			       const struct ts_attr *attr);
bool ts_val_state_has_consumed_cap(const struct ts_val_state *s, struct expression *call,
				   const struct ts_attr *attr, int cap_idx);
bool ts_val_state_has_any_consumed(const struct ts_val_state *s, struct expression *call,
				   const struct ts_attr *attr);
bool ts_val_state_has_consumed(const struct ts_val_state *s, struct expression *call,
			       const struct ts_attr *attr);
void ts_val_state_add_consumed_cap(struct ts_val_state *s, struct expression *call,
				   const struct ts_attr *attr, int cap_idx);
void ts_val_state_add_consumed_cap_n(struct ts_val_state *s, struct expression *call,
				     const struct ts_attr *attr, int cap_idx,
				     unsigned int ncaps);
void ts_val_state_add_consumed(struct ts_val_state *s, struct expression *call,
			       const struct ts_attr *attr);
void ts_val_state_add_discarded(struct ts_val_state *s, struct expression *call);
bool ts_val_state_has_deref_nonnull(const struct ts_val_state *s, struct symbol *var);
void ts_val_state_add_deref_nonnull(struct ts_val_state *s, struct symbol *var);
void ts_val_state_erase_deref_nonnull(struct ts_val_state *s, struct symbol *var);
void ts_val_state_add_overwritten(struct ts_val_state *s, struct ts_overwritten_def def,
				  bool check_unmat);
void ts_val_state_union(struct ts_val_state *dst, const struct ts_val_state *src);
void ts_restrict_var_range(struct ts_val_state *s, struct symbol *var,
			   const struct ts_domain *dom, const struct ts_range_set *constraint);
void ts_erase_mod_vars_from_state(struct ts_val_state *s, struct symbol **vars, unsigned int nr_vars,
				  struct expression **pinned, unsigned int nr_pinned);

struct ts_range_eval_ctx {
	struct symbol **escaped;
	unsigned int nr_escaped;
	bool assume_deref_valid;
	struct expression **pinned;
	unsigned int nr_pinned;
};

struct ts_trivial_inline *ts_get_trivial_inline_body(struct ts_analyzer *a,
						     struct expression *call);
struct ts_trivial_inline *ts_lookup_trivial_inline_body(struct expression *call);
struct expression *ts_extract_pure_stmt_expr(struct expression *se);
struct expression *ts_skip_value_preserving_wrappers(struct ts_analyzer *a, struct expression *e,
						     unsigned int *ctx_inout,
						     bool ignore_side_effects);
bool ts_eval_pure_expr_range(struct ts_analyzer *a, struct expression *e,
			     const struct ts_val_state *state,
			     const struct ts_range_eval_ctx *ec, unsigned int depth,
			     struct ts_range_set *out);
void ts_constrain_leaf_cond(struct ts_analyzer *a, struct ts_val_state *state,
			    struct expression *cond, bool want_true,
			    const struct ts_range_eval_ctx *ec, unsigned int depth);
bool ts_get_terminator_trylock_cond(struct ts_analyzer *a, const struct ts_cfg_block *b,
				    struct ts_trylock_cond_res *cond_out,
				    const struct ts_switch_table **table_out,
				    struct expression **casts_out, unsigned int *nr_casts_out);
const struct ts_switch_table *ts_get_switch_table(struct ts_analyzer *a,
						  const struct ts_cfg_block *sw_bb,
						  const struct ts_domain *dom);
void ts_free_switch_table(struct ts_switch_table *t);
struct ts_range_set ts_get_switch_edge_set(const struct ts_switch_table *t,
					   const struct ts_cfg_block *pred,
					   const struct ts_cfg_block *succ);
void ts_get_branch_edge_kinds(const struct ts_cfg_block *pred, const struct ts_cfg_block *succ,
			      bool *matches_true, bool *matches_false);
bool ts_get_edge_lockset(struct ts_analyzer *a, struct ts_fact_set *out_set,
			 const struct ts_fact_set *pred_exit, const struct ts_cfg_block *pred,
			 const struct ts_cfg_block *curr, struct ts_val_state *verifier_state,
			 struct ts_overwritten_def **mixed_out, unsigned int *nr_mixed_out,
			 struct ts_pending_list *pending_inout);
void ts_get_terminator_trylock_caps(struct ts_analyzer *a, const struct ts_cfg_block *b,
				    struct ts_pending_list *pending,
				    const struct ts_fact_set *pred_lsets,
				    const struct ts_pending_list *pred_pendings,
				    unsigned int nr_preds,
				    struct ts_cap_expr **out_caps, unsigned int *out_nr);
void ts_pending_list_free(struct ts_pending_list *pl);
struct ts_pending_list ts_pending_list_clone(const struct ts_pending_list *pl);
void ts_join_pending_trylocks(struct ts_pending_list *edges, unsigned int nr_edges,
			      bool has_unvisited_pred, struct ts_pending_list *entry_out);
void ts_drop_unheld_pending_acquires(struct ts_analyzer *a, struct ts_pending_list *entry_pending,
				     const struct ts_block_info *binfo);
void ts_update_pending_trylocks(struct ts_analyzer *a, struct ts_pending_list *entry_pending,
				const struct ts_cfg_block *bb, const struct ts_block_info *binfo);
void ts_warn_unreleased_pending(struct ts_analyzer *a,
				const struct ts_pending_list *exit_pending,
				const struct ts_fact_set *expected_exit,
				const struct ts_fact_set *exit_set,
				struct position exit_pos,
				enum ts_lek lek);
bool ts_evaluate_inline_muted(struct symbol *sym);

void ts_check_pt_access(struct ts_analyzer *a, const struct ts_fact_set *fset,
			struct expression *e, enum ts_access_kind ak, enum ts_pok pok);
bool ts_call_result_cannot_alias_args(struct expression *call);
bool ts_callee_has_escape_sibling_param(struct symbol_list *params, int self_idx);

/* ========================================================================
 * Callee-side Trylock Body Verifier (thread-safety-verify.c)
 * ======================================================================== */

bool ts_add_trylock_exit_specs(struct ts_analyzer *a, const struct ts_attr *attr,
			       struct symbol *fn_sym,
			       struct ts_trylock_exit_spec **specs_out, unsigned int *nr_specs_out,
			       struct ts_domain *ret_dom_out);
struct ts_verifier *ts_verifier_create(struct ts_analyzer *a,
				       struct ts_trylock_exit_spec *specs, unsigned int nr_specs,
				       struct ts_domain ret_dom,
				       struct symbol **escaped, unsigned int nr_escaped);
void ts_verifier_free(struct ts_verifier *v);
void ts_verifier_record_call_ctx(struct ts_verifier *v, struct expression *call, unsigned int ctx);
bool ts_verifier_is_pure_block(const struct ts_verifier *v);
void ts_verifier_get_exit_caps(const struct ts_verifier *v,
			       struct ts_cap_expr **out_caps, unsigned int *out_nr);
void ts_verifier_visit_exit_block(struct ts_verifier *v, struct ts_block_info *binfo,
				  const bool *visited);
void ts_verifier_begin_block(struct ts_verifier *v, const struct ts_cfg_block *b);
void ts_verifier_add_back_pred(struct ts_verifier *v, const struct ts_cfg_block *pred);
bool ts_verifier_join_pred(struct ts_verifier *v, const struct ts_cfg_block *pred,
			   struct ts_fact_set *prev_lockset, bool *pred_is_pure);
bool ts_verifier_pred_acquired_attr(struct ts_verifier *v, unsigned int pred_idx,
				    struct expression *call, const struct ts_attr *at,
				    int cap_idx);
bool ts_verifier_get_edge_lockset(struct ts_verifier *v, const struct ts_cfg_block *pred,
				  const struct ts_cfg_block *succ,
				  struct ts_fact_set *lockset_out);
void ts_verifier_add_pure_pred_lockset(struct ts_verifier *v, const struct ts_fact_set *ls);
void ts_verifier_report_overflowed_join(struct ts_verifier *v, const struct ts_block_info *binfo);
void ts_verifier_enter_block(struct ts_verifier *v, struct ts_block_info *binfo,
			     const bool *visited);
void ts_verifier_handle_elem(struct ts_verifier *v, const struct ts_cfg_elem *elem,
			     const struct ts_fact_set *fset);
void ts_verifier_handle_cleanup(struct ts_verifier *v, const struct ts_cfg_elem *elem,
				const struct ts_fact_set *fset);
void ts_verifier_advance_ctx(struct ts_verifier *v, const struct ts_cfg_elem *elem);
void ts_verifier_add_returned_trylock_caps(struct ts_verifier *v, struct statement *ret_stmt,
					   struct symbol *cleanup_callee, struct symbol *cleanup_var,
					   struct ts_fact_set *fset);
void ts_verifier_exit_block(struct ts_verifier *v, const struct ts_block_info *binfo,
			    const bool *visited);
void ts_verifier_verify_exits(struct ts_verifier *v, const struct ts_fact_set *expected_exit,
			      const struct ts_block_info *final_info, const bool *visited);

#endif /* THREAD_SAFETY_INTERNAL_H */
