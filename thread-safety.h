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

static inline bool ts_is_bool_type(const struct symbol *t)
{
	while (t && (t->type == SYM_NODE || t->type == SYM_ENUM ||
		     t->type == SYM_BITFIELD || t->type == SYM_RESTRICT))
		t = t->ctype.base_type;
	return t == &bool_ctype;
}

#endif /* THREAD_SAFETY_H */
