// SPDX-License-Identifier: MIT
/*
 * Exact integer arithmetic, integer range sets, and constant expression
 * evaluation for thread-safety analysis.
 */

#include <float.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "expression.h"
#include "evaluate.h"
#include "symbol.h"
#include "target.h"
#include "token.h"
#include "thread-safety-internal.h"

/* ========================================================================
 * 192-bit two's complement signed integer arithmetic
 * ======================================================================== */

struct ts_int ts_int_from_s64(int64_t v)
{
	struct ts_int r;
	r.w[0] = (uint64_t)v;
	r.w[1] = v < 0 ? ~0ULL : 0ULL;
	r.w[2] = v < 0 ? ~0ULL : 0ULL;
	return r;
}

struct ts_int ts_int_from_u64(uint64_t v)
{
	struct ts_int r;
	r.w[0] = v;
	r.w[1] = 0;
	r.w[2] = 0;
	return r;
}

struct ts_int ts_int_from_u128(uint64_t lo, uint64_t hi, bool is_signed, unsigned int bits)
{
	struct ts_int r;
	r.w[0] = lo;
	r.w[1] = hi;
	r.w[2] = 0;
	if (bits > 0 && bits <= 128)
		r = ts_int_trunc(r, bits, !is_signed);
	return r;
}

bool ts_int_is_neg(struct ts_int a)
{
	return (a.w[2] >> 63) != 0;
}

bool ts_int_is_zero(struct ts_int a)
{
	return (a.w[0] | a.w[1] | a.w[2]) == 0;
}

int ts_int_cmp(struct ts_int a, struct ts_int b)
{
	int64_t a2 = (int64_t)a.w[2];
	int64_t b2 = (int64_t)b.w[2];
	if (a2 != b2)
		return a2 < b2 ? -1 : 1;
	if (a.w[1] != b.w[1])
		return a.w[1] < b.w[1] ? -1 : 1;
	if (a.w[0] != b.w[0])
		return a.w[0] < b.w[0] ? -1 : 1;
	return 0;
}

bool ts_int_eq(struct ts_int a, struct ts_int b)
{
	return a.w[0] == b.w[0] && a.w[1] == b.w[1] && a.w[2] == b.w[2];
}

struct ts_int ts_int_not(struct ts_int a)
{
	struct ts_int r;
	r.w[0] = ~a.w[0];
	r.w[1] = ~a.w[1];
	r.w[2] = ~a.w[2];
	return r;
}

struct ts_int ts_int_add(struct ts_int a, struct ts_int b)
{
	struct ts_int r;
	uint64_t c0, c1;

	r.w[0] = a.w[0] + b.w[0];
	c0 = r.w[0] < a.w[0];

	r.w[1] = a.w[1] + b.w[1];
	c1 = r.w[1] < a.w[1];
	r.w[1] += c0;
	if (r.w[1] < c0)
		c1 = 1;

	r.w[2] = a.w[2] + b.w[2] + c1;
	return r;
}

struct ts_int ts_int_neg(struct ts_int a)
{
	return ts_int_add(ts_int_not(a), ts_int_from_u64(1));
}

struct ts_int ts_int_sub(struct ts_int a, struct ts_int b)
{
	return ts_int_add(a, ts_int_neg(b));
}

struct ts_int ts_int_add_u64(struct ts_int a, uint64_t b)
{
	return ts_int_add(a, ts_int_from_u64(b));
}

struct ts_int ts_int_sub_u64(struct ts_int a, uint64_t b)
{
	return ts_int_sub(a, ts_int_from_u64(b));
}

struct ts_int ts_int_and(struct ts_int a, struct ts_int b)
{
	struct ts_int r;
	r.w[0] = a.w[0] & b.w[0];
	r.w[1] = a.w[1] & b.w[1];
	r.w[2] = a.w[2] & b.w[2];
	return r;
}

struct ts_int ts_int_or(struct ts_int a, struct ts_int b)
{
	struct ts_int r;
	r.w[0] = a.w[0] | b.w[0];
	r.w[1] = a.w[1] | b.w[1];
	r.w[2] = a.w[2] | b.w[2];
	return r;
}

struct ts_int ts_int_xor(struct ts_int a, struct ts_int b)
{
	struct ts_int r;
	r.w[0] = a.w[0] ^ b.w[0];
	r.w[1] = a.w[1] ^ b.w[1];
	r.w[2] = a.w[2] ^ b.w[2];
	return r;
}

struct ts_int ts_int_shl(struct ts_int a, unsigned int shift)
{
	struct ts_int r = { { 0, 0, 0 } };
	if (shift == 0)
		return a;
	if (shift >= 192)
		return r;
	if (shift >= 128) {
		r.w[2] = a.w[0] << (shift - 128);
	} else if (shift >= 64) {
		unsigned int s = shift - 64;
		r.w[1] = a.w[0] << s;
		r.w[2] = (a.w[1] << s) | (s ? (a.w[0] >> (64 - s)) : 0);
	} else {
		r.w[0] = a.w[0] << shift;
		r.w[1] = (a.w[1] << shift) | (a.w[0] >> (64 - shift));
		r.w[2] = (a.w[2] << shift) | (a.w[1] >> (64 - shift));
	}
	return r;
}

struct ts_int ts_int_shr_u(struct ts_int a, unsigned int shift)
{
	struct ts_int r = { { 0, 0, 0 } };
	if (shift == 0)
		return a;
	if (shift >= 192)
		return r;
	if (shift >= 128) {
		r.w[0] = a.w[2] >> (shift - 128);
	} else if (shift >= 64) {
		unsigned int s = shift - 64;
		r.w[0] = (a.w[1] >> s) | (s ? (a.w[2] << (64 - s)) : 0);
		r.w[1] = a.w[2] >> s;
	} else {
		r.w[0] = (a.w[0] >> shift) | (a.w[1] << (64 - shift));
		r.w[1] = (a.w[1] >> shift) | (a.w[2] << (64 - shift));
		r.w[2] = a.w[2] >> shift;
	}
	return r;
}

static inline uint64_t shr_s64(uint64_t v, unsigned int s, uint64_t fill)
{
	return (v >> s) | (s ? (fill << (64 - s)) : 0ULL);
}

struct ts_int ts_int_shr_s(struct ts_int a, unsigned int shift)
{
	struct ts_int r;
	uint64_t fill = ts_int_is_neg(a) ? ~0ULL : 0ULL;
	if (shift == 0)
		return a;
	if (shift >= 192) {
		r.w[0] = r.w[1] = r.w[2] = fill;
		return r;
	}
	if (shift >= 128) {
		unsigned int s = shift - 128;
		r.w[0] = shr_s64(a.w[2], s, fill);
		r.w[1] = fill;
		r.w[2] = fill;
	} else if (shift >= 64) {
		unsigned int s = shift - 64;
		r.w[0] = (a.w[1] >> s) | (s ? (a.w[2] << (64 - s)) : 0ULL);
		r.w[1] = shr_s64(a.w[2], s, fill);
		r.w[2] = fill;
	} else {
		r.w[0] = (a.w[0] >> shift) | (a.w[1] << (64 - shift));
		r.w[1] = (a.w[1] >> shift) | (a.w[2] << (64 - shift));
		r.w[2] = shr_s64(a.w[2], shift, fill);
	}
	return r;
}

static bool ts_int_get_bit(struct ts_int a, unsigned int bit)
{
	if (bit >= 192)
		return false;
	return (a.w[bit / 64] >> (bit % 64)) & 1;
}

static void ts_int_set_bit(struct ts_int *a, unsigned int bit)
{
	if (bit < 192)
		a->w[bit / 64] |= 1ULL << (bit % 64);
}

static int ts_int_ucmp(struct ts_int a, struct ts_int b)
{
	if (a.w[2] != b.w[2])
		return a.w[2] < b.w[2] ? -1 : 1;
	if (a.w[1] != b.w[1])
		return a.w[1] < b.w[1] ? -1 : 1;
	if (a.w[0] != b.w[0])
		return a.w[0] < b.w[0] ? -1 : 1;
	return 0;
}

struct ts_int ts_int_mul(struct ts_int a, struct ts_int b)
{
	/* Schoolbook 6x6 32-bit limb multiplication modulo 2^192 */
	uint32_t al[6], bl[6];
	uint64_t acc[6] = { 0 };
	struct ts_int r;
	int i, j;

	for (i = 0; i < 3; i++) {
		al[2 * i] = (uint32_t)a.w[i];
		al[2 * i + 1] = (uint32_t)(a.w[i] >> 32);
		bl[2 * i] = (uint32_t)b.w[i];
		bl[2 * i + 1] = (uint32_t)(b.w[i] >> 32);
	}
	for (i = 0; i < 6; i++) {
		uint64_t carry = 0;
		for (j = 0; i + j < 6; j++) {
			uint64_t prod = (uint64_t)al[i] * bl[j] + acc[i + j] + carry;
			acc[i + j] = (uint32_t)prod;
			carry = prod >> 32;
		}
	}
	for (i = 0; i < 3; i++)
		r.w[i] = acc[2 * i] | (acc[2 * i + 1] << 32);
	return r;
}

static void ts_int_udivmod(struct ts_int ua, struct ts_int ub,
			   struct ts_int *q_out, struct ts_int *r_out)
{
	struct ts_int q = { { 0, 0, 0 } }, rem = { { 0, 0, 0 } };
	int bit;

	for (bit = 191; bit >= 0; bit--) {
		rem = ts_int_shl(rem, 1);
		if (ts_int_get_bit(ua, (unsigned int)bit))
			rem.w[0] |= 1ULL;
		if (ts_int_ucmp(rem, ub) >= 0) {
			rem = ts_int_sub(rem, ub);
			ts_int_set_bit(&q, (unsigned int)bit);
		}
	}
	if (q_out)
		*q_out = q;
	if (r_out)
		*r_out = rem;
}

bool ts_int_divmod(struct ts_int a, struct ts_int b, struct ts_int *q_out, struct ts_int *r_out)
{
	bool neg_a, neg_b;
	struct ts_int ua, ub, q, rem;

	if (ts_int_is_zero(b))
		return false;

	neg_a = ts_int_is_neg(a);
	neg_b = ts_int_is_neg(b);
	ua = neg_a ? ts_int_neg(a) : a;
	ub = neg_b ? ts_int_neg(b) : b;

	ts_int_udivmod(ua, ub, &q, &rem);

	if (neg_a != neg_b)
		q = ts_int_neg(q);
	if (neg_a)
		rem = ts_int_neg(rem);

	if (q_out)
		*q_out = q;
	if (r_out)
		*r_out = rem;
	return true;
}

struct ts_int ts_int_trunc(struct ts_int a, unsigned int bits, bool is_unsigned)
{
	struct ts_int r = { { 0, 0, 0 } };
	unsigned int full, rem;
	uint64_t mask;

	if (bits == 0)
		return r;
	if (bits >= 192)
		return a;

	full = bits / 64;
	rem = bits % 64;
	for (unsigned int i = 0; i < full; i++)
		r.w[i] = a.w[i];
	if (rem > 0) {
		mask = (1ULL << rem) - 1ULL;
		r.w[full] = a.w[full] & mask;
	}

	if (!is_unsigned && ts_int_get_bit(r, bits - 1)) {
		if (rem > 0) {
			r.w[full] |= ~((1ULL << rem) - 1ULL);
			for (unsigned int i = full + 1; i < 3; i++)
				r.w[i] = ~0ULL;
		} else {
			for (unsigned int i = full; i < 3; i++)
				r.w[i] = ~0ULL;
		}
	}
	return r;
}

void ts_int_format(struct ts_int a, char *buf, size_t len)
{
	char tmp[80];
	unsigned int pos = 0;
	bool neg = ts_int_is_neg(a);
	struct ts_int u = neg ? ts_int_neg(a) : a;
	struct ts_int ten = ts_int_from_u64(10);

	if (len == 0)
		return;
	if (ts_int_is_zero(u)) {
		snprintf(buf, len, "0");
		return;
	}
	while (!ts_int_is_zero(u) && pos < sizeof(tmp) - 2) {
		struct ts_int q, r;
		ts_int_udivmod(u, ten, &q, &r);
		tmp[pos++] = (char)('0' + (r.w[0] % 10));
		u = q;
	}
	size_t out = 0;
	if (neg && out + 1 < len)
		buf[out++] = '-';
	while (pos > 0 && out + 1 < len)
		buf[out++] = tmp[--pos];
	buf[out] = '\0';
}

/* ========================================================================
 * Domains
 * ======================================================================== */

static struct ts_domain make_domain(unsigned int bits, bool is_unsigned)
{
	struct ts_domain d;
	struct ts_int one = ts_int_from_u64(1);

	if (bits == 0)
		bits = 1;
	if (bits > 128)
		bits = 128;
	d.bits = bits;
	d.is_unsigned = is_unsigned;
	if (is_unsigned) {
		d.lo = ts_int_from_u64(0);
		d.hi = ts_int_sub(ts_int_shl(one, bits), one);
	} else {
		struct ts_int half = ts_int_shl(one, bits - 1);
		d.lo = ts_int_neg(half);
		d.hi = ts_int_sub(half, one);
	}
	return d;
}

bool ts_domain_for_type(struct symbol *type, struct ts_domain *out)
{
	struct symbol *t = type;
	if (!t || t == &bad_ctype)
		return false;
	examine_symbol_type(t);
	while (t && t->type == SYM_NODE)
		t = t->ctype.base_type;
	if (!t || t == &bad_ctype)
		return false;

	if (t->type == SYM_PTR) {
		*out = make_domain(bits_in_pointer, true);
		return true;
	}
	if (t == &nullptr_ctype) {
		out->lo = ts_int_from_u64(0);
		out->hi = ts_int_from_u64(0);
		out->bits = 1;
		out->is_unsigned = true;
		return true;
	}
	if (t->type == SYM_ENUM) {
		if (!t->defined && !t->fixed_type && !t->symbol_list)
			return false;
		if (ts_is_bool_type(t)) {
			*out = make_domain(1, true);
			return true;
		}
		int w = effective_int_width(t);
		unsigned int bits = w > 0 ? (unsigned int)w : bits_in_enum;
		bool is_u = !!(t->ctype.modifiers & MOD_UNSIGNED);
		*out = make_domain(bits, is_u);
		return true;
	}
	if (t->type == SYM_BITFIELD) {
		if (t->bit_size <= 0)
			return false;
		if (ts_is_bool_type(t)) {
			*out = make_domain(1, true);
			return true;
		}
		bool is_u = !!(t->ctype.modifiers & MOD_UNSIGNED);
		*out = make_domain((unsigned int)t->bit_size, is_u);
		return true;
	}
	if (t->type == SYM_FOULED) {
		if ((t->ctype.modifiers & MOD_BITINT) && t->bitint_width > 0) {
			*out = make_domain((unsigned int)t->bitint_width,
					   !!(t->ctype.modifiers & MOD_UNSIGNED));
			return true;
		}
		if (t->ctype.base_type && is_bitint_type(t->ctype.base_type))
			return ts_domain_for_type(t->ctype.base_type, out);
		/*
		 * SYM_FOULED represents a narrow (< bits_in_int) bitwise type
		 * after integer promotion, which always promotes to signed int
		 * even if the underlying bitwise type was unsigned.
		 */
		*out = make_domain(bits_in_int, false);
		return true;
	}
	if (ts_is_bool_type(t)) {
		*out = make_domain(1, true);
		return true;
	}
	if (is_int_type(t) || t->type == SYM_RESTRICT) {
		int w = effective_int_width(t);
		if (w <= 0)
			return false;
		bool is_u = !!(t->ctype.modifiers & MOD_UNSIGNED);
		*out = make_domain((unsigned int)w, is_u);
		return true;
	}
	return false;
}

bool ts_domain_for_scalar(struct symbol *type, struct ts_domain *out)
{
	return ts_domain_for_type(type, out);
}

bool ts_domain_eq(const struct ts_domain *a, const struct ts_domain *b)
{
	return a->bits == b->bits && a->is_unsigned == b->is_unsigned &&
	       ts_int_eq(a->lo, b->lo) && ts_int_eq(a->hi, b->hi);
}

bool ts_is_range_trylock_return_type(struct symbol *type)
{
	struct symbol *t = type;
	if (!t || t == &bad_ctype)
		return false;
	examine_symbol_type(t);
	while (t && t->type == SYM_NODE)
		t = t->ctype.base_type;
	if (!t || t == &bad_ctype)
		return false;
	if (t->type == SYM_PTR)
		return true;
	if (t->type == SYM_ENUM)
		return true;
	if (ts_is_bool_type(t))
		return false;
	if (is_int_type(t) || t->type == SYM_RESTRICT || t->type == SYM_FOULED)
		return true;
	return false;
}

/* ========================================================================
 * IntRangeSet (sorted, disjoint, coalesced closed intervals)
 * ======================================================================== */

void ts_rs_init(struct ts_range_set *rs)
{
	rs->ranges = NULL;
	rs->nr = 0;
	rs->cap = 0;
}

void ts_rs_free(struct ts_range_set *rs)
{
	free(rs->ranges);
	rs->ranges = NULL;
	rs->nr = 0;
	rs->cap = 0;
}

struct ts_range_set ts_rs_clone(const struct ts_range_set *rs)
{
	struct ts_range_set out;
	ts_rs_init(&out);
	if (rs->nr > 0) {
		out.ranges = ts_xmalloc(rs->nr * sizeof(*out.ranges));
		memcpy(out.ranges, rs->ranges, rs->nr * sizeof(*out.ranges));
		out.nr = rs->nr;
		out.cap = rs->nr;
	}
	return out;
}

static void ts_rs_push(struct ts_range_set *rs, struct ts_int lo, struct ts_int hi)
{
	if (ts_int_cmp(lo, hi) > 0)
		return;
	if (rs->nr > 0) {
		struct ts_range *last = &rs->ranges[rs->nr - 1];
		struct ts_int adj = ts_int_add_u64(last->hi, 1);
		if (ts_int_cmp(lo, adj) <= 0) {
			if (ts_int_cmp(hi, last->hi) > 0)
				last->hi = hi;
			return;
		}
	}
	if (rs->nr == rs->cap) {
		rs->cap = rs->cap ? rs->cap * 2 : 4;
		rs->ranges = ts_xrealloc(rs->ranges, rs->cap * sizeof(*rs->ranges));
	}
	rs->ranges[rs->nr].lo = lo;
	rs->ranges[rs->nr].hi = hi;
	rs->nr++;
}

bool ts_rs_empty(const struct ts_range_set *rs)
{
	return rs->nr == 0;
}

bool ts_rs_is_single(const struct ts_range_set *rs, struct ts_int *out)
{
	if (rs->nr != 1)
		return false;
	if (!ts_int_eq(rs->ranges[0].lo, rs->ranges[0].hi))
		return false;
	if (out)
		*out = rs->ranges[0].lo;
	return true;
}

bool ts_rs_eq(const struct ts_range_set *a, const struct ts_range_set *b)
{
	if (a->nr != b->nr)
		return false;
	for (unsigned int i = 0; i < a->nr; i++) {
		if (!ts_int_eq(a->ranges[i].lo, b->ranges[i].lo) ||
		    !ts_int_eq(a->ranges[i].hi, b->ranges[i].hi))
			return false;
	}
	return true;
}

bool ts_rs_subset_of(const struct ts_range_set *a, struct ts_int lo, struct ts_int hi)
{
	if (a->nr == 0)
		return true;
	return ts_int_cmp(a->ranges[0].lo, lo) >= 0 &&
	       ts_int_cmp(a->ranges[a->nr - 1].hi, hi) <= 0;
}

bool ts_rs_subset_of_set(const struct ts_range_set *a, const struct ts_range_set *b)
{
	unsigned int j = 0;
	for (unsigned int i = 0; i < a->nr; i++) {
		while (j < b->nr && ts_int_cmp(b->ranges[j].hi, a->ranges[i].lo) < 0)
			j++;
		if (j >= b->nr)
			return false;
		if (ts_int_cmp(b->ranges[j].lo, a->ranges[i].lo) > 0 ||
		    ts_int_cmp(b->ranges[j].hi, a->ranges[i].hi) < 0)
			return false;
	}
	return true;
}

bool ts_rs_intersects(const struct ts_range_set *a, struct ts_int lo, struct ts_int hi)
{
	if (ts_int_cmp(lo, hi) > 0)
		return false;
	for (unsigned int i = 0; i < a->nr; i++) {
		if (ts_int_cmp(a->ranges[i].hi, lo) < 0)
			continue;
		if (ts_int_cmp(a->ranges[i].lo, hi) > 0)
			return false;
		return true;
	}
	return false;
}

bool ts_rs_intersects_set(const struct ts_range_set *a, const struct ts_range_set *b)
{
	unsigned int i = 0, j = 0;
	while (i < a->nr && j < b->nr) {
		if (ts_int_cmp(a->ranges[i].hi, b->ranges[j].lo) < 0)
			i++;
		else if (ts_int_cmp(b->ranges[j].hi, a->ranges[i].lo) < 0)
			j++;
		else
			return true;
	}
	return false;
}

bool ts_rs_may_be_zero(const struct ts_range_set *rs)
{
	struct ts_int zero = ts_int_from_u64(0);
	return ts_rs_intersects(rs, zero, zero);
}

bool ts_rs_may_be_nonzero(const struct ts_range_set *rs)
{
	struct ts_int zero = ts_int_from_u64(0);
	if (rs->nr == 0)
		return false;
	if (rs->nr == 1 && ts_int_eq(rs->ranges[0].lo, zero) &&
	    ts_int_eq(rs->ranges[0].hi, zero))
		return false;
	return true;
}

struct ts_range_set ts_rs_closed(const struct ts_domain *dom, struct ts_int lo, struct ts_int hi)
{
	struct ts_range_set out;
	ts_rs_init(&out);
	if (ts_int_cmp(lo, dom->lo) < 0)
		lo = dom->lo;
	if (ts_int_cmp(hi, dom->hi) > 0)
		hi = dom->hi;
	ts_rs_push(&out, lo, hi);
	return out;
}

struct ts_range_set ts_rs_single(const struct ts_domain *dom, struct ts_int v)
{
	return ts_rs_closed(dom, v, v);
}

struct ts_range_set ts_rs_full(const struct ts_domain *dom)
{
	return ts_rs_closed(dom, dom->lo, dom->hi);
}

struct ts_range_set ts_rs_truth(const struct ts_domain *dom, bool truth)
{
	struct ts_int zero = ts_int_from_u64(0);
	if (!truth)
		return ts_rs_single(dom, zero);
	struct ts_range_set out;
	ts_rs_init(&out);
	if (ts_int_cmp(dom->lo, zero) < 0)
		ts_rs_push(&out, dom->lo, ts_int_from_s64(-1));
	if (ts_int_cmp(dom->hi, zero) > 0)
		ts_rs_push(&out, ts_int_from_u64(1), dom->hi);
	return out;
}

struct ts_range_set ts_rs_bool_set(const struct ts_domain *dom, bool can_be_false, bool can_be_true)
{
	struct ts_range_set out;
	ts_rs_init(&out);
	if (can_be_false && can_be_true)
		ts_rs_push(&out, ts_int_from_u64(0), ts_int_from_u64(1));
	else if (can_be_false)
		ts_rs_push(&out, ts_int_from_u64(0), ts_int_from_u64(0));
	else if (can_be_true)
		ts_rs_push(&out, ts_int_from_u64(1), ts_int_from_u64(1));
	struct ts_range_set clipped = ts_rs_reproject(&out, dom);
	ts_rs_free(&out);
	return clipped;
}

struct ts_range_set ts_rs_for_cmp(const struct ts_domain *dom, int cmp_op, struct ts_int k)
{
	switch (cmp_op) {
	case SPECIAL_EQUAL:
		return ts_rs_single(dom, k);
	case SPECIAL_NOTEQUAL: {
		struct ts_range_set eq = ts_rs_single(dom, k);
		struct ts_range_set res = ts_rs_complement(&eq, dom);
		ts_rs_free(&eq);
		return res;
	}
	case '<':
	case SPECIAL_UNSIGNED_LT:
		return ts_rs_closed(dom, dom->lo, ts_int_sub_u64(k, 1));
	case SPECIAL_LTE:
	case SPECIAL_UNSIGNED_LTE:
		return ts_rs_closed(dom, dom->lo, k);
	case '>':
	case SPECIAL_UNSIGNED_GT:
		return ts_rs_closed(dom, ts_int_add_u64(k, 1), dom->hi);
	case SPECIAL_GTE:
	case SPECIAL_UNSIGNED_GTE:
		return ts_rs_closed(dom, k, dom->hi);
	default:
		return ts_rs_full(dom);
	}
}

struct ts_range_set ts_rs_union(const struct ts_range_set *a, const struct ts_range_set *b)
{
	struct ts_range_set out;
	unsigned int i = 0, j = 0;

	ts_rs_init(&out);
	while (i < a->nr || j < b->nr) {
		struct ts_range next;
		if (j >= b->nr || (i < a->nr && ts_int_cmp(a->ranges[i].lo, b->ranges[j].lo) <= 0))
			next = a->ranges[i++];
		else
			next = b->ranges[j++];
		ts_rs_push(&out, next.lo, next.hi);
	}
	return out;
}

struct ts_range_set ts_rs_intersect(const struct ts_range_set *a, const struct ts_range_set *b)
{
	struct ts_range_set out;
	unsigned int i = 0, j = 0;

	ts_rs_init(&out);
	while (i < a->nr && j < b->nr) {
		struct ts_int lo = ts_int_cmp(a->ranges[i].lo, b->ranges[j].lo) > 0
					   ? a->ranges[i].lo : b->ranges[j].lo;
		struct ts_int hi = ts_int_cmp(a->ranges[i].hi, b->ranges[j].hi) < 0
					   ? a->ranges[i].hi : b->ranges[j].hi;
		if (ts_int_cmp(lo, hi) <= 0)
			ts_rs_push(&out, lo, hi);
		if (ts_int_cmp(a->ranges[i].hi, b->ranges[j].hi) < 0)
			i++;
		else
			j++;
	}
	return out;
}

struct ts_range_set ts_rs_complement(const struct ts_range_set *a, const struct ts_domain *dom)
{
	struct ts_range_set out;
	struct ts_int cur = dom->lo;

	ts_rs_init(&out);
	for (unsigned int i = 0; i < a->nr; i++) {
		if (ts_int_cmp(a->ranges[i].hi, dom->lo) < 0)
			continue;
		if (ts_int_cmp(a->ranges[i].lo, dom->hi) > 0)
			break;
		if (ts_int_cmp(cur, a->ranges[i].lo) < 0)
			ts_rs_push(&out, cur, ts_int_sub_u64(a->ranges[i].lo, 1));
		if (ts_int_cmp(a->ranges[i].hi, dom->hi) >= 0)
			return out;
		cur = ts_int_add_u64(a->ranges[i].hi, 1);
	}
	if (ts_int_cmp(cur, dom->hi) <= 0)
		ts_rs_push(&out, cur, dom->hi);
	return out;
}

struct ts_range_set ts_rs_reproject(const struct ts_range_set *a, const struct ts_domain *dom)
{
	struct ts_range_set full = ts_rs_full(dom);
	struct ts_range_set res = ts_rs_intersect(a, &full);
	ts_rs_free(&full);
	return res;
}

void ts_rs_widen(struct ts_range_set *rs, unsigned int max_intervals)
{
	if (rs->nr <= max_intervals || max_intervals == 0)
		return;
	/* Collapse to single bounding interval [min, max], matching Clang IntRangeSet::widen */
	rs->ranges[0].hi = rs->ranges[rs->nr - 1].hi;
	rs->nr = 1;
}

/* ========================================================================
 * Integral casts, bitfields, arithmetic & comparisons on IntRangeSet
 * ======================================================================== */

void ts_switch_promoted_domain(struct symbol *sw_type, const struct ts_domain *sw_dom,
			       unsigned int *promo_bits, bool *promo_unsigned)
{
	unsigned int bits = sw_dom->bits >= (unsigned int)bits_in_int
			    ? sw_dom->bits : (unsigned int)bits_in_int;
	bool is_u = (sw_dom->bits >= (unsigned int)bits_in_int)
		    ? sw_dom->is_unsigned : false;

	if (sw_type) {
		struct symbol *st = unwrap_node(sw_type);
		if (is_bitint_type(sw_type) ||
		    (st && st->type == SYM_FOULED && st->ctype.base_type &&
		     is_bitint_type(st->ctype.base_type))) {
			/* C23 6.3.1.1p2: _BitInt types do not undergo integer promotions */
			bits = sw_dom->bits;
			is_u = sw_dom->is_unsigned;
		} else if (st && st->type == SYM_BITFIELD && st->ctype.base_type &&
			   is_bitint_type(st->ctype.base_type)) {
			struct ts_domain bdom;
			if (ts_domain_for_type(st->ctype.base_type, &bdom)) {
				bits = bdom.bits;
				is_u = bdom.is_unsigned;
			}
		} else if (st && st->type == SYM_BITFIELD &&
			   sw_dom->bits > (unsigned int)bits_in_int) {
			struct ts_domain bdom;
			if (st->ctype.base_type &&
			    ts_domain_for_type(st->ctype.base_type, &bdom)) {
				bits = bdom.bits >= (unsigned int)bits_in_int
				       ? bdom.bits : (unsigned int)bits_in_int;
				is_u = (bdom.bits >= (unsigned int)bits_in_int)
				       ? sw_dom->is_unsigned : false;
			}
		}
	}
	*promo_bits = bits;
	*promo_unsigned = is_u;
}

static int cmp_ts_range(const void *pa, const void *pb)
{
	const struct ts_range *a = pa;
	const struct ts_range *b = pb;
	int c = ts_int_cmp(a->lo, b->lo);
	if (c != 0)
		return c;
	return ts_int_cmp(a->hi, b->hi);
}

static void raw_ranges_push(struct ts_range **raw, unsigned int *nr, unsigned int *cap,
			    struct ts_int lo, struct ts_int hi)
{
	if (*nr == *cap) {
		*cap = *cap ? *cap * 2 : 8;
		*raw = ts_xrealloc(*raw, *cap * sizeof(**raw));
	}
	(*raw)[*nr].lo = lo;
	(*raw)[*nr].hi = hi;
	(*nr)++;
}

static bool push_wrapped_interval(struct ts_range **raw, unsigned int *nr, unsigned int *cap,
				  struct ts_int lo, struct ts_int hi,
				  const struct ts_domain *dst_dom)
{
	/* Map [lo, hi] modulo 2^dst_dom->bits into [dst_dom->lo, dst_dom->hi] */
	struct ts_int span = ts_int_sub(hi, lo);
	struct ts_int width = ts_int_sub(dst_dom->hi, dst_dom->lo); /* 2^bits - 1 */
	if (ts_int_cmp(span, width) >= 0)
		return true;
	struct ts_int mlo = ts_int_trunc(lo, dst_dom->bits, dst_dom->is_unsigned);
	struct ts_int mhi = ts_int_trunc(hi, dst_dom->bits, dst_dom->is_unsigned);
	if (ts_int_cmp(mlo, mhi) <= 0) {
		raw_ranges_push(raw, nr, cap, mlo, mhi);
	} else {
		/* Wrapped around the boundary of dst_dom */
		raw_ranges_push(raw, nr, cap, dst_dom->lo, mhi);
		raw_ranges_push(raw, nr, cap, mlo, dst_dom->hi);
	}
	return false;
}

static struct ts_range_set ts_rs_from_raw(struct ts_range *raw, unsigned int nr)
{
	struct ts_range_set out;
	ts_rs_init(&out);
	if (nr == 0) {
		free(raw);
		return out;
	}
	qsort(raw, nr, sizeof(*raw), cmp_ts_range);
	out.ranges = ts_xmalloc(nr * sizeof(*out.ranges));
	out.cap = nr;
	out.ranges[0] = raw[0];
	out.nr = 1;
	for (unsigned int i = 1; i < nr; i++) {
		struct ts_range *last = &out.ranges[out.nr - 1];
		struct ts_int last_next = ts_int_add_u64(last->hi, 1);
		if (ts_int_cmp(raw[i].lo, last_next) <= 0) {
			if (ts_int_cmp(raw[i].hi, last->hi) > 0)
				last->hi = raw[i].hi;
		} else {
			out.ranges[out.nr++] = raw[i];
		}
	}
	free(raw);
	return out;
}

struct ts_range_set ts_rs_cast(const struct ts_range_set *src, struct symbol *dst_type)
{
	struct ts_domain dom;
	struct ts_range_set out;
	ts_rs_init(&out);
	if (ts_rs_empty(src) || !ts_domain_for_type(dst_type, &dom))
		return out;
	if (ts_is_bool_type(dst_type))
		return ts_rs_bool_set(&dom, ts_rs_may_be_zero(src), ts_rs_may_be_nonzero(src));
	struct ts_range *raw = NULL;
	unsigned int nr = 0, cap = 0;
	for (unsigned int i = 0; i < src->nr; i++) {
		if (push_wrapped_interval(&raw, &nr, &cap,
					  src->ranges[i].lo, src->ranges[i].hi, &dom)) {
			free(raw);
			return ts_rs_full(&dom);
		}
	}
	return ts_rs_from_raw(raw, nr);
}

struct ts_range_set ts_rs_truncate_bitfield(const struct ts_range_set *src, unsigned int bw,
					    struct symbol *field_type,
					    const struct ts_domain *dst_dom)
{
	struct ts_domain bf_dom;
	struct ts_range_set tmp, out;
	struct symbol *t = field_type;
	ts_rs_init(&tmp);
	if (ts_rs_empty(src) || bw == 0 || !t)
		return tmp;
	if (ts_is_bool_type(t)) {
		out = ts_rs_bool_set(dst_dom, ts_rs_may_be_zero(src), ts_rs_may_be_nonzero(src));
		return out;
	}
	bool is_u = false;
	while (t) {
		if (t->ctype.modifiers & MOD_UNSIGNED) {
			is_u = true;
			break;
		}
		if (t->type == SYM_NODE) {
			t = t->ctype.base_type;
			continue;
		}
		break;
	}
	bf_dom = make_domain(bw, is_u);
	struct ts_range *raw = NULL;
	unsigned int nr = 0, cap = 0;
	bool full = false;
	for (unsigned int i = 0; i < src->nr; i++) {
		if (push_wrapped_interval(&raw, &nr, &cap,
					  src->ranges[i].lo, src->ranges[i].hi, &bf_dom)) {
			full = true;
			break;
		}
	}
	if (full) {
		free(raw);
		tmp = ts_rs_full(&bf_dom);
	} else {
		tmp = ts_rs_from_raw(raw, nr);
	}
	out = ts_rs_reproject(&tmp, dst_dom);
	ts_rs_free(&tmp);
	return out;
}

struct ts_range_set ts_rs_negate(const struct ts_range_set *src, struct symbol *res_type)
{
	struct ts_domain dom;
	struct ts_range_set out;
	ts_rs_init(&out);
	if (ts_rs_empty(src) || !ts_domain_for_type(res_type, &dom))
		return out;
	struct ts_range *raw = NULL;
	unsigned int nr = 0, cap = 0;
	for (unsigned int i = 0; i < src->nr; i++) {
		struct ts_int nlo = ts_int_neg(src->ranges[i].hi);
		struct ts_int nhi = ts_int_neg(src->ranges[i].lo);
		if (push_wrapped_interval(&raw, &nr, &cap, nlo, nhi, &dom)) {
			free(raw);
			return ts_rs_full(&dom);
		}
	}
	return ts_rs_from_raw(raw, nr);
}

struct ts_range_set ts_rs_add_const(const struct ts_range_set *src, struct ts_int k, bool subtract,
				    struct symbol *res_type)
{
	struct ts_domain dom;
	struct ts_range_set out;
	ts_rs_init(&out);
	if (ts_rs_empty(src) || !ts_domain_for_type(res_type, &dom))
		return out;
	struct ts_int delta = subtract ? ts_int_neg(k) : k;
	struct ts_range *raw = NULL;
	unsigned int nr = 0, cap = 0;
	for (unsigned int i = 0; i < src->nr; i++) {
		struct ts_int lo = ts_int_add(src->ranges[i].lo, delta);
		struct ts_int hi = ts_int_add(src->ranges[i].hi, delta);
		if (push_wrapped_interval(&raw, &nr, &cap, lo, hi, &dom)) {
			free(raw);
			return ts_rs_full(&dom);
		}
	}
	return ts_rs_from_raw(raw, nr);
}

struct ts_range_set ts_rs_sub_from_const(struct ts_int k, const struct ts_range_set *src,
					 struct symbol *res_type)
{
	struct ts_domain dom;
	struct ts_range_set out;
	ts_rs_init(&out);
	if (ts_rs_empty(src) || !ts_domain_for_type(res_type, &dom))
		return out;
	struct ts_range *raw = NULL;
	unsigned int nr = 0, cap = 0;
	for (unsigned int i = 0; i < src->nr; i++) {
		struct ts_int lo = ts_int_sub(k, src->ranges[i].hi);
		struct ts_int hi = ts_int_sub(k, src->ranges[i].lo);
		if (push_wrapped_interval(&raw, &nr, &cap, lo, hi, &dom)) {
			free(raw);
			return ts_rs_full(&dom);
		}
	}
	return ts_rs_from_raw(raw, nr);
}

bool ts_fold_int_binop(int op, struct ts_int l, struct ts_int r, struct symbol *res_type,
		       struct ts_int *out)
{
	struct ts_domain dom;
	struct ts_int v;

	if (!ts_domain_for_type(res_type, &dom))
		return false;

	switch (op) {
	case '+':
		v = ts_int_add(l, r);
		break;
	case '-':
		v = ts_int_sub(l, r);
		break;
	case '*':
		v = ts_int_mul(l, r);
		break;
	case '/': {
		struct ts_int q;
		l = ts_int_trunc(l, dom.bits, dom.is_unsigned);
		r = ts_int_trunc(r, dom.bits, dom.is_unsigned);
		if (!ts_int_divmod(l, r, &q, NULL))
			return false;
		if (!dom.is_unsigned &&
		    (ts_int_cmp(q, dom.lo) < 0 || ts_int_cmp(q, dom.hi) > 0))
			return false;
		v = q;
		break;
	}
	case '%': {
		struct ts_int q, rem;
		l = ts_int_trunc(l, dom.bits, dom.is_unsigned);
		r = ts_int_trunc(r, dom.bits, dom.is_unsigned);
		if (!ts_int_divmod(l, r, &q, &rem))
			return false;
		if (!dom.is_unsigned &&
		    (ts_int_cmp(q, dom.lo) < 0 || ts_int_cmp(q, dom.hi) > 0))
			return false;
		v = rem;
		break;
	}
	case '&':
		v = ts_int_and(l, r);
		break;
	case '|':
		v = ts_int_or(l, r);
		break;
	case '^':
		v = ts_int_xor(l, r);
		break;
	case SPECIAL_LEFTSHIFT:
		if (ts_int_is_neg(r) || ts_int_cmp(r, ts_int_from_u64(dom.bits)) >= 0)
			return false;
		v = ts_int_shl(l, (unsigned int)r.w[0]);
		break;
	case SPECIAL_RIGHTSHIFT:
		if (ts_int_is_neg(r) || ts_int_cmp(r, ts_int_from_u64(dom.bits)) >= 0)
			return false;
		if (dom.is_unsigned)
			v = ts_int_shr_u(ts_int_trunc(l, dom.bits, true), (unsigned int)r.w[0]);
		else
			v = ts_int_shr_s(ts_int_trunc(l, dom.bits, false), (unsigned int)r.w[0]);
		break;
	default:
		return false;
	}

	if (ts_is_bool_type(res_type))
		*out = ts_int_from_u64(ts_int_is_zero(v) ? 0 : 1);
	else
		*out = ts_int_trunc(v, dom.bits, dom.is_unsigned);
	return true;
}

struct ts_range_set ts_rs_compare(int cmp_op, const struct ts_range_set *l,
				  const struct ts_range_set *r, const struct ts_domain *res_dom)
{
	if (ts_rs_empty(l) || ts_rs_empty(r)) {
		struct ts_range_set empty;
		ts_rs_init(&empty);
		return empty;
	}
	struct ts_int lmin = l->ranges[0].lo;
	struct ts_int lmax = l->ranges[l->nr - 1].hi;
	struct ts_int rmin = r->ranges[0].lo;
	struct ts_int rmax = r->ranges[r->nr - 1].hi;
	bool can_t = false, can_f = false;

	switch (cmp_op) {
	case SPECIAL_EQUAL: {
		struct ts_int lv, rv;
		can_t = ts_rs_intersects_set(l, r);
		can_f = !(ts_rs_is_single(l, &lv) && ts_rs_is_single(r, &rv) && ts_int_eq(lv, rv));
		break;
	}
	case SPECIAL_NOTEQUAL: {
		struct ts_int lv, rv;
		can_f = ts_rs_intersects_set(l, r);
		can_t = !(ts_rs_is_single(l, &lv) && ts_rs_is_single(r, &rv) && ts_int_eq(lv, rv));
		break;
	}
	case '<':
	case SPECIAL_UNSIGNED_LT:
		can_t = ts_int_cmp(lmin, rmax) < 0;
		can_f = ts_int_cmp(lmax, rmin) >= 0;
		break;
	case SPECIAL_LTE:
	case SPECIAL_UNSIGNED_LTE:
		can_t = ts_int_cmp(lmin, rmax) <= 0;
		can_f = ts_int_cmp(lmax, rmin) > 0;
		break;
	case '>':
	case SPECIAL_UNSIGNED_GT:
		can_t = ts_int_cmp(lmax, rmin) > 0;
		can_f = ts_int_cmp(lmin, rmax) <= 0;
		break;
	case SPECIAL_GTE:
	case SPECIAL_UNSIGNED_GTE:
		can_t = ts_int_cmp(lmax, rmin) >= 0;
		can_f = ts_int_cmp(lmin, rmax) < 0;
		break;
	default:
		can_t = true;
		can_f = true;
		break;
	}
	return ts_rs_bool_set(res_dom, can_f, can_t);
}

/* ========================================================================
 * Exact C integer constant expression evaluator
 * ======================================================================== */

#define TS_MAX_CONST_EVAL_STEPS 4096U
#define TS_CONST_CACHE_MAX 64U

enum ts_const_eval_mode {
	TS_EVAL_RUNTIME_CONST = 0,
	TS_EVAL_STRICT_ICE = 1,
	TS_EVAL_BUILTIN_CONST_P_STRICT = 2,
	TS_EVAL_BUILTIN_CONST_P_RT = 3,
};

static inline bool eval_mode_is_bcp(enum ts_const_eval_mode eval_mode)
{
	return eval_mode == TS_EVAL_BUILTIN_CONST_P_STRICT ||
	       eval_mode == TS_EVAL_BUILTIN_CONST_P_RT;
}

enum ts_const_cache_mode {
	TS_CC_RUNTIME = 0,
	TS_CC_STRICT_ICE = 1,
	TS_CC_BUILTIN_CONST_P_STRICT = 2,
	TS_CC_BUILTIN_CONST_P_RT = 3,
	TS_CC_VALID_ICE = 4,
	TS_CC_CONST_FLOAT_STRICT = 5,
	TS_CC_CONST_FLOAT_RT = 6,
	TS_CC_CONST_FLOAT_BCP_STRICT = 7,
	TS_CC_CONST_FLOAT_BCP_RT = 8,
};

static unsigned char const_cache_mode_for_eval(enum ts_const_eval_mode eval_mode)
{
	switch (eval_mode) {
	case TS_EVAL_STRICT_ICE:
		return TS_CC_STRICT_ICE;
	case TS_EVAL_BUILTIN_CONST_P_STRICT:
		return TS_CC_BUILTIN_CONST_P_STRICT;
	case TS_EVAL_BUILTIN_CONST_P_RT:
		return TS_CC_BUILTIN_CONST_P_RT;
	default:
		return TS_CC_RUNTIME;
	}
}

static unsigned char const_cache_mode_for_float(enum ts_const_eval_mode eval_mode)
{
	switch (eval_mode) {
	case TS_EVAL_STRICT_ICE:
		return TS_CC_CONST_FLOAT_STRICT;
	case TS_EVAL_BUILTIN_CONST_P_STRICT:
		return TS_CC_CONST_FLOAT_BCP_STRICT;
	case TS_EVAL_BUILTIN_CONST_P_RT:
		return TS_CC_CONST_FLOAT_BCP_RT;
	default:
		return TS_CC_CONST_FLOAT_RT;
	}
}

struct ts_const_cache_entry {
	struct symbol *sym;
	unsigned char mode;
	bool in_progress;
	bool ok;
	bool is_bool;
	union {
		struct ts_int val;
		long double fval;
	} u;
};

struct ts_const_eval_ctx {
	unsigned int steps;
	bool limit_exceeded;
	unsigned int nr_cache;
	struct ts_const_cache_entry cache[TS_CONST_CACHE_MAX];
};

static int const_cache_alloc(struct ts_const_eval_ctx *ctx,
			     struct symbol *sym, unsigned char mode)
{
	unsigned int i;

	for (i = 0; i < ctx->nr_cache; i++) {
		if (!ctx->cache[i].sym)
			goto init;
	}
	if (ctx->nr_cache >= TS_CONST_CACHE_MAX)
		return -1;
	i = ctx->nr_cache++;
init:
	ctx->cache[i].sym = sym;
	ctx->cache[i].mode = mode;
	ctx->cache[i].in_progress = true;
	ctx->cache[i].ok = false;
	return (int)i;
}

static void const_cache_invalidate(struct ts_const_eval_ctx *ctx, unsigned int idx)
{
	ctx->cache[idx].sym = NULL;
	while (ctx->nr_cache > 0 && !ctx->cache[ctx->nr_cache - 1].sym)
		ctx->nr_cache--;
}

static bool const_eval_step(struct ts_const_eval_ctx *ctx, int depth)
{
	if (depth > 64) {
		if (ctx)
			ctx->limit_exceeded = true;
		return false;
	}
	if (ctx) {
		if (ctx->steps >= TS_MAX_CONST_EVAL_STEPS) {
			ctx->limit_exceeded = true;
			return false;
		}
		ctx->steps++;
	}
	return true;
}

static bool eval_const_expr(struct expression *expr, struct ts_int *out, bool *is_bool,
			    enum ts_const_eval_mode eval_mode, int depth,
			    struct ts_const_eval_ctx *ctx);
static bool is_valid_ice_syntax(struct expression *expr, int depth,
				struct ts_const_eval_ctx *ctx);
static bool eval_const_float_expr(struct expression *e, bool allow_int,
				  enum ts_const_eval_mode eval_mode, int depth,
				  struct ts_const_eval_ctx *ctx,
				  long double *val_out);
static bool is_const_p_literal(struct expression *a0,
			       enum ts_const_eval_mode eval_mode, int depth,
			       struct ts_const_eval_ctx *ctx);

static bool eval_const_sym_init(struct symbol *sym, struct ts_int *out, bool *is_bool,
				enum ts_const_eval_mode eval_mode, int depth,
				struct ts_const_eval_ctx *ctx)
{
	unsigned char mode = const_cache_mode_for_eval(eval_mode);
	unsigned int i;
	int slot;

	if (!sym || !sym->initializer)
		return false;
	if (!ctx)
		return eval_const_expr(sym->initializer, out, is_bool, eval_mode,
				       depth + 1, NULL);

	for (i = 0; i < ctx->nr_cache; i++) {
		struct ts_const_cache_entry *e = &ctx->cache[i];
		if (e->sym == sym && e->mode == mode) {
			if (e->in_progress || !e->ok)
				return false;
			*out = e->u.val;
			if (is_bool)
				*is_bool = e->is_bool;
			return true;
		}
	}

	slot = const_cache_alloc(ctx, sym, mode);
	if (slot >= 0) {
		unsigned int idx = (unsigned int)slot;
		struct ts_int val = { { 0 } };
		bool ib = false;
		bool ok;

		ok = eval_const_expr(sym->initializer, &val, &ib, eval_mode,
				     depth + 1, ctx);
		ctx->cache[idx].in_progress = false;
		if (ctx->limit_exceeded) {
			const_cache_invalidate(ctx, idx);
			return false;
		}
		ctx->cache[idx].ok = ok;
		ctx->cache[idx].is_bool = ib;
		ctx->cache[idx].u.val = val;
		if (!ok)
			return false;
		*out = val;
		if (is_bool)
			*is_bool = ib;
		return true;
	}

	return eval_const_expr(sym->initializer, out, is_bool, eval_mode,
			       depth + 1, ctx);
}

static bool is_valid_ice_sym_init(struct symbol *sym, int depth,
				  struct ts_const_eval_ctx *ctx)
{
	unsigned int i;
	int slot;

	if (!sym || !sym->initializer)
		return false;
	if (!ctx)
		return is_valid_ice_syntax(sym->initializer, depth + 1, NULL);

	for (i = 0; i < ctx->nr_cache; i++) {
		struct ts_const_cache_entry *e = &ctx->cache[i];
		if (e->sym == sym && e->mode == TS_CC_VALID_ICE)
			return !e->in_progress && e->ok;
	}

	slot = const_cache_alloc(ctx, sym, TS_CC_VALID_ICE);
	if (slot >= 0) {
		unsigned int idx = (unsigned int)slot;
		bool ok;

		ok = is_valid_ice_syntax(sym->initializer, depth + 1, ctx);
		ctx->cache[idx].in_progress = false;
		if (ctx->limit_exceeded) {
			const_cache_invalidate(ctx, idx);
			return false;
		}
		ctx->cache[idx].ok = ok;
		return ok;
	}

	return is_valid_ice_syntax(sym->initializer, depth + 1, ctx);
}

static bool eval_const_float_sym_init(struct symbol *sym,
				      enum ts_const_eval_mode eval_mode,
				      int depth,
				      struct ts_const_eval_ctx *ctx,
				      long double *val_out)
{
	unsigned char mode = const_cache_mode_for_float(eval_mode);
	unsigned int i;
	int slot;
	bool ok;

	if (!sym || !sym->initializer || sym->expanding)
		return false;
	if (!ctx) {
		sym->expanding = 1;
		ok = eval_const_float_expr(sym->initializer, true, eval_mode,
					   depth + 1, NULL, val_out);
		sym->expanding = 0;
		return ok;
	}

	for (i = 0; i < ctx->nr_cache; i++) {
		struct ts_const_cache_entry *e = &ctx->cache[i];
		if (e->sym == sym && e->mode == mode) {
			if (e->in_progress || !e->ok)
				return false;
			if (val_out)
				*val_out = e->u.fval;
			return true;
		}
	}

	slot = const_cache_alloc(ctx, sym, mode);
	if (slot >= 0) {
		unsigned int idx = (unsigned int)slot;
		long double fv = 0.0L;

		sym->expanding = 1;
		ok = eval_const_float_expr(sym->initializer, true, eval_mode,
					   depth + 1, ctx, &fv);
		sym->expanding = 0;
		ctx->cache[idx].in_progress = false;
		if (ctx->limit_exceeded) {
			const_cache_invalidate(ctx, idx);
			return false;
		}
		ctx->cache[idx].ok = ok;
		ctx->cache[idx].u.fval = fv;
		if (!ok)
			return false;
		if (val_out)
			*val_out = fv;
		return true;
	}

	sym->expanding = 1;
	ok = eval_const_float_expr(sym->initializer, true, eval_mode,
				   depth + 1, ctx, val_out);
	sym->expanding = 0;
	return ok;
}

static long double ts_int_to_ldouble(struct ts_int v)
{
	const long double two64 = 18446744073709551616.0L;
	bool neg = ts_int_is_neg(v);
	struct ts_int mag = neg ? ts_int_neg(v) : v;
	long double r;

	r = (long double)mag.w[2] * two64 * two64 +
	    (long double)mag.w[1] * two64 +
	    (long double)mag.w[0];
	return neg ? -r : r;
}

static long double truncate_float_type(long double v, struct symbol *type)
{
	struct symbol *b = type ? cbase_type(type) : NULL;

	if (v != v || (v - v) != 0.0L)
		return v;
	if (b == &float_ctype) {
		if (v > (long double)FLT_MAX)
			return __builtin_huge_vall();
		if (v < -(long double)FLT_MAX)
			return -__builtin_huge_vall();
		return (long double)(float)v;
	}
	if (b == &double_ctype) {
		if (v > (long double)DBL_MAX)
			return __builtin_huge_vall();
		if (v < -(long double)DBL_MAX)
			return -__builtin_huge_vall();
		return (long double)(double)v;
	}
	return v;
}

static bool unwrap_fvalue_operand(struct expression *e, long double *val_out,
				  unsigned char *flags_out, int depth,
				  struct ts_const_eval_ctx *ctx)
{
	bool neg = false;
	unsigned char outer_flags = CEF_NONE;
	bool have_outer = false;

	if (depth > 64) {
		if (ctx)
			ctx->limit_exceeded = true;
		return false;
	}

	while (e) {
		if (e->type == EXPR_PREOP && e->op == '(') {
			e = e->unop;
			continue;
		}
		if (!have_outer) {
			outer_flags = e->flags;
			have_outer = true;
		}
		if (e->type == EXPR_PREOP && (e->op == '+' || e->op == '-')) {
			if (e->op == '-')
				neg = !neg;
			e = e->unop;
			continue;
		}
		if (e->type == EXPR_PREOP && e->op == '*' && e->ts_is_lval_deref &&
		    e->unop && e->unop->type == EXPR_SYMBOL) {
			struct symbol *sym = e->unop->symbol;
			struct symbol *bt;
			long double sv;

			if (!sym || !(sym->ctype.modifiers & MOD_CONSTEXPR) ||
			    !sym->initializer)
				return false;
			bt = cbase_type(sym);
			if (!bt || !is_float_type(bt))
				return false;
			if (!eval_const_float_sym_init(sym, TS_EVAL_STRICT_ICE,
						       depth, ctx, &sv))
				return false;
			sv = truncate_float_type(sv, sym);
			if (val_out)
				*val_out = neg ? -sv : sv;
			if (flags_out)
				*flags_out = outer_flags | CEF_SET_FLOAT;
			return true;
		}
		break;
	}
	if (!e || e->type != EXPR_FVALUE)
		return false;
	if (val_out)
		*val_out = neg ? -e->fvalue : e->fvalue;
	if (flags_out)
		*flags_out = outer_flags |
			     (((e->flags & CEF_FLOAT) || e->ts_is_unary_plus) ? CEF_FLOAT : 0);
	return true;
}

static struct symbol *string_literal_sym(struct expression *cur)
{
	while (cur && cur->type == EXPR_PREOP && cur->op == '(')
		cur = cur->unop;
	if (!cur)
		return NULL;
	if (cur->type == EXPR_SYMBOL && cur->symbol && cur->symbol->string)
		return cur->symbol;
	if (cur->type == EXPR_PREOP && cur->op == '*' &&
	    cur->unop && cur->unop->type == EXPR_SYMBOL &&
	    cur->unop->symbol && cur->unop->symbol->string)
		return cur->unop->symbol;
	if (cur->ts_is_array_decay && expr_ts_orig_base(cur) &&
	    expr_ts_orig_base(cur) != cur)
		return string_literal_sym(expr_ts_orig_base(cur));
	return NULL;
}

static bool eval_const_string_deref(struct expression *cur,
				    enum ts_const_eval_mode eval_mode, int depth,
				    struct ts_const_eval_ctx *ctx,
				    struct ts_int *out)
{
	struct expression *ptr, *idx_expr = NULL;
	struct symbol *sym;
	struct ts_int off = ts_int_from_u64(0);
	unsigned int sym_bytes, elem_bytes;
	int op = 0;

	while (cur) {
		if (cur->type == EXPR_PREOP && cur->op == '(')
			cur = cur->unop;
		else if (!out && cur->type == EXPR_IMPLIED_CAST && cur->ctype &&
			 is_int_or_enum_sym(cur->ctype))
			cur = cur->cast_expression;
		else
			break;
	}
	if (!cur || cur->type != EXPR_PREOP || cur->op != '*' ||
	    cur->ts_is_lval_deref || !cur->ctype || cur->ctype->bit_size <= 0)
		return false;
	if (cur->ctype->ctype.modifiers & MOD_VOLATILE)
		return false;
	ptr = cur->unop;
	while (ptr && ptr->type == EXPR_PREOP && ptr->op == '(')
		ptr = ptr->unop;
	if (!ptr)
		return false;
	if (ptr->type == EXPR_BINOP && (ptr->op == '+' || ptr->op == '-')) {
		op = ptr->op;
		idx_expr = ptr->right;
		ptr = ptr->left;
	}
	sym = string_literal_sym(ptr);
	if (!sym || sym->bit_size <= 0)
		return false;
	if (idx_expr) {
		if (!eval_const_expr(idx_expr, &off, NULL, eval_mode,
				     depth + 1, ctx))
			return false;
		if (op == '-')
			off = ts_int_neg(off);
	}
	sym_bytes = (unsigned int)bits_to_bytes(sym->bit_size);
	elem_bytes = (unsigned int)bits_to_bytes(cur->ctype->bit_size);
	if (!elem_bytes || elem_bytes > sym_bytes || ts_int_is_neg(off) ||
	    ts_int_cmp(off, ts_int_from_u64(sym_bytes - elem_bytes)) > 0 ||
	    (off.w[0] % elem_bytes) != 0)
		return false;
	if (!out)
		return true;
	if (elem_bytes != 1 || cur->ctype->bit_size != bits_in_char ||
	    !is_int_or_enum_sym(cur->ctype))
		return false;
	if (!sym->initializer || sym->initializer->type != EXPR_STRING ||
	    sym->initializer->wide || !sym->initializer->string ||
	    sym->initializer->string->length != sym_bytes ||
	    off.w[0] >= sym->initializer->string->length)
		return false;
	struct ts_domain dom;
	if (!ts_domain_for_type(cur->ctype, &dom))
		return false;
	unsigned char byte = (unsigned char)sym->initializer->string->data[off.w[0]];
	*out = ts_int_trunc(ts_int_from_u64(byte), dom.bits, dom.is_unsigned);
	return true;
}

static bool is_const_string_deref(struct expression *cur,
				  enum ts_const_eval_mode eval_mode, int depth,
				  struct ts_const_eval_ctx *ctx)
{
	return eval_const_string_deref(cur, eval_mode, depth, ctx, NULL);
}

static bool is_string_literal_node(struct expression *cur)
{
	if (!cur)
		return false;
	if (cur->type == EXPR_STRING)
		return true;
	if (cur->type == EXPR_SYMBOL && cur->symbol && cur->symbol->string)
		return true;
	if (cur->type == EXPR_PREOP && cur->op == '*' &&
	    cur->unop && cur->unop->type == EXPR_SYMBOL &&
	    cur->unop->symbol && cur->unop->symbol->string)
		return true;
	if (cur->ts_is_array_decay && expr_ts_orig_base(cur) &&
	    expr_ts_orig_base(cur) != cur)
		return is_string_literal_node(expr_ts_orig_base(cur));
	return false;
}

static bool is_builtin_constant_p_call(struct expression *e)
{
	struct symbol *fn;

	if (!e || e->type != EXPR_CALL || !e->fn || !e->args)
		return false;
	fn = e->fn->ctype;
	if (!fn || fn->type != SYM_NODE || !fn->builtin || !fn->ident)
		return false;
	return !strcmp(fn->ident->name, "__builtin_constant_p") &&
	       expression_list_size(e->args) == 1 &&
	       first_expression(e->args) != NULL;
}

static bool is_const_comma_lhs(struct expression *lhs,
			       enum ts_const_eval_mode eval_mode, int depth,
			       struct ts_const_eval_ctx *ctx)
{
	struct ts_int ignored;

	while (lhs) {
		if (lhs->type == EXPR_PREOP && lhs->op == '(') {
			lhs = lhs->unop;
			continue;
		}
		if ((lhs->type == EXPR_CAST || lhs->type == EXPR_FORCE_CAST) &&
		    lhs->ctype && is_void_type(lhs->ctype)) {
			lhs = lhs->cast_expression;
			continue;
		}
		break;
	}
	if (!lhs)
		return false;
	if (eval_const_expr(lhs, &ignored, NULL, eval_mode, depth + 1, ctx))
		return true;
	if (ctx && ctx->limit_exceeded)
		return false;
	return is_const_p_literal(lhs, eval_mode, depth + 1, ctx);
}

static bool eval_float_compare_op(int op, long double l, long double r,
				  bool *res_out)
{
	switch (op) {
	case SPECIAL_EQUAL:    *res_out = (l == r); return true;
	case SPECIAL_NOTEQUAL: *res_out = (l != r); return true;
	case '<':              *res_out = (l < r);  return true;
	case SPECIAL_LTE:      *res_out = (l <= r); return true;
	case '>':              *res_out = (l > r);  return true;
	case SPECIAL_GTE:      *res_out = (l >= r); return true;
	default:               return false;
	}
}

static bool is_float_compare_expr(struct expression *expr)
{
	return expr && expr->type == EXPR_COMPARE &&
	       ((expr->left && expr->left->ctype && is_float_type(expr->left->ctype)) ||
		(expr->right && expr->right->ctype && is_float_type(expr->right->ctype)));
}

static bool eval_const_float_compare(struct expression *expr,
				     enum ts_const_eval_mode eval_mode,
				     int depth,
				     struct ts_const_eval_ctx *ctx,
				     bool *res_out)
{
	long double lv, rv;

	while (expr && expr->type == EXPR_PREOP && expr->op == '(')
		expr = expr->unop;
	if (!is_float_compare_expr(expr))
		return false;
	if (!eval_const_float_expr(expr->left, true, eval_mode, depth + 1, ctx, &lv) ||
	    !eval_const_float_expr(expr->right, true, eval_mode, depth + 1, ctx, &rv))
		return false;
	return eval_float_compare_op(expr->op, lv, rv, res_out);
}

static bool eval_const_float_expr(struct expression *e, bool allow_int,
				  enum ts_const_eval_mode eval_mode, int depth,
				  struct ts_const_eval_ctx *ctx,
				  long double *val_out)
{
	if (!e || !const_eval_step(ctx, depth))
		return false;
	if (allow_int && e->ctype && is_int_or_enum_sym(e->ctype)) {
		struct ts_int iv;

		if (eval_const_expr(e, &iv, NULL, eval_mode, depth + 1, ctx)) {
			if (val_out)
				*val_out = ts_int_to_ldouble(iv);
			return true;
		}
		if (ctx && ctx->limit_exceeded)
			return false;
	}
	switch (e->type) {
	case EXPR_FVALUE:
		if (val_out)
			*val_out = truncate_float_type(e->fvalue, e->ctype);
		return true;
	case EXPR_PREOP:
		if (e->op == '(')
			return eval_const_float_expr(e->unop, allow_int, eval_mode,
						     depth + 1, ctx, val_out);
		if ((e->op == '+' || e->op == '-') && e->ctype && is_float_type(e->ctype)) {
			long double sv;

			if (!eval_const_float_expr(e->unop, true, eval_mode,
						   depth + 1, ctx, &sv))
				return false;
			if (val_out)
				*val_out = truncate_float_type(e->op == '-' ? -sv : sv,
							       e->ctype);
			return true;
		}
		if (e->op == '*' && e->ts_is_lval_deref &&
		    e->unop && e->unop->type == EXPR_SYMBOL) {
			struct symbol *sym = e->unop->symbol;
			struct symbol *bt = sym ? cbase_type(sym) : NULL;
			long double sv;

			if (!sym || !(sym->ctype.modifiers & MOD_CONSTEXPR) ||
			    !sym->initializer || !bt || !is_float_type(bt))
				return false;
			if (!eval_const_float_sym_init(sym, eval_mode,
						       depth, ctx, &sv))
				return false;
			if (val_out)
				*val_out = truncate_float_type(sv, sym);
			return true;
		}
		return false;
	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST:
		if (e->ctype && is_float_type(e->ctype)) {
			long double sv;

			if (!eval_const_float_expr(e->cast_expression, true,
						   eval_mode, depth + 1, ctx, &sv))
				return false;
			if (val_out)
				*val_out = truncate_float_type(sv, e->ctype);
			return true;
		}
		return false;
	case EXPR_BINOP:
		if (!e->ctype || !is_float_type(e->ctype))
			return false;
		switch (e->op) {
		case '+':
		case '-':
		case '*':
		case '/': {
			long double lv, rv, res;

			if (!eval_const_float_expr(e->left, true, eval_mode,
						   depth + 1, ctx, &lv) ||
			    !eval_const_float_expr(e->right, true, eval_mode,
						   depth + 1, ctx, &rv))
				return false;
			switch (e->op) {
			case '+': res = lv + rv; break;
			case '-': res = lv - rv; break;
			case '*': res = lv * rv; break;
			case '/':
				if (rv == 0.0L) {
					if (lv != lv || lv == 0.0L) {
						res = __builtin_nanl("");
					} else {
						bool neg = !!__builtin_signbit(lv) ^
							   !!__builtin_signbit(rv);
						res = neg ? -__builtin_huge_vall()
							  : __builtin_huge_vall();
					}
				} else {
					res = lv / rv;
				}
				break;
			default:
				return false;
			}
			if (val_out)
				*val_out = truncate_float_type(res, e->ctype);
			return true;
		}
		default:
			return false;
		}
	case EXPR_COMPARE: {
		bool fres = false;

		if (!eval_const_float_compare(e, eval_mode, depth, ctx, &fres))
			return false;
		if (val_out)
			*val_out = fres ? 1.0L : 0.0L;
		return true;
	}
	case EXPR_CONDITIONAL:
	case EXPR_SELECT: {
		struct ts_int c;
		long double fv, res;
		bool fres = false;
		struct expression *arm;

		if (!e->ctype || !is_float_type(e->ctype))
			return false;
		if (eval_const_expr(e->conditional, &c, NULL, eval_mode, depth + 1, ctx)) {
			if (!ts_int_is_zero(c)) {
				if (!e->cond_true) {
					if (val_out)
						*val_out = truncate_float_type(
							ts_int_to_ldouble(c), e->ctype);
					return true;
				}
				arm = e->cond_true;
			} else {
				arm = e->cond_false;
			}
		} else if (ctx && ctx->limit_exceeded) {
			return false;
		} else if (eval_const_float_compare(e->conditional, eval_mode,
						    depth + 1, ctx, &fres)) {
			if (fres && !e->cond_true) {
				if (val_out)
					*val_out = truncate_float_type(1.0L, e->ctype);
				return true;
			}
			arm = fres ? e->cond_true : e->cond_false;
		} else if (ctx && ctx->limit_exceeded) {
			return false;
		} else if (eval_const_float_expr(e->conditional, false, eval_mode,
						 depth + 1, ctx, &fv)) {
			if (fv != 0.0L) {
				if (!e->cond_true) {
					if (val_out)
						*val_out = truncate_float_type(fv, e->ctype);
					return true;
				}
				arm = e->cond_true;
			} else {
				arm = e->cond_false;
			}
		} else {
			return false;
		}
		if (!eval_const_float_expr(arm, true, eval_mode, depth + 1, ctx, &res))
			return false;
		if (val_out)
			*val_out = truncate_float_type(res, e->ctype);
		return true;
	}
	case EXPR_COMMA:
		if (eval_mode == TS_EVAL_STRICT_ICE ||
		    eval_mode == TS_EVAL_BUILTIN_CONST_P_RT)
			return false;
		if (!is_const_comma_lhs(e->left, eval_mode, depth, ctx))
			return false;
		return eval_const_float_expr(e->right, allow_int, eval_mode,
					     depth + 1, ctx, val_out);
	default:
		return false;
	}
}

static bool is_const_p_literal(struct expression *a0,
			       enum ts_const_eval_mode eval_mode, int depth,
			       struct ts_const_eval_ctx *ctx)
{
	struct expression *cur = a0;
	bool stripped_ptr_cast = false;

	if (!cur || !const_eval_step(ctx, depth))
		return false;

	while (cur) {
		if (cur->type == EXPR_PREOP && cur->op == '(') {
			cur = cur->unop;
			continue;
		}
		if ((cur->type == EXPR_IMPLIED_CAST || cur->type == EXPR_CAST ||
		     cur->type == EXPR_FORCE_CAST) &&
		    cur->ctype && is_ptr_sym(cur->ctype)) {
			stripped_ptr_cast = true;
			cur = cur->cast_expression;
			continue;
		}
		break;
	}
	if (!cur)
		return false;
	if (is_string_literal_node(cur) || is_builtin_constant_p_call(cur))
		return true;
	if (!stripped_ptr_cast && is_const_string_deref(cur, eval_mode, depth, ctx))
		return true;
	if (cur->type == EXPR_COMMA && eval_mode != TS_EVAL_STRICT_ICE &&
	    eval_mode != TS_EVAL_BUILTIN_CONST_P_RT &&
	    (!stripped_ptr_cast ||
	     (cur->ctype && (is_ptr_sym(cur->ctype) ||
			     cbase_type(cur->ctype) == &nullptr_ctype)))) {
		struct ts_int c;

		if (!is_const_comma_lhs(cur->left, eval_mode, depth, ctx))
			return false;
		return eval_const_expr(cur->right, &c, NULL, eval_mode, depth + 1, ctx) ||
		       (!(ctx && ctx->limit_exceeded) &&
			is_const_p_literal(cur->right, eval_mode, depth + 1, ctx));
	}
	if ((cur->type == EXPR_CONDITIONAL || cur->type == EXPR_SELECT) &&
	    (!stripped_ptr_cast ||
	     (cur->ctype && (is_ptr_sym(cur->ctype) ||
			     cbase_type(cur->ctype) == &nullptr_ctype)))) {
		struct ts_int c;
		struct expression *arm = NULL;
		if (eval_const_expr(cur->conditional, &c, NULL, eval_mode, depth + 1, ctx)) {
			if (!ts_int_is_zero(c)) {
				if (!cur->cond_true)
					return true;
				arm = cur->cond_true;
			} else {
				arm = cur->cond_false;
			}
		} else if (!(ctx && ctx->limit_exceeded)) {
			long double fv;
			if (eval_const_float_expr(cur->conditional, false, eval_mode,
						  depth + 1, ctx, &fv)) {
				if (fv != 0.0L) {
					if (!cur->cond_true)
						return true;
					arm = cur->cond_true;
				} else {
					arm = cur->cond_false;
				}
			} else if (!(ctx && ctx->limit_exceeded)) {
				struct expression *sc = cur->conditional;
				while (sc) {
					if (sc->type == EXPR_PREOP && sc->op == '(') {
						sc = sc->unop;
						continue;
					}
					if ((sc->type == EXPR_IMPLIED_CAST ||
					     sc->type == EXPR_CAST ||
					     sc->type == EXPR_FORCE_CAST) &&
					    sc->ctype && is_ptr_sym(sc->ctype)) {
						sc = sc->cast_expression;
						continue;
					}
					break;
				}
				if (is_string_literal_node(sc)) {
					if (!cur->cond_true)
						return true;
					arm = cur->cond_true;
				}
			}
		}
		if (arm)
			return eval_const_expr(arm, &c, NULL, eval_mode, depth + 1, ctx) ||
			       (!(ctx && ctx->limit_exceeded) &&
				is_const_p_literal(arm, eval_mode, depth + 1, ctx));
	}
	if (ctx && ctx->limit_exceeded)
		return false;
	return eval_const_float_expr(a0, false, eval_mode, depth + 1, ctx, NULL);
}

static bool match_bool_fvalue_compare(struct expression *expr,
				      enum ts_const_eval_mode eval_mode,
				      long double *fv_out, int depth,
				      struct ts_const_eval_ctx *ctx)
{
	struct expression *lhs, *rhs;
	long double fv;
	unsigned char fflags = CEF_NONE;

	if (!expr || expr->type != EXPR_COMPARE || expr->op != SPECIAL_NOTEQUAL)
		return false;
	if (!expr->ctype || !ts_is_bool_type(expr->ctype))
		return false;
	lhs = expr->left;
	if (lhs && lhs->type == EXPR_IMPLIED_CAST && lhs->ctype &&
	    is_float_type(lhs->ctype) && lhs->cast_expression &&
	    lhs->cast_expression->ctype &&
	    cbase_type(lhs->cast_expression->ctype) == cbase_type(lhs->ctype))
		lhs = lhs->cast_expression;
	if (!unwrap_fvalue_operand(lhs, &fv, &fflags, depth + 1, ctx))
		return false;
	if (eval_mode == TS_EVAL_STRICT_ICE && !(fflags & CEF_FLOAT))
		return false;
	if (eval_mode_is_bcp(eval_mode) && !(fflags & CEF_ACE))
		return false;
	rhs = expr->right;
	if (rhs && rhs->type == EXPR_IMPLIED_CAST)
		rhs = rhs->cast_expression;
	if (!rhs)
		return false;
	if ((rhs->type == EXPR_VALUE && rhs->value == 0 && rhs->value_hi == 0) ||
	    (rhs->type == EXPR_FVALUE && rhs->fvalue == 0.0L)) {
		if (fv_out)
			*fv_out = fv;
		return true;
	}
	return false;
}

static bool eval_float_cast_to_int(long double fv, struct symbol *dst,
				   const struct ts_domain *dom,
				   struct ts_int *out, bool *is_bool)
{
	if (ts_is_bool_type(dst)) {
		*out = ts_int_from_u64(fv != 0.0L ? 1 : 0);
		if (is_bool)
			*is_bool = true;
		return true;
	}
	/* Reject NaN and +/-infinity without requiring libm */
	if (fv != fv || (fv - fv) != 0.0L)
		return false;

	bool neg = fv < 0.0L;
	long double mag = neg ? -fv : fv;
	long double two64 = 18446744073709551616.0L;

	if (dom->is_unsigned) {
		if (neg) {
			if (mag >= 1.0L)
				return false;
			*out = ts_int_from_u64(0);
			return true;
		}
		long double limit = 1.0L;
		for (unsigned int k = 0; k < dom->bits; k++)
			limit *= 2.0L;
		if (mag >= limit)
			return false;
		if (dom->bits <= 64) {
			*out = ts_int_from_u64((uint64_t)mag);
			return true;
		}
		uint64_t hi = (uint64_t)(mag / two64);
		long double rem = mag - (long double)hi * two64;
		uint64_t lo = rem >= 0.0L ? (uint64_t)rem : 0;
		*out = ts_int_from_u128(lo, hi, false, dom->bits);
		return true;
	}

	long double half = 1.0L;
	for (unsigned int k = 0; k + 1 < dom->bits; k++)
		half *= 2.0L;
	if (!neg) {
		if (mag >= half)
			return false;
	} else if (mag >= half) {
		if (mag - half >= 1.0L)
			return false;
		*out = dom->lo;
		return true;
	}

	struct ts_int u;
	if (dom->bits <= 64) {
		u = ts_int_from_u64((uint64_t)mag);
	} else {
		uint64_t hi = (uint64_t)(mag / two64);
		long double rem = mag - (long double)hi * two64;
		uint64_t lo = rem >= 0.0L ? (uint64_t)rem : 0;
		u = ts_int_from_u128(lo, hi, false, 128);
	}
	*out = neg ? ts_int_neg(u) : u;
	return true;
}

static bool is_valid_ice_syntax(struct expression *expr, int depth,
				struct ts_const_eval_ctx *ctx)
{
	struct ts_domain dom;

	if (!expr || !const_eval_step(ctx, depth))
		return false;

	switch (expr->type) {
	case EXPR_VALUE: {
		struct symbol *t = expr->ctype;
		if (!t || !ts_domain_for_type(t, &dom))
			return false;
		if (!(expr->flags & CEF_ICE))
			return false;
		struct symbol *b = cbase_type(t);
		if (b && (b->type == SYM_PTR || b == &nullptr_ctype))
			return false;
		return true;
	}

	case EXPR_PREOP:
		if (expr->op == '(')
			return is_valid_ice_syntax(expr->unop, depth + 1, ctx);
		if (expr->op == '*' && expr->ts_is_lval_deref &&
		    expr->unop && expr->unop->type == EXPR_SYMBOL) {
			struct symbol *sym = expr->unop->symbol;
			if (!sym)
				return false;
			if (sym->enum_member && sym->initializer)
				return is_valid_ice_sym_init(sym, depth, ctx);
			if ((sym->ctype.modifiers & MOD_CONSTEXPR) && sym->initializer)
				return is_valid_ice_sym_init(sym, depth, ctx);
			return false;
		}
		if (!expr->ctype || !ts_domain_for_type(expr->ctype, &dom))
			return false;
		switch (expr->op) {
		case '+':
		case '-':
		case '~':
		case '!':
			return is_valid_ice_syntax(expr->unop, depth + 1, ctx);
		default:
			return false;
		}

	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST: {
		struct symbol *dst = expr->ctype;
		unsigned char fflags = CEF_NONE;
		if (!dst || !ts_domain_for_type(dst, &dom))
			return false;
		struct symbol *b = cbase_type(dst);
		if (b && (b->type == SYM_PTR || b == &nullptr_ctype))
			return false;
		if (unwrap_fvalue_operand(expr->cast_expression, NULL, &fflags,
					  depth + 1, ctx) &&
		    (fflags & CEF_FLOAT))
			return true;
		return is_valid_ice_syntax(expr->cast_expression, depth + 1, ctx);
	}

	case EXPR_BINOP:
		if (!expr->ctype || !ts_domain_for_type(expr->ctype, &dom))
			return false;
		switch (expr->op) {
		case '+':
		case '-':
		case '*':
		case '/':
		case '%':
		case '&':
		case '|':
		case '^':
		case SPECIAL_LEFTSHIFT:
		case SPECIAL_RIGHTSHIFT:
			return is_valid_ice_syntax(expr->left, depth + 1, ctx) &&
			       is_valid_ice_syntax(expr->right, depth + 1, ctx);
		default:
			return false;
		}

	case EXPR_COMPARE:
		if (expr->left && expr->right &&
		    expr->left->type == EXPR_TYPE && expr->right->type == EXPR_TYPE &&
		    expr->left->symbol && expr->right->symbol)
			return true;
		if (match_bool_fvalue_compare(expr, TS_EVAL_STRICT_ICE, NULL,
					      depth, ctx))
			return true;
		/* fallthrough */
	case EXPR_LOGICAL:
		return is_valid_ice_syntax(expr->left, depth + 1, ctx) &&
		       is_valid_ice_syntax(expr->right, depth + 1, ctx);

	case EXPR_CONDITIONAL:
	case EXPR_SELECT:
		if (!is_valid_ice_syntax(expr->conditional, depth + 1, ctx))
			return false;
		if (expr->cond_true && !is_valid_ice_syntax(expr->cond_true, depth + 1, ctx))
			return false;
		return is_valid_ice_syntax(expr->cond_false, depth + 1, ctx);

	case EXPR_CALL: {
		struct symbol *fn;
		const char *nm;
		int nargs;

		if (!expr->fn || !expr->args)
			return false;
		fn = expr->fn->ctype;
		if (!fn || fn->type != SYM_NODE || !fn->builtin || !fn->ident)
			return false;
		nm = fn->ident->name;
		nargs = expression_list_size(expr->args);
		if ((!strcmp(nm, "__builtin_expect") && nargs == 2) ||
		    (!strcmp(nm, "__builtin_expect_with_probability") && nargs == 3))
			return is_valid_ice_syntax(first_expression(expr->args),
						   depth + 1, ctx);
		if (nargs != 1)
			return false;
		if (!strcmp(nm, "__builtin_constant_p"))
			return first_expression(expr->args) != NULL;
		if (!strcmp(nm, "__builtin_bswap16") ||
		    !strcmp(nm, "__builtin_bswap32") ||
		    !strcmp(nm, "__builtin_bswap64"))
			return is_valid_ice_syntax(first_expression(expr->args),
						   depth + 1, ctx);
		return false;
	}

	default:
		return false;
	}
}

static bool eval_const_truth(struct expression *expr, bool *truth_out,
			     enum ts_const_eval_mode eval_mode, int depth,
			     struct ts_const_eval_ctx *ctx)
{
	struct ts_int v;

	if (eval_const_expr(expr, &v, NULL, eval_mode, depth + 1, ctx)) {
		*truth_out = !ts_int_is_zero(v);
		return true;
	}
	if (eval_mode != TS_EVAL_STRICT_ICE && !(ctx && ctx->limit_exceeded)) {
		long double fv;
		if (eval_const_float_expr(expr, false, eval_mode, depth + 1,
					  ctx, &fv)) {
			*truth_out = (fv != 0.0L);
			return true;
		}
	}
	return false;
}

static bool eval_const_expr(struct expression *expr, struct ts_int *out, bool *is_bool,
			    enum ts_const_eval_mode eval_mode, int depth,
			    struct ts_const_eval_ctx *ctx)
{
	struct ts_domain dom;

	if (!expr || !const_eval_step(ctx, depth))
		return false;

	if (is_bool)
		*is_bool = expr->ctype && ts_is_bool_type(expr->ctype);
	bool *sub_bool = expr->ctype ? NULL : is_bool;

	switch (expr->type) {
	case EXPR_VALUE: {
		struct symbol *t = expr->ctype;
		if (!t || !ts_domain_for_type(t, &dom))
			return false;
		struct symbol *b = cbase_type(t);
		if (eval_mode == TS_EVAL_STRICT_ICE &&
		    (!(expr->flags & CEF_ICE) ||
		     (b && (b->type == SYM_PTR || b == &nullptr_ctype))))
			return false;
		if (eval_mode_is_bcp(eval_mode) && expr->ts_has_prov) {
			struct ts_int dummy;
			struct expression *ob = expr_ts_orig_base(expr);
			struct expression *oi = expr_ts_orig_index(expr);
			if (ob && !eval_const_expr(ob, &dummy, NULL, eval_mode, depth + 1, ctx))
				return false;
			if (oi && !eval_const_expr(oi, &dummy, NULL, eval_mode, depth + 1, ctx))
				return false;
		}
		if (ts_is_bool_type(t)) {
			*out = ts_int_from_u64((expr->value || expr->value_hi) ? 1 : 0);
			if (is_bool)
				*is_bool = true;
			return true;
		}
		uint64_t hi = (dom.bits > 64 && !dom.is_unsigned &&
			       expr->value_neg && !expr->value_hi)
				      ? ~0ULL
				      : expr->value_hi;
		*out = ts_int_from_u128(expr->value, hi, !dom.is_unsigned, dom.bits);
		return true;
	}

	case EXPR_PREOP: {
		if (expr->op == '(')
			return eval_const_expr(expr->unop, out, sub_bool, eval_mode,
					       depth + 1, ctx);
		if (expr->op == '*' && expr->ts_is_lval_deref &&
		    expr->unop && expr->unop->type == EXPR_SYMBOL) {
			/* Variable reference: only allowed if C23 constexpr (or enum member) */
			struct symbol *sym = expr->unop->symbol;
			if (!sym)
				return false;
			if (sym->enum_member && sym->initializer)
				return eval_const_sym_init(sym, out, sub_bool, eval_mode,
							   depth, ctx);
			if ((sym->ctype.modifiers & MOD_CONSTEXPR) && sym->initializer)
				return eval_const_sym_init(sym, out, sub_bool, eval_mode,
							   depth, ctx);
			if (eval_mode == TS_EVAL_RUNTIME_CONST &&
			    (sym->ctype.modifiers & MOD_CONST) &&
			    !(sym->ctype.modifiers & (MOD_VOLATILE | MOD_WEAK)) &&
			    sym->initializer) {
				struct ts_int iv;
				if (!eval_const_sym_init(sym, &iv, sub_bool,
							 TS_EVAL_RUNTIME_CONST,
							 depth, ctx))
					return false;
				if (expr->ctype && ts_is_bool_type(expr->ctype))
					iv = ts_int_from_u64(ts_int_is_zero(iv) ? 0 : 1);
				else if (expr->ctype && ts_domain_for_type(expr->ctype, &dom))
					iv = ts_int_trunc(iv, dom.bits, dom.is_unsigned);
				*out = iv;
				return true;
			}
			return false;
		}
		if (expr->op == '*') {
			if (!expr->ts_is_lval_deref && eval_mode_is_bcp(eval_mode))
				return eval_const_string_deref(expr, eval_mode,
							       depth, ctx, out);
			return false;
		}
		struct ts_int sub;
		if (!eval_const_expr(expr->unop, &sub, NULL, eval_mode,
				     depth + 1, ctx))
			return false;
		if (!expr->ctype || !ts_domain_for_type(expr->ctype, &dom))
			return false;
		switch (expr->op) {
		case '+':
			*out = ts_int_trunc(sub, dom.bits, dom.is_unsigned);
			return true;
		case '-': {
			struct ts_int v = ts_int_neg(sub);
			if (!dom.is_unsigned &&
			    (ts_int_cmp(v, dom.lo) < 0 || ts_int_cmp(v, dom.hi) > 0))
				return false;
			*out = ts_int_trunc(v, dom.bits, dom.is_unsigned);
			return true;
		}
		case '~':
			*out = ts_int_trunc(ts_int_not(sub), dom.bits, dom.is_unsigned);
			return true;
		case '!':
			*out = ts_int_from_u64(ts_int_is_zero(sub) ? 1 : 0);
			return true;
		default:
			return false;
		}
	}

	case EXPR_CAST:
	case EXPR_FORCE_CAST:
	case EXPR_IMPLIED_CAST: {
		struct symbol *dst = expr->ctype;
		long double fv;
		unsigned char fflags = CEF_NONE;
		struct ts_int sub;
		if (!dst || !ts_domain_for_type(dst, &dom))
			return false;
		struct symbol *b = cbase_type(dst);
		if (eval_mode == TS_EVAL_STRICT_ICE && b &&
		    (b->type == SYM_PTR || b == &nullptr_ctype))
			return false;
		if (!(b && (b->type == SYM_PTR || b == &nullptr_ctype))) {
			if (unwrap_fvalue_operand(expr->cast_expression, &fv,
						  &fflags, depth + 1, ctx) &&
			    (eval_mode == TS_EVAL_RUNTIME_CONST ||
			     (eval_mode_is_bcp(eval_mode) && (fflags & CEF_ACE)) ||
			     (fflags & CEF_FLOAT)))
				return eval_float_cast_to_int(fv, dst, &dom,
							      out, is_bool);
			if (eval_mode != TS_EVAL_STRICT_ICE &&
			    !(ctx && ctx->limit_exceeded) &&
			    expr->cast_expression && expr->cast_expression->ctype &&
			    is_float_type(expr->cast_expression->ctype) &&
			    eval_const_float_expr(expr->cast_expression, false,
						  eval_mode, depth + 1, ctx, &fv))
				return eval_float_cast_to_int(fv, dst, &dom,
							      out, is_bool);
		}
		if (!eval_const_expr(expr->cast_expression, &sub, NULL, eval_mode,
				     depth + 1, ctx))
			return false;
		if (ts_is_bool_type(dst)) {
			*out = ts_int_from_u64(ts_int_is_zero(sub) ? 0 : 1);
			if (is_bool)
				*is_bool = true;
			return true;
		}
		*out = ts_int_trunc(sub, dom.bits, dom.is_unsigned);
		return true;
	}

	case EXPR_BINOP: {
		struct ts_int l, r, v;
		if (!expr->ctype || !ts_domain_for_type(expr->ctype, &dom))
			return false;
		if (!eval_const_expr(expr->left, &l, NULL, eval_mode,
				     depth + 1, ctx) ||
		    !eval_const_expr(expr->right, &r, NULL, eval_mode,
				     depth + 1, ctx))
			return false;
		switch (expr->op) {
		case '+':
			v = ts_int_add(l, r);
			if (!dom.is_unsigned &&
			    (ts_int_cmp(v, dom.lo) < 0 || ts_int_cmp(v, dom.hi) > 0))
				return false;
			*out = ts_int_trunc(v, dom.bits, dom.is_unsigned);
			return true;
		case '-':
			v = ts_int_sub(l, r);
			if (!dom.is_unsigned &&
			    (ts_int_cmp(v, dom.lo) < 0 || ts_int_cmp(v, dom.hi) > 0))
				return false;
			*out = ts_int_trunc(v, dom.bits, dom.is_unsigned);
			return true;
		case '*':
			v = ts_int_mul(l, r);
			if (!dom.is_unsigned) {
				if (ts_int_cmp(v, dom.lo) < 0 || ts_int_cmp(v, dom.hi) > 0)
					return false;
				if (!ts_int_is_zero(l)) {
					struct ts_int q, rem;
					if (!ts_int_divmod(v, l, &q, &rem) ||
					    !ts_int_is_zero(rem) || !ts_int_eq(q, r))
						return false;
				}
			}
			*out = ts_int_trunc(v, dom.bits, dom.is_unsigned);
			return true;
		case '/': {
			struct ts_int q;
			if (!ts_int_divmod(l, r, &q, NULL))
				return false;
			if (!dom.is_unsigned &&
			    (ts_int_cmp(q, dom.lo) < 0 || ts_int_cmp(q, dom.hi) > 0))
				return false;
			*out = ts_int_trunc(q, dom.bits, dom.is_unsigned);
			return true;
		}
		case '%': {
			struct ts_int q, rem;
			if (!ts_int_divmod(l, r, &q, &rem))
				return false;
			if (!dom.is_unsigned &&
			    (ts_int_cmp(q, dom.lo) < 0 || ts_int_cmp(q, dom.hi) > 0))
				return false;
			*out = ts_int_trunc(rem, dom.bits, dom.is_unsigned);
			return true;
		}
		case '&':
			*out = ts_int_trunc(ts_int_and(l, r), dom.bits, dom.is_unsigned);
			return true;
		case '|':
			*out = ts_int_trunc(ts_int_or(l, r), dom.bits, dom.is_unsigned);
			return true;
		case '^':
			*out = ts_int_trunc(ts_int_xor(l, r), dom.bits, dom.is_unsigned);
			return true;
		case SPECIAL_LEFTSHIFT: {
			unsigned int shift;
			if (ts_int_is_neg(r) || ts_int_cmp(r, ts_int_from_u64(dom.bits)) >= 0)
				return false;
			shift = (unsigned int)r.w[0];
			if (!dom.is_unsigned) {
				if (ts_int_is_neg(l))
					return false;
				/*
				 * Match Clang's C constant evaluator: allow shifting a 1 into
				 * the sign bit (e.g. 1 << 31 -> INT_MIN) while rejecting bits
				 * shifted out past the width (e.g. 2 << 31).
				 */
				if (shift > 0 &&
				    !ts_int_is_zero(ts_int_shr_u(l, dom.bits - shift)))
					return false;
			}
			v = ts_int_shl(l, shift);
			*out = ts_int_trunc(v, dom.bits, dom.is_unsigned);
			return true;
		}
		case SPECIAL_RIGHTSHIFT:
			if (ts_int_is_neg(r) || ts_int_cmp(r, ts_int_from_u64(dom.bits)) >= 0)
				return false;
			if (dom.is_unsigned)
				v = ts_int_shr_u(ts_int_trunc(l, dom.bits, true), (unsigned int)r.w[0]);
			else
				v = ts_int_shr_s(ts_int_trunc(l, dom.bits, false), (unsigned int)r.w[0]);
			*out = ts_int_trunc(v, dom.bits, dom.is_unsigned);
			return true;
		default:
			return false;
		}
	}

	case EXPR_COMPARE: {
		if (expr->left && expr->right &&
		    expr->left->type == EXPR_TYPE && expr->right->type == EXPR_TYPE &&
		    expr->left->symbol && expr->right->symbol) {
			*out = ts_int_from_u64(compare_types(expr->op,
							     expr->left->symbol,
							     expr->right->symbol) ? 1 : 0);
			return true;
		}
		long double fv;
		if (match_bool_fvalue_compare(expr, eval_mode, &fv, depth, ctx)) {
			if (!ts_domain_for_type(expr->ctype, &dom))
				return false;
			return eval_float_cast_to_int(fv, expr->ctype,
						      &dom, out, is_bool);
		}
		if (is_float_compare_expr(expr)) {
			bool fres = false;

			if (eval_mode == TS_EVAL_STRICT_ICE ||
			    (ctx && ctx->limit_exceeded) ||
			    !eval_const_float_compare(expr, eval_mode, depth,
						      ctx, &fres))
				return false;
			*out = ts_int_from_u64(fres ? 1 : 0);
			if (is_bool && expr->ctype && ts_is_bool_type(expr->ctype))
				*is_bool = true;
			return true;
		}
		struct ts_int l, r;
		if (!eval_const_expr(expr->left, &l, NULL, eval_mode,
				     depth + 1, ctx) ||
		    !eval_const_expr(expr->right, &r, NULL, eval_mode,
				     depth + 1, ctx))
			return false;
		int cmp = ts_int_cmp(l, r);
		bool res = false;
		switch (expr->op) {
		case SPECIAL_EQUAL:    res = (cmp == 0); break;
		case SPECIAL_NOTEQUAL: res = (cmp != 0); break;
		case '<':
		case SPECIAL_UNSIGNED_LT:  res = (cmp < 0); break;
		case SPECIAL_LTE:
		case SPECIAL_UNSIGNED_LTE: res = (cmp <= 0); break;
		case '>':
		case SPECIAL_UNSIGNED_GT:  res = (cmp > 0); break;
		case SPECIAL_GTE:
		case SPECIAL_UNSIGNED_GTE: res = (cmp >= 0); break;
		default: return false;
		}
		*out = ts_int_from_u64(res ? 1 : 0);
		return true;
	}

	case EXPR_LOGICAL: {
		bool lv = false, rv = false;
		if (!eval_const_truth(expr->left, &lv, eval_mode, depth, ctx))
			return false;
		if (expr->op == SPECIAL_LOGICAL_AND) {
			if (!lv) {
				if (eval_mode == TS_EVAL_STRICT_ICE &&
				    !is_valid_ice_syntax(expr->right, depth + 1, ctx))
					return false;
				*out = ts_int_from_u64(0);
				return true;
			}
			if (!eval_const_truth(expr->right, &rv, eval_mode, depth, ctx))
				return false;
			*out = ts_int_from_u64(rv ? 1 : 0);
			return true;
		}
		if (expr->op == SPECIAL_LOGICAL_OR) {
			if (lv) {
				if (eval_mode == TS_EVAL_STRICT_ICE &&
				    !is_valid_ice_syntax(expr->right, depth + 1, ctx))
					return false;
				*out = ts_int_from_u64(1);
				return true;
			}
			if (!eval_const_truth(expr->right, &rv, eval_mode, depth, ctx))
				return false;
			*out = ts_int_from_u64(rv ? 1 : 0);
			return true;
		}
		return false;
	}

	case EXPR_CONDITIONAL:
	case EXPR_SELECT: {
		bool cv = false;
		struct ts_int c = { { 0 } };
		bool c_is_bool = false;
		if (expr->cond_true) {
			if (!eval_const_truth(expr->conditional, &cv, eval_mode,
					      depth, ctx))
				return false;
		} else {
			if (!eval_const_expr(expr->conditional, &c,
					     sub_bool ? &c_is_bool : NULL,
					     eval_mode, depth + 1, ctx))
				return false;
			cv = !ts_int_is_zero(c);
		}
		if (cv) {
			if (eval_mode == TS_EVAL_STRICT_ICE &&
			    !is_valid_ice_syntax(expr->cond_false, depth + 1, ctx))
				return false;
			if (!expr->cond_true) {
				*out = c;
				if (sub_bool)
					*sub_bool = c_is_bool;
				return true;
			}
			return eval_const_expr(expr->cond_true, out, sub_bool, eval_mode,
					       depth + 1, ctx);
		}
		if (eval_mode == TS_EVAL_STRICT_ICE && expr->cond_true &&
		    !is_valid_ice_syntax(expr->cond_true, depth + 1, ctx))
			return false;
		return eval_const_expr(expr->cond_false, out, sub_bool, eval_mode,
				       depth + 1, ctx);
	}

	case EXPR_COMMA:
		if (eval_mode == TS_EVAL_STRICT_ICE ||
		    eval_mode == TS_EVAL_BUILTIN_CONST_P_RT)
			return false;
		if (!is_const_comma_lhs(expr->left, eval_mode, depth, ctx))
			return false;
		return eval_const_expr(expr->right, out, sub_bool, eval_mode,
				       depth + 1, ctx);

	case EXPR_CALL: {
		if (!expr->fn || !expr->args)
			return false;
		struct symbol *fn = expr->fn->ctype;
		if (!fn || fn->type != SYM_NODE || !fn->builtin || !fn->ident)
			return false;
		const char *nm = fn->ident->name;
		int nargs = expression_list_size(expr->args);
		if ((!strcmp(nm, "__builtin_expect") && nargs == 2) ||
		    (!strcmp(nm, "__builtin_expect_with_probability") && nargs == 3)) {
			struct expression *arg0 = first_expression(expr->args);
			return eval_const_expr(arg0, out, sub_bool, eval_mode,
					       depth + 1, ctx);
		}
		if (nargs != 1)
			return false;
		struct expression *arg0 = first_expression(expr->args);
		struct ts_int av;
		if (!strcmp(nm, "__builtin_constant_p")) {
			enum ts_const_eval_mode inner_mode =
				(eval_mode == TS_EVAL_STRICT_ICE ||
				 eval_mode == TS_EVAL_BUILTIN_CONST_P_STRICT)
					? TS_EVAL_BUILTIN_CONST_P_STRICT
					: TS_EVAL_BUILTIN_CONST_P_RT;
			bool prev_limit = ctx ? ctx->limit_exceeded : false;

			if (ctx)
				ctx->limit_exceeded = false;
			if (eval_const_expr(arg0, &av, NULL, inner_mode,
					    depth + 1, ctx) ||
			    (!(ctx && ctx->limit_exceeded) &&
			     is_const_p_literal(arg0, inner_mode,
						depth + 1, ctx))) {
				if (ctx && prev_limit)
					ctx->limit_exceeded = true;
				*out = ts_int_from_u64(1);
				return true;
			}
			if (ctx && ctx->limit_exceeded)
				return false;
			if (ctx)
				ctx->limit_exceeded = prev_limit;
			if (eval_mode == TS_EVAL_STRICT_ICE ||
			    eval_mode == TS_EVAL_BUILTIN_CONST_P_STRICT) {
				*out = ts_int_from_u64(0);
				return true;
			}
			return false;
		}
		if (!eval_const_expr(arg0, &av, NULL, eval_mode, depth + 1, ctx))
			return false;
		if (!strcmp(nm, "__builtin_bswap16")) {
			uint64_t x = av.w[0] & 0xffffU;
			uint64_t r = ((x & 0x00ffU) << 8) | ((x & 0xff00U) >> 8);
			*out = ts_int_from_u64(r);
			return true;
		}
		if (!strcmp(nm, "__builtin_bswap32")) {
			uint64_t x = av.w[0] & 0xffffffffULL;
			uint64_t r = ((x & 0x000000ffULL) << 24) |
				     ((x & 0x0000ff00ULL) << 8) |
				     ((x & 0x00ff0000ULL) >> 8) |
				     ((x & 0xff000000ULL) >> 24);
			*out = ts_int_from_u64(r);
			return true;
		}
		if (!strcmp(nm, "__builtin_bswap64")) {
			uint64_t x = av.w[0];
			uint64_t r = ((x & 0x00000000000000ffULL) << 56) |
				     ((x & 0x000000000000ff00ULL) << 40) |
				     ((x & 0x0000000000ff0000ULL) << 24) |
				     ((x & 0x00000000ff000000ULL) << 8) |
				     ((x & 0x000000ff00000000ULL) >> 8) |
				     ((x & 0x0000ff0000000000ULL) >> 24) |
				     ((x & 0x00ff000000000000ULL) >> 40) |
				     ((x & 0xff00000000000000ULL) >> 56);
			*out = ts_int_from_u64(r);
			return true;
		}
		return false;
	}

	default:
		return false;
	}
}

bool ts_eval_ice(struct expression *expr, struct ts_int *out, bool *is_bool)
{
	struct ts_const_eval_ctx ctx = { 0 };

	return eval_const_expr(expr, out, is_bool, TS_EVAL_STRICT_ICE, 0, &ctx);
}

bool ts_eval_runtime_const(struct expression *expr, struct ts_int *out)
{
	struct ts_const_eval_ctx ctx = { 0 };

	return eval_const_expr(expr, out, NULL, TS_EVAL_RUNTIME_CONST, 0, &ctx);
}
