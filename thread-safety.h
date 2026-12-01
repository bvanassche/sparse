#ifndef THREAD_SAFETY_H
#define THREAD_SAFETY_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "lib.h"
#include "symbol.h"

/* 192-bit signed two's complement integer for exact 1..128-bit range math */
struct ts_int {
	uint64_t w[3];
};

struct ts_domain {
	struct ts_int lo;
	struct ts_int hi;
	unsigned int bits;
	bool is_unsigned;
};

struct ts_range {
	struct ts_int lo;
	struct ts_int hi;
};

struct ts_range_set {
	struct ts_range *ranges;
	unsigned int nr;
	unsigned int cap;
};

enum ts_attr_kind {
	TS_ATTR_NONE = 0,
	TS_ATTR_CAPABILITY,
	TS_ATTR_SHARED_CAPABILITY,
	TS_ATTR_LOCKABLE,
	TS_ATTR_SCOPED_LOCKABLE,
	TS_ATTR_REENTRANT_CAPABILITY,
	TS_ATTR_GUARDED_BY,
	TS_ATTR_PT_GUARDED_BY,
	TS_ATTR_GUARDED_VAR,
	TS_ATTR_PT_GUARDED_VAR,
	TS_ATTR_ACQUIRED_BEFORE,
	TS_ATTR_ACQUIRED_AFTER,
	TS_ATTR_REQUIRES_CAPABILITY,
	TS_ATTR_REQUIRES_SHARED_CAPABILITY,
	TS_ATTR_ACQUIRE_CAPABILITY,
	TS_ATTR_ACQUIRE_SHARED_CAPABILITY,
	TS_ATTR_RELEASE_CAPABILITY,
	TS_ATTR_RELEASE_SHARED_CAPABILITY,
	TS_ATTR_RELEASE_GENERIC_CAPABILITY,
	TS_ATTR_TRY_ACQUIRE_CAPABILITY,
	TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY,
	TS_ATTR_TRY_ACQUIRE_CAPABILITY_RANGE,
	TS_ATTR_TRY_ACQUIRE_SHARED_CAPABILITY_RANGE,
	TS_ATTR_ASSERT_CAPABILITY,
	TS_ATTR_ASSERT_SHARED_CAPABILITY,
	TS_ATTR_LOCKS_EXCLUDED,
	TS_ATTR_LOCK_RETURNED,
	TS_ATTR_NO_THREAD_SAFETY_ANALYSIS,
};

struct ts_capability {
	const char *name;
	bool has_capability;
	bool is_shared;
	bool is_reentrant;
	bool is_scoped;
};

struct ts_raw_attr {
	enum ts_attr_kind kind;
	const char *spelling;
	struct position pos;
	bool has_parens;
	struct token *arg_tokens;
	struct ts_raw_attr *next;
};

struct ts_attr {
	enum ts_attr_kind kind;
	const char *spelling;
	struct position pos;
	bool is_shared;
	bool is_generic;
	bool is_inherited;
	bool trylock_success;
	struct ts_int range_lo;
	struct ts_int range_hi;
	struct symbol *owner_fn;
	struct expression_list *args;
	struct ts_attr *next;
};

/* ---------- thread-safety-ranges.c ---------- */

struct ts_int ts_int_from_s64(int64_t v);
struct ts_int ts_int_from_u64(uint64_t v);
struct ts_int ts_int_from_u128(uint64_t lo, uint64_t hi, bool is_signed, unsigned int bits);
bool ts_int_is_neg(struct ts_int a);
bool ts_int_is_zero(struct ts_int a);
int ts_int_cmp(struct ts_int a, struct ts_int b);
bool ts_int_eq(struct ts_int a, struct ts_int b);
struct ts_int ts_int_neg(struct ts_int a);
struct ts_int ts_int_not(struct ts_int a);
struct ts_int ts_int_add(struct ts_int a, struct ts_int b);
struct ts_int ts_int_sub(struct ts_int a, struct ts_int b);
struct ts_int ts_int_add_u64(struct ts_int a, uint64_t b);
struct ts_int ts_int_sub_u64(struct ts_int a, uint64_t b);
struct ts_int ts_int_mul(struct ts_int a, struct ts_int b);
bool ts_int_divmod(struct ts_int a, struct ts_int b, struct ts_int *q, struct ts_int *r);
struct ts_int ts_int_and(struct ts_int a, struct ts_int b);
struct ts_int ts_int_or(struct ts_int a, struct ts_int b);
struct ts_int ts_int_xor(struct ts_int a, struct ts_int b);
struct ts_int ts_int_shl(struct ts_int a, unsigned int shift);
struct ts_int ts_int_shr_u(struct ts_int a, unsigned int shift);
struct ts_int ts_int_shr_s(struct ts_int a, unsigned int shift);
struct ts_int ts_int_trunc(struct ts_int a, unsigned int bits, bool is_unsigned);
void ts_int_format(struct ts_int a, char *buf, size_t len);

bool ts_domain_for_type(struct symbol *type, struct ts_domain *out);
bool ts_domain_for_scalar(struct symbol *type, struct ts_domain *out);
bool ts_domain_eq(const struct ts_domain *a, const struct ts_domain *b);
bool ts_is_range_trylock_return_type(struct symbol *type);

void ts_rs_init(struct ts_range_set *rs);
void ts_rs_free(struct ts_range_set *rs);
struct ts_range_set ts_rs_clone(const struct ts_range_set *rs);
bool ts_rs_empty(const struct ts_range_set *rs);
bool ts_rs_is_single(const struct ts_range_set *rs, struct ts_int *out);
bool ts_rs_eq(const struct ts_range_set *a, const struct ts_range_set *b);
bool ts_rs_subset_of(const struct ts_range_set *a, struct ts_int lo, struct ts_int hi);
bool ts_rs_subset_of_set(const struct ts_range_set *a, const struct ts_range_set *b);
bool ts_rs_intersects(const struct ts_range_set *a, struct ts_int lo, struct ts_int hi);
bool ts_rs_intersects_set(const struct ts_range_set *a, const struct ts_range_set *b);
bool ts_rs_may_be_zero(const struct ts_range_set *rs);
bool ts_rs_may_be_nonzero(const struct ts_range_set *rs);

struct ts_range_set ts_rs_single(const struct ts_domain *dom, struct ts_int v);
struct ts_range_set ts_rs_closed(const struct ts_domain *dom, struct ts_int lo, struct ts_int hi);
struct ts_range_set ts_rs_full(const struct ts_domain *dom);
struct ts_range_set ts_rs_truth(const struct ts_domain *dom, bool truth);
struct ts_range_set ts_rs_bool_set(const struct ts_domain *dom, bool can_be_false, bool can_be_true);
struct ts_range_set ts_rs_for_cmp(const struct ts_domain *dom, int cmp_op, struct ts_int k);

struct ts_range_set ts_rs_union(const struct ts_range_set *a, const struct ts_range_set *b);
struct ts_range_set ts_rs_intersect(const struct ts_range_set *a, const struct ts_range_set *b);
struct ts_range_set ts_rs_complement(const struct ts_range_set *a, const struct ts_domain *dom);
struct ts_range_set ts_rs_reproject(const struct ts_range_set *a, const struct ts_domain *dom);
void ts_rs_widen(struct ts_range_set *rs, unsigned int max_intervals);

struct ts_range_set ts_rs_cast(const struct ts_range_set *src, struct symbol *dst_type);
struct ts_range_set ts_rs_truncate_bitfield(const struct ts_range_set *src, unsigned int bw,
					    struct symbol *field_type, const struct ts_domain *dst_dom);
struct ts_range_set ts_rs_negate(const struct ts_range_set *src, struct symbol *res_type);
struct ts_range_set ts_rs_add_const(const struct ts_range_set *src, struct ts_int k, bool subtract,
				    struct symbol *res_type);
struct ts_range_set ts_rs_sub_from_const(struct ts_int k, const struct ts_range_set *src,
					 struct symbol *res_type);
bool ts_fold_int_binop(int op, struct ts_int l, struct ts_int r, struct symbol *res_type,
		       struct ts_int *out);
struct ts_range_set ts_rs_compare(int cmp_op, const struct ts_range_set *l,
				  const struct ts_range_set *r, const struct ts_domain *res_dom);

/* Exact C integer constant expression evaluation */
bool ts_eval_ice(struct expression *expr, struct ts_int *out, bool *is_bool);
bool ts_eval_runtime_const(struct expression *expr, struct ts_int *out);

/* ---------- thread-safety-attr.c ---------- */

extern struct position ts_attr_pos;

struct token *ts_parse_attribute(struct token *token, struct symbol *attr, struct decl_state *ctx);
struct ts_raw_attr *ts_clone_raw_attrs(struct ts_raw_attr *list);
void ts_free_raw_attrs(struct ts_raw_attr *list);
void ts_append_raw_attrs(struct ts_raw_attr **dst, struct ts_raw_attr *src);

void ts_push_struct_scope(struct symbol *record);
void ts_pop_struct_scope(struct symbol *record);
void ts_save_gen0_record_state(struct symbol *record);
void ts_save_gen0_type_node(struct symbol *sym);
void ts_note_typeof_operand(struct expression *operand);
void ts_save_gen0_fn_args(struct symbol *fn);
bool ts_attach_record_attrs(struct symbol *record, struct ts_raw_attr *raw,
			    bool init_saw_cap);
void ts_warn_post_def_record_attrs(struct ts_raw_attr *raw);
void ts_warn_ignored_record_attrs(struct symbol *record, struct ts_raw_attr *raw);
void ts_warn_ignored_attrs(struct ts_raw_attr *raw);
void ts_attach_field_attrs(struct symbol *field, struct symbol *record,
			   struct ts_raw_attr *raw, bool has_direct_params);

void ts_push_param_scope(struct symbol *fn);
void ts_push_kr_param_scope(struct symbol *fn);
void ts_attach_param_attrs(struct symbol *param, struct symbol *fn,
			   struct ts_raw_attr *raw, bool has_direct_params);
void ts_pop_param_scope(struct symbol *fn);

void ts_attach_decl_attrs(struct symbol *decl, bool is_typedef,
			  struct ts_raw_attr *raw, bool has_direct_params);
void ts_inherit_attrs(struct symbol *sym, struct symbol *prev);
void ts_register_inline_fn(struct symbol *fn);
void ts_clear_tu_state(void);
bool ts_has_tu_error(void);
bool ts_in_attr_eval(void);

struct ts_capability *ts_get_type_capability(struct symbol *type);
struct ts_capability *ts_get_pointee_capability(struct symbol *type);
struct ts_capability *ts_get_expr_capability(struct expression *expr);
bool ts_is_capability_type(struct symbol *type);
bool ts_is_trylock_attr(const struct ts_attr *a);
bool ts_trylock_attr_applies_to(const struct ts_attr *a, struct symbol *ret_type);
bool ts_has_trylock_attr(struct symbol *decl);
bool ts_has_call_effects(struct symbol *decl);
struct ts_attr *ts_get_decl_attrs(struct symbol *decl);
bool ts_attr_list_has(struct ts_attr *list, enum ts_attr_kind kind);
bool ts_get_trylock_success_set(const struct ts_attr *a, const struct ts_domain *dom,
				struct ts_range_set *out);
int ts_cmp_pos(struct position a, struct position b);
const char *ts_clean_spelling(const char *s);

static inline bool ts_is_bool_type(const struct symbol *t)
{
	while (t && (t->type == SYM_NODE || t->type == SYM_ENUM ||
		     t->type == SYM_BITFIELD || t->type == SYM_RESTRICT))
		t = t->ctype.base_type;
	return t == &bool_ctype;
}

/* ---------- thread-safety.c ---------- */

bool ts_analysis_enabled(void);
void check_thread_safety(struct symbol_list *list);
void ts_check_deferred_gen0_inlines(void);

#endif /* THREAD_SAFETY_H */
