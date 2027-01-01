// SPDX-License-Identifier: MIT
//
// Dominator-scoped Value Range & Predicate Propagation.
//

#include <limits.h>
#include <stdbool.h>
#include <stdlib.h>

#include "allocate.h"
#include "bits.h"
#include "flowgraph.h"
#include "linearize.h"
#include "opcode.h"
#include "ptrlist.h"
#include "simplify.h"
#include "flow.h"
#include "utils.h"
#include "vrp.h"

typedef struct {
	unsigned long long lo;
	unsigned long long hi;
} vrp_u128;

struct int_range {
	vrp_u128 umin;
	vrp_u128 umax;
	vrp_u128 smin;
	vrp_u128 smax;
	unsigned char width;	/* 1..128 when known, 0 when TOP/unknown */
	bool empty;
};

struct vrp_slot {
	struct int_range def;
	struct int_range active;
};

DECLARE_ALLOCATOR(vrp_slot);
ALLOCATOR(vrp_slot, "vrp_slot");

struct vrp_undo {
	struct vrp_slot *slot;
	struct int_range prev;
};

struct vrp_dead_edge {
	struct basic_block *parent;
	struct basic_block *dead;
};

struct vrp_ctx {
	struct entrypoint *ep;
	struct pseudo_list *tracked;
	struct vrp_undo *trail;
	unsigned int trail_nr;
	unsigned int trail_cap;
	struct vrp_dead_edge *dead_edges;
	unsigned int dead_nr;
	unsigned int dead_cap;
	unsigned long visited_gen;
	int changed;
};

static inline vrp_u128 u128_u64(unsigned long long v)
{
	return (vrp_u128){ .lo = v, .hi = 0ULL };
}

static inline vrp_u128 u128_s64(long long v)
{
	return (vrp_u128){
		.lo = (unsigned long long)v,
		.hi = v < 0 ? ~0ULL : 0ULL,
	};
}

static inline bool u128_is_zero(vrp_u128 a)
{
	return !a.lo && !a.hi;
}

static inline bool u128_eq(vrp_u128 a, vrp_u128 b)
{
	return a.lo == b.lo && a.hi == b.hi;
}

static inline bool u128_is_neg(vrp_u128 a)
{
	return (long long)a.hi < 0;
}

static inline int u128_ucmp(vrp_u128 a, vrp_u128 b)
{
	return cmp_int_128(a.hi, (long long)a.lo, b.hi, (long long)b.lo, false);
}

static inline int u128_scmp(vrp_u128 a, vrp_u128 b)
{
	return cmp_int_128(a.hi, (long long)a.lo, b.hi, (long long)b.lo, true);
}

static inline vrp_u128 u128_and(vrp_u128 a, vrp_u128 b)
{
	return (vrp_u128){ .lo = a.lo & b.lo, .hi = a.hi & b.hi };
}

static inline vrp_u128 u128_or(vrp_u128 a, vrp_u128 b)
{
	return (vrp_u128){ .lo = a.lo | b.lo, .hi = a.hi | b.hi };
}

static inline vrp_u128 u128_xor(vrp_u128 a, vrp_u128 b)
{
	return (vrp_u128){ .lo = a.lo ^ b.lo, .hi = a.hi ^ b.hi };
}

static inline vrp_u128 u128_not(vrp_u128 a)
{
	return (vrp_u128){ .lo = ~a.lo, .hi = ~a.hi };
}

static inline vrp_u128 u128_add(vrp_u128 a, vrp_u128 b)
{
	unsigned long long lo = a.lo + b.lo;
	return (vrp_u128){
		.lo = lo,
		.hi = a.hi + b.hi + (lo < a.lo ? 1ULL : 0ULL),
	};
}

static inline vrp_u128 u128_sub(vrp_u128 a, vrp_u128 b)
{
	unsigned long long lo = a.lo - b.lo;
	return (vrp_u128){
		.lo = lo,
		.hi = a.hi - b.hi - (a.lo < b.lo ? 1ULL : 0ULL),
	};
}

static inline vrp_u128 u128_neg(vrp_u128 a)
{
	return u128_sub(u128_u64(0), a);
}

static inline vrp_u128 u128_shl(vrp_u128 a, unsigned int sh)
{
	if (!sh)
		return a;
	if (sh >= 128)
		return u128_u64(0);
	if (sh < 64)
		return (vrp_u128){
			.lo = a.lo << sh,
			.hi = (a.hi << sh) | (a.lo >> (64 - sh)),
		};
	return (vrp_u128){ .lo = 0ULL, .hi = a.lo << (sh - 64) };
}

static inline vrp_u128 u128_lsr(vrp_u128 a, unsigned int sh)
{
	if (!sh)
		return a;
	if (sh >= 128)
		return u128_u64(0);
	if (sh < 64)
		return (vrp_u128){
			.lo = (a.lo >> sh) | (a.hi << (64 - sh)),
			.hi = a.hi >> sh,
		};
	return (vrp_u128){ .lo = a.hi >> (sh - 64), .hi = 0ULL };
}

static inline vrp_u128 u128_asr(vrp_u128 a, unsigned int sh)
{
	if (!sh)
		return a;
	if (sh >= 128)
		return u128_is_neg(a) ? u128_s64(-1) : u128_u64(0);
	if (!u128_is_neg(a))
		return u128_lsr(a, sh);
	return u128_not(u128_lsr(u128_not(a), sh));
}

static inline vrp_u128 u128_bit_cover(vrp_u128 a)
{
	if (a.hi)
		return (vrp_u128){
			.lo = ~0ULL,
			.hi = bits_mask(64 - (unsigned int)__builtin_clzll(a.hi)),
		};
	if (a.lo)
		return (vrp_u128){
			.lo = bits_mask(64 - (unsigned int)__builtin_clzll(a.lo)),
			.hi = 0ULL,
		};
	return u128_u64(0);
}

static inline vrp_u128 u128_mask(unsigned int w)
{
	return (vrp_u128){
		.lo = bits_mask_lo(w),
		.hi = bits_mask_hi(w),
	};
}

static inline vrp_u128 u128_sbit(unsigned int w)
{
	return (vrp_u128){
		.lo = w <= 64 ? sign_bit(w) : 0ULL,
		.hi = sign_bit_hi(w),
	};
}

static inline vrp_u128 u128_zext(vrp_u128 a, unsigned int w)
{
	return u128_and(a, u128_mask(w));
}

static inline vrp_u128 u128_sext(vrp_u128 a, unsigned int w)
{
	if (!w || w > 128)
		return a;
	if (w <= 64) {
		unsigned long long lo =
			(unsigned long long)bits_extend((long long)a.lo, w, 1);
		return (vrp_u128){
			.lo = lo,
			.hi = (long long)lo < 0 ? ~0ULL : 0ULL,
		};
	}
	if (w < 128)
		return (vrp_u128){
			.lo = a.lo,
			.hi = (unsigned long long)bits_extend((long long)a.hi,
							      w - 64, 1),
		};
	return a;
}

static inline vrp_u128 width_smin(unsigned int w)
{
	if (w <= 64)
		return (vrp_u128){ .lo = ~sign_mask(w), .hi = ~0ULL };
	return (vrp_u128){ .lo = 0ULL, .hi = ~sign_mask_hi(w) };
}

static inline vrp_u128 width_smax(unsigned int w)
{
	if (w <= 64)
		return (vrp_u128){ .lo = sign_mask(w), .hi = 0ULL };
	return (vrp_u128){ .lo = ~0ULL, .hi = sign_mask_hi(w) };
}

static struct int_range range_unknown(void)
{
	return (struct int_range){ .width = 0 };
}

static struct int_range range_empty(unsigned int w)
{
	return (struct int_range){
		.umin = { 1ULL, 0ULL },
		.umax = { 0ULL, 0ULL },
		.smin = { 1ULL, 0ULL },
		.smax = { 0ULL, 0ULL },
		.width = w <= 128 ? w : 0,
		.empty = true,
	};
}

static struct int_range range_top(unsigned int w)
{
	if (!w || w > 128)
		return range_unknown();
	return (struct int_range){
		.umin = u128_u64(0),
		.umax = u128_mask(w),
		.smin = width_smin(w),
		.smax = width_smax(w),
		.width = w,
	};
}

static inline unsigned long long u64_mask(unsigned int w)
{
	return w == 64 ? ~0ULL : (1ULL << w) - 1;
}

static inline long long u64_sext(unsigned long long v, unsigned int w)
{
	unsigned long long sbit = 1ULL << (w - 1);

	return (long long)((v ^ sbit) - sbit);
}

static void range_normalize(struct int_range *r)
{
	vrp_u128 umax_ty, sbit, smin_ty, smax_ty, zero, one, neg1;

	if (!r->width || r->width > 128) {
		*r = range_unknown();
		return;
	}
	if (r->empty) {
		*r = range_empty(r->width);
		return;
	}
	if (r->width <= 64 && !r->umin.hi && !r->umax.hi &&
	    r->smin.hi == ((long long)r->smin.lo < 0 ? ~0ULL : 0ULL) &&
	    r->smax.hi == ((long long)r->smax.lo < 0 ? ~0ULL : 0ULL)) {
		unsigned int w = r->width;
		unsigned long long umin = r->umin.lo;
		unsigned long long umax = r->umax.lo;
		long long smin = (long long)r->smin.lo;
		long long smax = (long long)r->smax.lo;
		unsigned long long umax_w = u64_mask(w);
		unsigned long long sbit_w = 1ULL << (w - 1);
		long long smax_w = (long long)(sbit_w - 1);
		long long smin_w = -smax_w - 1;

		if (umin > umax || smin > smax) {
			*r = range_empty(w);
			return;
		}
		if (umax > umax_w)
			umax = umax_w;
		if (smin < smin_w)
			smin = smin_w;
		if (smax > smax_w)
			smax = smax_w;
		if (umin > umax || smin > smax) {
			*r = range_empty(w);
			return;
		}

		for (int iter = 0; iter < 2; iter++) {
			if (umax < sbit_w) {
				if ((long long)umin > smin)
					smin = (long long)umin;
				if ((long long)umax < smax)
					smax = (long long)umax;
			} else if (umin >= sbit_w) {
				long long su = u64_sext(umin, w);
				long long eu = u64_sext(umax, w);

				if (su > smin)
					smin = su;
				if (eu < smax)
					smax = eu;
			}
			if (umin) {
				if (!smin)
					smin = 1;
				if (!smax)
					smax = -1;
			}
			if (smin > smax) {
				*r = range_empty(w);
				return;
			}

			if (smin >= 0) {
				if ((unsigned long long)smin > umin)
					umin = (unsigned long long)smin;
				if ((unsigned long long)smax < umax)
					umax = (unsigned long long)smax;
			} else if (smax < 0) {
				unsigned long long us = (unsigned long long)smin & umax_w;
				unsigned long long ue = (unsigned long long)smax & umax_w;

				if (us > umin)
					umin = us;
				if (ue < umax)
					umax = ue;
			}
			if (smin > 0 || smax < 0) {
				if (!umin)
					umin = 1;
			}
			if (umin > umax) {
				*r = range_empty(w);
				return;
			}
		}
		r->umin.lo = umin;
		r->umin.hi = 0ULL;
		r->umax.lo = umax;
		r->umax.hi = 0ULL;
		r->smin.lo = (unsigned long long)smin;
		r->smin.hi = smin < 0 ? ~0ULL : 0ULL;
		r->smax.lo = (unsigned long long)smax;
		r->smax.hi = smax < 0 ? ~0ULL : 0ULL;
		return;
	}
	if (u128_ucmp(r->umin, r->umax) > 0 ||
	    u128_scmp(r->smin, r->smax) > 0) {
		*r = range_empty(r->width);
		return;
	}

	umax_ty = u128_mask(r->width);
	sbit = u128_sbit(r->width);
	smin_ty = width_smin(r->width);
	smax_ty = width_smax(r->width);
	zero = u128_u64(0);
	one = u128_u64(1);
	neg1 = u128_s64(-1);

	if (u128_ucmp(r->umax, umax_ty) > 0)
		r->umax = umax_ty;
	if (u128_scmp(r->smin, smin_ty) < 0)
		r->smin = smin_ty;
	if (u128_scmp(r->smax, smax_ty) > 0)
		r->smax = smax_ty;
	if (u128_ucmp(r->umin, r->umax) > 0 || u128_scmp(r->smin, r->smax) > 0) {
		*r = range_empty(r->width);
		return;
	}

	for (int iter = 0; iter < 2; iter++) {
		if (u128_ucmp(r->umax, sbit) < 0) {
			if (u128_scmp(r->umin, r->smin) > 0)
				r->smin = r->umin;
			if (u128_scmp(r->umax, r->smax) < 0)
				r->smax = r->umax;
		} else if (u128_ucmp(r->umin, sbit) >= 0) {
			vrp_u128 su = u128_sext(r->umin, r->width);
			vrp_u128 eu = u128_sext(r->umax, r->width);
			if (u128_scmp(su, r->smin) > 0)
				r->smin = su;
			if (u128_scmp(eu, r->smax) < 0)
				r->smax = eu;
		}
		if (!u128_is_zero(r->umin)) {
			if (u128_is_zero(r->smin))
				r->smin = one;
			if (u128_is_zero(r->smax))
				r->smax = neg1;
		}
		if (u128_scmp(r->smin, r->smax) > 0) {
			*r = range_empty(r->width);
			return;
		}

		if (!u128_is_neg(r->smin)) {
			if (u128_ucmp(r->smin, r->umin) > 0)
				r->umin = r->smin;
			if (u128_ucmp(r->smax, r->umax) < 0)
				r->umax = r->smax;
		} else if (u128_is_neg(r->smax)) {
			vrp_u128 us = u128_zext(r->smin, r->width);
			vrp_u128 ue = u128_zext(r->smax, r->width);
			if (u128_ucmp(us, r->umin) > 0)
				r->umin = us;
			if (u128_ucmp(ue, r->umax) < 0)
				r->umax = ue;
		}
		if (u128_scmp(r->smin, zero) > 0 || u128_is_neg(r->smax)) {
			if (u128_is_zero(r->umin))
				r->umin = one;
		}
		if (u128_ucmp(r->umin, r->umax) > 0) {
			*r = range_empty(r->width);
			return;
		}
	}
}

static struct int_range range_const_u128(vrp_u128 val, unsigned int w)
{
	vrp_u128 u, s;

	if (!w || w > 128)
		return range_unknown();
	u = u128_zext(val, w);
	s = u128_sext(u, w);
	return (struct int_range){
		.umin = u,
		.umax = u,
		.smin = s,
		.smax = s,
		.width = w,
	};
}

static struct int_range range_const(unsigned long long val, unsigned int w)
{
	return range_const_u128(u128_u64(val), w);
}

static struct int_range range_const_s64(long long val, unsigned int w)
{
	return range_const_u128(u128_s64(val), w);
}

static bool range_is_const(const struct int_range *r, vrp_u128 *val)
{
	if (!r->width || r->empty)
		return false;
	if (u128_eq(r->umin, r->umax)) {
		*val = r->umin;
		return true;
	}
	if (u128_eq(r->smin, r->smax)) {
		*val = u128_zext(r->smin, r->width);
		return true;
	}
	return false;
}

static bool range_equal(const struct int_range *a, const struct int_range *b)
{
	return a->width == b->width && a->empty == b->empty &&
	       u128_eq(a->umin, b->umin) && u128_eq(a->umax, b->umax) &&
	       u128_eq(a->smin, b->smin) && u128_eq(a->smax, b->smax);
}

static struct int_range range_intersect(struct int_range a, struct int_range b)
{
	if (!a.width)
		return b;
	if (!b.width)
		return a;
	if (a.width != b.width)
		return a;
	if (a.empty || b.empty)
		return range_empty(a.width);

	if (u128_ucmp(b.umin, a.umin) > 0)
		a.umin = b.umin;
	if (u128_ucmp(b.umax, a.umax) < 0)
		a.umax = b.umax;
	if (u128_scmp(b.smin, a.smin) > 0)
		a.smin = b.smin;
	if (u128_scmp(b.smax, a.smax) < 0)
		a.smax = b.smax;
	range_normalize(&a);
	return a;
}

static struct int_range range_union(struct int_range a, struct int_range b)
{
	if (!a.width || !b.width || a.width != b.width)
		return a.width ? range_top(a.width) : range_unknown();
	if (a.empty)
		return b;
	if (b.empty)
		return a;

	if (u128_ucmp(b.umin, a.umin) < 0)
		a.umin = b.umin;
	if (u128_ucmp(b.umax, a.umax) > 0)
		a.umax = b.umax;
	if (u128_scmp(b.smin, a.smin) < 0)
		a.smin = b.smin;
	if (u128_scmp(b.smax, a.smax) > 0)
		a.smax = b.smax;
	range_normalize(&a);
	return a;
}

static bool range_excludes_zero(const struct int_range *r)
{
	vrp_u128 zero = u128_u64(0);

	if (!r->width || r->empty)
		return false;
	return !u128_is_zero(r->umin) || u128_scmp(r->smin, zero) > 0 ||
	       u128_is_neg(r->smax);
}

static bool range_is_zero(const struct int_range *r)
{
	vrp_u128 v;
	return range_is_const(r, &v) && u128_is_zero(v);
}

static struct int_range range_cast(struct int_range src, unsigned int to,
				   bool is_signed)
{
	struct int_range r;

	if (!to || to > 128)
		return range_unknown();
	if (src.empty)
		return range_empty(to);
	if (!src.width || src.width > 128)
		return range_top(to);

	r = range_top(to);
	if (src.width < to) {
		if (!is_signed) {
			r.umin = src.umin;
			r.umax = src.umax;
		} else {
			r.smin = src.smin;
			r.smax = src.smax;
		}
	} else if (src.width == to) {
		r = src;
	} else {
		vrp_u128 c;
		if (range_is_const(&src, &c))
			return range_const_u128(c, to);
		if (u128_ucmp(src.umax, u128_mask(to)) <= 0) {
			r.umin = src.umin;
			r.umax = src.umax;
		} else if (u128_scmp(src.smin, width_smin(to)) >= 0 &&
			   u128_scmp(src.smax, width_smax(to)) <= 0) {
			r.smin = src.smin;
			r.smax = src.smax;
		}
	}
	range_normalize(&r);
	return r;
}

static struct vrp_slot *get_slot(struct vrp_ctx *ctx, pseudo_t p, bool create)
{
	struct vrp_slot *slot;

	if (!p || (p->type != PSEUDO_REG && p->type != PSEUDO_ARG))
		return NULL;
	slot = p->priv;
	if (slot || !create)
		return slot;

	slot = __alloc_vrp_slot(0);
	slot->def = range_unknown();
	slot->active = range_unknown();
	p->priv = slot;
	add_pseudo(&ctx->tracked, p);
	return slot;
}

static void push_trail(struct vrp_ctx *ctx, struct vrp_slot *slot,
		       struct int_range prev)
{
	if (ctx->trail_nr == ctx->trail_cap) {
		unsigned int ncap = ctx->trail_cap ? ctx->trail_cap * 2 : 32;
		struct vrp_undo *ntrail = xcalloc(ncap, sizeof(*ntrail));
		for (unsigned int i = 0; i < ctx->trail_nr; i++)
			ntrail[i] = ctx->trail[i];
		free(ctx->trail);
		ctx->trail = ntrail;
		ctx->trail_cap = ncap;
	}
	ctx->trail[ctx->trail_nr++] = (struct vrp_undo){
		.slot = slot,
		.prev = prev,
	};
}

static void pop_trail(struct vrp_ctx *ctx, unsigned int mark)
{
	while (ctx->trail_nr > mark) {
		struct vrp_undo u = ctx->trail[--ctx->trail_nr];
		u.slot->active = u.prev;
	}
}

static bool add_s128_fits(vrp_u128 a, vrp_u128 b, vrp_u128 smin_ty,
			  vrp_u128 smax_ty, vrp_u128 *out)
{
	if (!u128_is_neg(b) && u128_scmp(a, u128_sub(smax_ty, b)) > 0)
		return false;
	if (u128_is_neg(b) && u128_scmp(a, u128_sub(smin_ty, b)) < 0)
		return false;
	*out = u128_add(a, b);
	return true;
}

static bool sub_s128_fits(vrp_u128 a, vrp_u128 b, vrp_u128 smin_ty,
			  vrp_u128 smax_ty, vrp_u128 *out)
{
	if (!u128_is_neg(b) && u128_scmp(a, u128_add(smin_ty, b)) < 0)
		return false;
	if (u128_is_neg(b) && u128_scmp(a, u128_add(smax_ty, b)) > 0)
		return false;
	*out = u128_sub(a, b);
	return true;
}

static vrp_u128 mul64x64_128(unsigned long long a, unsigned long long b)
{
	unsigned long long al = a & 0xffffffffULL, ah = a >> 32;
	unsigned long long bl = b & 0xffffffffULL, bh = b >> 32;
	unsigned long long p0 = al * bl;
	unsigned long long p1 = al * bh + (p0 >> 32);
	unsigned long long p2 = ah * bl + (p1 & 0xffffffffULL);

	return (vrp_u128){
		.lo = (p0 & 0xffffffffULL) | (p2 << 32),
		.hi = ah * bh + (p1 >> 32) + (p2 >> 32),
	};
}

static bool mul_u128_fits(vrp_u128 a, vrp_u128 b, vrp_u128 lim, vrp_u128 *out)
{
	vrp_u128 p;

	if (a.hi && b.hi)
		return false;
	p = mul64x64_128(a.lo, b.lo);
	if (a.hi) {
		if (b.lo > (~0ULL - p.hi) / a.hi)
			return false;
		p.hi += a.hi * b.lo;
	} else if (b.hi) {
		if (a.lo > (~0ULL - p.hi) / b.hi)
			return false;
		p.hi += b.hi * a.lo;
	}
	if (u128_ucmp(p, lim) > 0)
		return false;
	*out = p;
	return true;
}

static bool mul_s128_fits(vrp_u128 a, vrp_u128 b, vrp_u128 smin_ty,
			  vrp_u128 smax_ty, vrp_u128 *out)
{
	vrp_u128 ua, ub, lim, prod;
	bool neg;

	if (u128_is_zero(a) || u128_is_zero(b)) {
		*out = u128_u64(0);
		return true;
	}
	neg = u128_is_neg(a) != u128_is_neg(b);
	ua = u128_is_neg(a) ? u128_neg(a) : a;
	ub = u128_is_neg(b) ? u128_neg(b) : b;
	lim = neg ? u128_neg(smin_ty) : smax_ty;
	if (!mul_u128_fits(ua, ub, lim, &prod))
		return false;
	*out = neg ? u128_neg(prod) : prod;
	return true;
}

static void u128_divmod(vrp_u128 num, vrp_u128 den,
			vrp_u128 *quot, vrp_u128 *rem)
{
	vrp_u128 q = u128_u64(0), r = u128_u64(0);

	if (!num.hi && !den.hi) {
		if (quot)
			*quot = u128_u64(num.lo / den.lo);
		if (rem)
			*rem = u128_u64(num.lo % den.lo);
		return;
	}
	for (int i = 127; i >= 0; i--) {
		r = u128_shl(r, 1);
		if ((i >= 64 ? (num.hi >> (i - 64)) : (num.lo >> i)) & 1ULL)
			r.lo |= 1ULL;
		if (u128_ucmp(r, den) >= 0) {
			r = u128_sub(r, den);
			if (i >= 64)
				q.hi |= 1ULL << (i - 64);
			else
				q.lo |= 1ULL << i;
		}
	}
	if (quot)
		*quot = q;
	if (rem)
		*rem = r;
}

static bool vrp_shift_count_ok(struct int_range b, unsigned int w,
			       bool count_unsigned)
{
	return b.width && !b.empty && !b.umax.hi && b.umax.lo < w &&
	       (count_unsigned || !u128_is_neg(b.smin));
}

static struct int_range eval_binop_range(int op, unsigned int w,
					 struct int_range a, struct int_range b,
					 bool shift_count_unsigned)
{
	struct int_range res = range_top(w);
	vrp_u128 umax_ty = u128_mask(w);
	vrp_u128 smin_ty = width_smin(w);
	vrp_u128 smax_ty = width_smax(w);
	vrp_u128 ca, cb;

	if (a.empty || b.empty)
		return range_empty(w);
	if (a.width != w)
		a = range_top(w);
	if (b.width != w && op != OP_SHL && op != OP_LSR && op != OP_ASR)
		b = range_top(w);

	switch (op) {
	case OP_ADD:
		if (range_is_const(&a, &ca) && range_is_const(&b, &cb))
			return range_const_u128(u128_and(u128_add(ca, cb),
							 umax_ty), w);
		if (u128_ucmp(a.umax, u128_sub(umax_ty, b.umax)) <= 0) {
			res.umin = u128_add(a.umin, b.umin);
			res.umax = u128_add(a.umax, b.umax);
		}
		{
			vrp_u128 slo, shi;
			if (add_s128_fits(a.smin, b.smin, smin_ty, smax_ty, &slo) &&
			    add_s128_fits(a.smax, b.smax, smin_ty, smax_ty, &shi)) {
				res.smin = slo;
				res.smax = shi;
			}
		}
		break;

	case OP_SUB:
		if (range_is_const(&a, &ca) && range_is_const(&b, &cb))
			return range_const_u128(u128_and(u128_sub(ca, cb),
							 umax_ty), w);
		if (u128_ucmp(a.umin, b.umax) >= 0 &&
		    u128_ucmp(u128_sub(a.umax, b.umin), umax_ty) <= 0) {
			res.umin = u128_sub(a.umin, b.umax);
			res.umax = u128_sub(a.umax, b.umin);
		}
		{
			vrp_u128 slo, shi;
			if (sub_s128_fits(a.smin, b.smax, smin_ty, smax_ty, &slo) &&
			    sub_s128_fits(a.smax, b.smin, smin_ty, smax_ty, &shi)) {
				res.smin = slo;
				res.smax = shi;
			}
		}
		break;

	case OP_MUL:
		if (u128_is_zero(a.umax) || u128_is_zero(b.umax))
			return range_const(0, w);
		if (mul_u128_fits(a.umax, b.umax, umax_ty, &res.umax))
			mul_u128_fits(a.umin, b.umin, umax_ty, &res.umin);
		{
			vrp_u128 p[4];
			if (mul_s128_fits(a.smin, b.smin, smin_ty, smax_ty, &p[0]) &&
			    mul_s128_fits(a.smin, b.smax, smin_ty, smax_ty, &p[1]) &&
			    mul_s128_fits(a.smax, b.smin, smin_ty, smax_ty, &p[2]) &&
			    mul_s128_fits(a.smax, b.smax, smin_ty, smax_ty, &p[3])) {
				vrp_u128 lo = p[0], hi = p[0];
				for (int i = 1; i < 4; i++) {
					if (u128_scmp(p[i], lo) < 0)
						lo = p[i];
					if (u128_scmp(p[i], hi) > 0)
						hi = p[i];
				}
				res.smin = lo;
				res.smax = hi;
			}
		}
		break;

	case OP_AND:
		if (range_is_const(&a, &ca) && range_is_const(&b, &cb))
			return range_const_u128(u128_and(ca, cb), w);
		res.umin = u128_u64(0);
		res.umax = u128_ucmp(a.umax, b.umax) < 0 ? a.umax : b.umax;
		break;

	case OP_OR:
		if (range_is_const(&a, &ca) && range_is_const(&b, &cb))
			return range_const_u128(u128_or(ca, cb), w);
		res.umin = u128_ucmp(a.umin, b.umin) > 0 ? a.umin : b.umin;
		res.umax = u128_and(u128_bit_cover(u128_or(a.umax, b.umax)),
				    umax_ty);
		break;

	case OP_XOR:
		if (range_is_const(&a, &ca) && range_is_const(&b, &cb))
			return range_const_u128(u128_xor(ca, cb), w);
		res.umin = u128_u64(0);
		res.umax = u128_and(u128_bit_cover(u128_or(a.umax, b.umax)),
				    umax_ty);
		break;

	case OP_MODU:
		if (!u128_is_zero(b.umax)) {
			vrp_u128 bm1 = u128_sub(b.umax, u128_u64(1));
			res.umin = u128_u64(0);
			res.umax = u128_ucmp(a.umax, bm1) < 0 ? a.umax : bm1;
		}
		break;

	case OP_DIVU:
		if (!u128_is_zero(b.umin)) {
			u128_divmod(a.umin, b.umax, &res.umin, NULL);
			u128_divmod(a.umax, b.umin, &res.umax, NULL);
		}
		break;

	case OP_LSR:
		if (vrp_shift_count_ok(b, w, shift_count_unsigned)) {
			res.umin = u128_lsr(a.umin, (unsigned int)b.umax.lo);
			res.umax = u128_lsr(a.umax, (unsigned int)b.umin.lo);
		}
		break;

	case OP_ASR:
		if (vrp_shift_count_ok(b, w, shift_count_unsigned)) {
			unsigned int sh_lo = (unsigned int)b.umin.lo;
			unsigned int sh_hi = (unsigned int)b.umax.lo;
			res.smin = u128_is_neg(a.smin) ? u128_asr(a.smin, sh_lo)
						       : u128_asr(a.smin, sh_hi);
			res.smax = u128_is_neg(a.smax) ? u128_asr(a.smax, sh_hi)
						       : u128_asr(a.smax, sh_lo);
		}
		break;

	case OP_SHL:
		if (vrp_shift_count_ok(b, w, shift_count_unsigned)) {
			unsigned int sh_lo = (unsigned int)b.umin.lo;
			unsigned int sh_hi = (unsigned int)b.umax.lo;
			if (range_is_const(&a, &ca) && range_is_const(&b, &cb))
				return range_const_u128(
					u128_and(u128_shl(ca, sh_lo), umax_ty),
					w);
			if (u128_ucmp(a.umax, u128_lsr(umax_ty, sh_hi)) <= 0) {
				res.umin = u128_shl(a.umin, sh_lo);
				res.umax = u128_shl(a.umax, sh_hi);
			}
		}
		break;
	}

	range_normalize(&res);
	return res;
}

static int eval_compare_range(int op, unsigned int w,
			      struct int_range a, struct int_range b)
{
	if (!w || w > 128 || a.empty || b.empty)
		return -1;
	if (a.width != w || b.width != w)
		return -1;

	switch (op) {
	case OP_SET_LT:
		if (u128_scmp(a.smax, b.smin) < 0)
			return 1;
		if (u128_scmp(a.smin, b.smax) >= 0)
			return 0;
		return -1;
	case OP_SET_LE:
		if (u128_scmp(a.smax, b.smin) <= 0)
			return 1;
		if (u128_scmp(a.smin, b.smax) > 0)
			return 0;
		return -1;
	case OP_SET_GT:
		if (u128_scmp(a.smin, b.smax) > 0)
			return 1;
		if (u128_scmp(a.smax, b.smin) <= 0)
			return 0;
		return -1;
	case OP_SET_GE:
		if (u128_scmp(a.smin, b.smax) >= 0)
			return 1;
		if (u128_scmp(a.smax, b.smin) < 0)
			return 0;
		return -1;
	case OP_SET_B:
		if (u128_ucmp(a.umax, b.umin) < 0)
			return 1;
		if (u128_ucmp(a.umin, b.umax) >= 0)
			return 0;
		return -1;
	case OP_SET_BE:
		if (u128_ucmp(a.umax, b.umin) <= 0)
			return 1;
		if (u128_ucmp(a.umin, b.umax) > 0)
			return 0;
		return -1;
	case OP_SET_A:
		if (u128_ucmp(a.umin, b.umax) > 0)
			return 1;
		if (u128_ucmp(a.umax, b.umin) <= 0)
			return 0;
		return -1;
	case OP_SET_AE:
		if (u128_ucmp(a.umin, b.umax) >= 0)
			return 1;
		if (u128_ucmp(a.umax, b.umin) < 0)
			return 0;
		return -1;
	case OP_SET_EQ:
		if (u128_ucmp(a.umax, b.umin) < 0 ||
		    u128_ucmp(b.umax, a.umin) < 0 ||
		    u128_scmp(a.smax, b.smin) < 0 ||
		    u128_scmp(b.smax, a.smin) < 0)
			return 0;
		if (u128_eq(a.umin, a.umax) && u128_eq(b.umin, b.umax) &&
		    u128_eq(a.umin, b.umin))
			return 1;
		return -1;
	case OP_SET_NE:
		if (u128_ucmp(a.umax, b.umin) < 0 ||
		    u128_ucmp(b.umax, a.umin) < 0 ||
		    u128_scmp(a.smax, b.smin) < 0 ||
		    u128_scmp(b.smax, a.smin) < 0)
			return 1;
		if (u128_eq(a.umin, a.umax) && u128_eq(b.umin, b.umax) &&
		    u128_eq(a.umin, b.umin))
			return 0;
		return -1;
	default:
		return -1;
	}
}

static bool insn_has_int_type(const struct instruction *insn)
{
	if (!insn->type)
		return true;
	return !is_float_type(insn->type) && !is_aggregate_type(insn->type);
}

static unsigned int cast_orig_width(const struct instruction *insn)
{
	if (!insn->orig_type || is_float_type(insn->orig_type) ||
	    is_aggregate_type(insn->orig_type))
		return 0;
	if (is_signed_type(insn->orig_type) &&
	    !is_subcontainer_bitint(insn->orig_type))
		return insn->orig_type->bit_size;
	return effective_int_width(insn->orig_type);
}

static unsigned int cond_native_width(const struct vrp_ctx *ctx, pseudo_t cond);

static struct int_range eval_insn_range(struct vrp_ctx *ctx,
					struct instruction *insn,
					bool use_active, int depth);

static struct int_range query_range(struct vrp_ctx *ctx, pseudo_t p,
				    unsigned int w, bool use_active, int depth)
{
	struct vrp_slot *slot;
	struct int_range r = range_unknown();

	if (!p)
		return range_unknown();
	if (p->type == PSEUDO_VAL)
		return range_const_s64(p->value, w);

	slot = get_slot(ctx, p, false);
	if (slot)
		r = use_active ? slot->active : slot->def;

	if (use_active && depth < 8 && p->type == PSEUDO_REG &&
	    p->def && p->def->bb && p->def->opcode != OP_PHI &&
	    p->def->opcode != OP_LOAD && p->def->opcode != OP_CALL &&
	    p->def->opcode != OP_ASM) {
		struct int_range reval = eval_insn_range(ctx, p->def, true,
							 depth + 1);
		if (reval.width) {
			if (!r.width || r.width == reval.width)
				r = range_intersect(r, reval);
		}
	}

	if (!w || w > 128)
		return r;
	if (!r.width || r.width != w)
		return range_top(w);
	return r;
}

static struct int_range eval_insn_range(struct vrp_ctx *ctx,
					struct instruction *insn,
					bool use_active, int depth)
{
	unsigned int w;

	if (!insn || !insn->bb)
		return range_unknown();
	if (!insn_has_int_type(insn))
		return range_unknown();

	if (insn->opcode >= OP_FPCMP && insn->opcode <= OP_BINCMP_END) {
		unsigned int rw = type_effective_width(insn->type, insn->size);
		struct int_range r;

		if (insn->opcode >= OP_BINCMP && insn->opcode <= OP_BINCMP_END) {
			unsigned int cw = insn_effective_width(insn);
			struct int_range a = query_range(ctx, insn->src1, cw,
							 use_active, depth);
			struct int_range b = query_range(ctx, insn->src2, cw,
							 use_active, depth);
			int cmp = eval_compare_range(insn->opcode, cw, a, b);
			if (cmp >= 0 && rw > 0 && rw <= 128)
				return range_const((unsigned long long)cmp, rw);
		}
		if (!rw || rw > 128)
			return range_unknown();
		if (rw == 1)
			return range_top(1);
		r = (struct int_range){
			.umin = u128_u64(0),
			.umax = u128_u64(1),
			.smin = u128_u64(0),
			.smax = u128_u64(1),
			.width = rw,
		};
		range_normalize(&r);
		return r;
	}

	w = insn_effective_width(insn);
	if (!w || w > 128)
		return range_unknown();

	switch (insn->opcode) {
	case OP_LOAD:
		return range_top(w);

	case OP_ZEXT:
	case OP_SEXT:
	case OP_TRUNC: {
		unsigned int ow = cast_orig_width(insn);
		struct int_range sr;

		if (!ow || ow > 128)
			return range_top(w);
		sr = query_range(ctx, insn->src, ow, use_active, depth);
		return range_cast(sr, w, insn->opcode == OP_SEXT);
	}

	case OP_NOT: {
		struct int_range sr = query_range(ctx, insn->src, w,
						  use_active, depth);
		vrp_u128 umax_ty = u128_mask(w);

		if (sr.empty)
			return range_empty(w);
		if (!sr.width || sr.width != w)
			return range_top(w);
		return (struct int_range){
			.umin = u128_sub(umax_ty, sr.umax),
			.umax = u128_sub(umax_ty, sr.umin),
			.smin = u128_sext(u128_sub(u128_s64(-1), sr.smax), w),
			.smax = u128_sext(u128_sub(u128_s64(-1), sr.smin), w),
			.width = w,
		};
	}

	case OP_NEG: {
		struct int_range zero = range_const(0, w);
		struct int_range sr = query_range(ctx, insn->src, w,
						  use_active, depth);
		return eval_binop_range(OP_SUB, w, zero, sr, false);
	}

	case OP_ADD:
	case OP_SUB:
	case OP_MUL:
	case OP_AND:
	case OP_OR:
	case OP_XOR:
	case OP_MODU:
	case OP_DIVU: {
		struct int_range a = query_range(ctx, insn->src1, w,
						 use_active, depth);
		struct int_range b = query_range(ctx, insn->src2, w,
						 use_active, depth);
		return eval_binop_range(insn->opcode, w, a, b, false);
	}

	case OP_LSR:
	case OP_ASR:
	case OP_SHL: {
		unsigned int cw = 0;
		struct int_range a, b;

		if (insn->tainted)
			return range_top(w);
		a = query_range(ctx, insn->src1, w, use_active, depth);
		if (insn->src2->type == PSEUDO_VAL)
			cw = bits_in_longlong;
		else if (insn->src2->type == PSEUDO_REG ||
			 insn->src2->type == PSEUDO_ARG)
			cw = cond_native_width(ctx, insn->src2);
		if (insn->src2->type != PSEUDO_VAL &&
		    insn->shift_count_width > cw && cw > 0)
			return range_top(w);
		b = query_range(ctx, insn->src2, cw, use_active, depth);
		return eval_binop_range(insn->opcode, w, a, b,
					insn->shift_count_width &&
					!insn->shift_count_signed);
	}

	case OP_SEL: {
		struct int_range t = query_range(ctx, insn->src2, w,
						 use_active, depth);
		struct int_range f = query_range(ctx, insn->src3, w,
						 use_active, depth);
		struct int_range c = query_range(ctx, insn->src1, 0,
						 use_active, depth);
		if (range_excludes_zero(&c))
			return t;
		if (range_is_zero(&c))
			return f;
		return range_union(t, f);
	}

	case OP_PHI: {
		struct int_range u = range_empty(w);
		pseudo_t p;

		if (use_active)
			return range_unknown();
		FOR_EACH_PTR(insn->phi_list, p) {
			struct instruction *phisrc;
			struct int_range pr;

			if (p == VOID || p->type != PSEUDO_PHI || !p->def ||
			    !p->def->bb)
				return range_top(w);
			phisrc = p->def;
			if (phisrc->bb->generation != ctx->visited_gen)
				return range_top(w);
			pr = query_range(ctx, phisrc->phi_src, w, false, depth);
			u = range_union(u, pr);
		} END_FOR_EACH_PTR(p);
		return u.empty ? range_top(w) : u;
	}

	default:
		return range_top(w);
	}
}

static void compute_rpo_ranges(struct vrp_ctx *ctx)
{
	struct basic_block *bb;

	ctx->visited_gen = ++bb_generation;
	FOR_EACH_PTR(ctx->ep->bbs, bb) {
		struct instruction *insn;

		FOR_EACH_PTR(bb->insns, insn) {
			struct vrp_slot *slot;
			struct int_range r;

			if (!insn->bb)
				continue;
			if (!(opcode_table[insn->opcode].flags & OPF_TARGET) ||
			    !insn->target || insn->target->type != PSEUDO_REG)
				continue;
			r = eval_insn_range(ctx, insn, false, 0);
			if (!r.width)
				continue;
			slot = get_slot(ctx, insn->target, true);
			slot->def = r;
			slot->active = r;
		} END_FOR_EACH_PTR(insn);
		bb->generation = ctx->visited_gen;
	} END_FOR_EACH_PTR(bb);
}

static struct int_range apply_cmp_constraint(int op, unsigned int w,
					     struct int_range rhs)
{
	struct int_range c = range_top(w);
	vrp_u128 umax_ty, smin_ty, smax_ty;
	vrp_u128 one = u128_u64(1);

	if (rhs.empty)
		return range_empty(w);
	if (!w || w > 128 || rhs.width != w)
		return c;

	umax_ty = u128_mask(w);
	smin_ty = width_smin(w);
	smax_ty = width_smax(w);

	switch (op) {
	case OP_SET_EQ:
		return rhs;
	case OP_SET_NE:
		if (u128_eq(rhs.umin, rhs.umax)) {
			if (u128_is_zero(rhs.umin))
				c.umin = one;
			else if (u128_eq(rhs.umin, umax_ty))
				c.umax = u128_sub(rhs.umin, one);
		}
		if (u128_eq(rhs.smin, rhs.smax)) {
			if (u128_eq(rhs.smin, smin_ty))
				c.smin = u128_add(smin_ty, one);
			else if (u128_eq(rhs.smax, smax_ty))
				c.smax = u128_sub(smax_ty, one);
		}
		range_normalize(&c);
		return c;
	case OP_SET_B:
		if (u128_is_zero(rhs.umax))
			return range_empty(w);
		c.umax = u128_sub(rhs.umax, one);
		range_normalize(&c);
		return c;
	case OP_SET_BE:
		c.umax = rhs.umax;
		range_normalize(&c);
		return c;
	case OP_SET_A:
		if (u128_eq(rhs.umin, umax_ty))
			return range_empty(w);
		c.umin = u128_add(rhs.umin, one);
		range_normalize(&c);
		return c;
	case OP_SET_AE:
		c.umin = rhs.umin;
		range_normalize(&c);
		return c;
	case OP_SET_LT:
		if (u128_eq(rhs.smax, smin_ty))
			return range_empty(w);
		c.smax = u128_sub(rhs.smax, one);
		range_normalize(&c);
		return c;
	case OP_SET_LE:
		c.smax = rhs.smax;
		range_normalize(&c);
		return c;
	case OP_SET_GT:
		if (u128_eq(rhs.smin, smax_ty))
			return range_empty(w);
		c.smin = u128_add(rhs.smin, one);
		range_normalize(&c);
		return c;
	case OP_SET_GE:
		c.smin = rhs.smin;
		range_normalize(&c);
		return c;
	default:
		return c;
	}
}

static bool narrow_pseudo(struct vrp_ctx *ctx, pseudo_t p,
			  struct int_range constraint, int depth)
{
	struct vrp_slot *slot;
	struct int_range old_r, new_r;
	struct instruction *def;
	unsigned int w;

	if (constraint.empty)
		return false;
	if (!constraint.width || !p ||
	    (p->type != PSEUDO_REG && p->type != PSEUDO_ARG))
		return true;
	if (depth > 8)
		return true;

	slot = get_slot(ctx, p, true);
	old_r = slot->active;
	if (!old_r.width)
		new_r = constraint;
	else if (old_r.width == constraint.width)
		new_r = range_intersect(old_r, constraint);
	else
		return true;

	if (range_equal(&old_r, &new_r))
		return true;

	push_trail(ctx, slot, old_r);
	slot->active = new_r;
	if (new_r.empty)
		return false;

	if (p->type != PSEUDO_REG || !p->def || !p->def->bb)
		return true;
	def = p->def;
	if (!insn_has_int_type(def))
		return true;
	w = insn_effective_width(def);
	if (w != new_r.width)
		return true;

	/* Backward refinement through monotone / non-wrapping affine ops */
	switch (def->opcode) {
	case OP_ZEXT: {
		unsigned int ow = cast_orig_width(def);
		if (ow && ow <= w && ow <= 128) {
			vrp_u128 omask = u128_mask(ow);
			struct int_range sub = range_top(ow);
			if (u128_ucmp(new_r.umax, omask) <= 0)
				sub.umax = new_r.umax;
			if (u128_ucmp(new_r.umin, omask) <= 0)
				sub.umin = new_r.umin;
			else
				sub = range_empty(ow);
			range_normalize(&sub);
			if (!narrow_pseudo(ctx, def->src, sub, depth + 1))
				return false;
		}
		break;
	}

	case OP_SEXT: {
		unsigned int ow = cast_orig_width(def);
		if (ow && ow <= w && ow <= 128) {
			vrp_u128 smin_o = width_smin(ow);
			vrp_u128 smax_o = width_smax(ow);
			struct int_range sub = range_top(ow);
			if (u128_scmp(new_r.smax, smin_o) < 0 ||
			    u128_scmp(new_r.smin, smax_o) > 0) {
				sub = range_empty(ow);
			} else {
				if (u128_scmp(new_r.smin, smin_o) > 0)
					sub.smin = new_r.smin;
				if (u128_scmp(new_r.smax, smax_o) < 0)
					sub.smax = new_r.smax;
				range_normalize(&sub);
			}
			if (!narrow_pseudo(ctx, def->src, sub, depth + 1))
				return false;
		}
		break;
	}

	case OP_TRUNC: {
		unsigned int ow = cast_orig_width(def);
		if (ow && ow > w && ow <= 128) {
			struct int_range rx = query_range(ctx, def->src, ow,
							  true, 0);
			if (rx.width == ow && !rx.empty) {
				if (u128_ucmp(rx.umax, u128_mask(w)) <= 0) {
					if (!narrow_pseudo(ctx, def->src,
							   range_cast(new_r, ow,
								      false),
							   depth + 1))
						return false;
				} else if (u128_scmp(rx.smin, width_smin(w)) >= 0 &&
					   u128_scmp(rx.smax, width_smax(w)) <= 0) {
					if (!narrow_pseudo(ctx, def->src,
							   range_cast(new_r, ow,
								      true),
							   depth + 1))
						return false;
				}
			}
		}
		break;
	}

	case OP_ADD:
		if (def->src2->type == PSEUDO_VAL) {
			vrp_u128 c = u128_zext(u128_s64(def->src2->value), w);
			vrp_u128 umax_ty = u128_mask(w);
			struct int_range rx = query_range(ctx, def->src1, w,
							  true, 0);
			if (rx.width == w && !rx.empty) {
				if (u128_ucmp(rx.umax, u128_sub(umax_ty, c)) <= 0) {
					struct int_range sub = range_top(w);
					if (u128_ucmp(new_r.umax, c) < 0) {
						sub = range_empty(w);
					} else {
						sub.umin = u128_ucmp(new_r.umin, c) > 0
							   ? u128_sub(new_r.umin, c)
							   : u128_u64(0);
						sub.umax = u128_sub(new_r.umax, c);
						range_normalize(&sub);
					}
					if (!narrow_pseudo(ctx, def->src1, sub,
							   depth + 1))
						return false;
				} else if (!u128_is_zero(c)) {
					/* Canonicalized OP_SUB(x, k) -> OP_ADD(x, -k) */
					vrp_u128 k = u128_zext(
						u128_sub(u128_u64(0), c), w);
					vrp_u128 max_y = u128_sub(umax_ty, k);
					if (u128_ucmp(rx.umin, k) >= 0) {
						struct int_range sub = range_top(w);
						if (u128_ucmp(new_r.umin, max_y) > 0) {
							sub = range_empty(w);
						} else {
							vrp_u128 hi =
								u128_ucmp(new_r.umax,
									  max_y) < 0
								? new_r.umax : max_y;
							sub.umin = u128_add(new_r.umin, k);
							sub.umax = u128_add(hi, k);
							range_normalize(&sub);
						}
						if (!narrow_pseudo(ctx, def->src1, sub,
								   depth + 1))
							return false;
					}
				}
			}
		}
		break;

	case OP_SUB:
		if (def->src2->type == PSEUDO_VAL) {
			vrp_u128 c = u128_zext(u128_s64(def->src2->value), w);
			vrp_u128 umax_ty = u128_mask(w);
			struct int_range rx = query_range(ctx, def->src1, w,
							  true, 0);
			if (rx.width == w && !rx.empty &&
			    u128_ucmp(rx.umin, c) >= 0) {
				vrp_u128 max_y = u128_sub(umax_ty, c);
				struct int_range sub = range_top(w);
				if (u128_ucmp(new_r.umin, max_y) > 0) {
					sub = range_empty(w);
				} else {
					vrp_u128 hi =
						u128_ucmp(new_r.umax, max_y) < 0
						? new_r.umax : max_y;
					sub.umin = u128_add(new_r.umin, c);
					sub.umax = u128_add(hi, c);
					range_normalize(&sub);
				}
				if (!narrow_pseudo(ctx, def->src1, sub,
						   depth + 1))
					return false;
			}
		}
		break;

	case OP_MUL:
		if (def->src2->type == PSEUDO_VAL) {
			vrp_u128 k = u128_zext(u128_s64(def->src2->value), w);
			vrp_u128 umax_ty = u128_mask(w);
			vrp_u128 max_safe;
			struct int_range rx = query_range(ctx, def->src1, w,
							  true, 0);
			if (!u128_is_zero(k) && rx.width == w && !rx.empty) {
				u128_divmod(umax_ty, k, &max_safe, NULL);
				if (u128_ucmp(rx.umax, max_safe) <= 0) {
					struct int_range sub = range_top(w);
					if (u128_is_zero(new_r.umin)) {
						sub.umin = u128_u64(0);
					} else {
						vrp_u128 qmin;
						vrp_u128 m1 = u128_sub(new_r.umin,
								       u128_u64(1));
						u128_divmod(m1, k, &qmin, NULL);
						sub.umin = u128_add(qmin,
								    u128_u64(1));
					}
					u128_divmod(new_r.umax, k, &sub.umax,
						    NULL);
					range_normalize(&sub);
					if (!narrow_pseudo(ctx, def->src1, sub,
							   depth + 1))
						return false;
				}
			}
		}
		break;
	}
	return true;
}

static unsigned int cond_native_width(const struct vrp_ctx *ctx, pseudo_t cond)
{
	struct instruction *def;

	if (!cond)
		return 0;
	if (cond->type == PSEUDO_ARG && cond->nr > 0 && ctx->ep &&
	    ctx->ep->name) {
		struct symbol *fntype = ctx->ep->name->ctype.base_type;

		if (fntype && fntype->type == SYM_FN) {
			struct symbol *arg = ptr_list_nth(fntype->arguments,
							  cond->nr - 1);
			if (arg && !is_float_type(arg) &&
			    !is_aggregate_type(arg)) {
				if (fntype->kr_args) {
					struct symbol *promoted =
						kr_promoted_param_type_abi(arg);
					if (promoted)
						arg = promoted;
				}
				return type_effective_width(arg, arg->bit_size);
			}
		}
		return 0;
	}
	if (cond->type != PSEUDO_REG || !cond->def || !cond->def->bb)
		return 0;
	def = cond->def;
	if (!insn_has_int_type(def))
		return 0;
	if (def->opcode == OP_LOAD)
		return insn_effective_width(def);
	if (def->opcode >= OP_FPCMP && def->opcode <= OP_BINCMP_END)
		return type_effective_width(def->type, def->size);
	return insn_effective_width(def);
}

static bool refine_cond(struct vrp_ctx *ctx, pseudo_t cond, bool want_true,
			int depth)
{
	struct instruction *def;
	unsigned int cw;

	if (!cond || depth > 8)
		return true;
	if (cond->type != PSEUDO_REG && cond->type != PSEUDO_ARG)
		return true;

	cw = cond_native_width(ctx, cond);
	if (cw && cw <= 128) {
		struct int_range r = range_top(cw);
		if (!want_true)
			r = range_const(0, cw);
		else if (cw == 1)
			r = range_const(1, 1);
		else {
			r.umin = u128_u64(1);
			range_normalize(&r);
		}
		if (!narrow_pseudo(ctx, cond, r, depth))
			return false;
	}

	if (cond->type != PSEUDO_REG || !cond->def || !cond->def->bb)
		return true;
	def = cond->def;

	switch (def->opcode) {
	case OP_OR:
		if (!want_true) {
			if (!refine_cond(ctx, def->src1, false, depth + 1) ||
			    !refine_cond(ctx, def->src2, false, depth + 1))
				return false;
		}
		break;

	case OP_AND:
		if (want_true) {
			if (!refine_cond(ctx, def->src1, true, depth + 1) ||
			    !refine_cond(ctx, def->src2, true, depth + 1))
				return false;
		}
		break;

	case OP_ZEXT:
	case OP_SEXT: {
		unsigned int ow = cast_orig_width(def);
		unsigned int w = insn_effective_width(def);
		if (ow && ow <= w && ow <= 128 && !want_true)
			return narrow_pseudo(ctx, def->src,
					     range_const(0, ow),
					     depth + 1);
		break;
	}

	case OP_BINCMP ... OP_BINCMP_END: {
		int op = want_true ? def->opcode : opcode_negate(def->opcode);
		int sw = opcode_swap(op);
		unsigned int w = insn_effective_width(def);
		struct int_range la, rb;

		if (!w || w > 128 || op == OP_BADOP)
			break;
		la = query_range(ctx, def->src1, w, true, 0);
		rb = query_range(ctx, def->src2, w, true, 0);
		if (!narrow_pseudo(ctx, def->src1,
				   apply_cmp_constraint(op, w, rb), depth + 1))
			return false;
		if (sw != OP_BADOP &&
		    !narrow_pseudo(ctx, def->src2,
				   apply_cmp_constraint(sw, w, la), depth + 1))
			return false;
		break;
	}
	}
	return true;
}

static bool refine_incoming_edge(struct vrp_ctx *ctx, struct basic_block *bb)
{
	struct basic_block *parent;
	struct instruction *br;

	if (bb == ctx->ep->entry->bb || bb_list_size(bb->parents) != 1)
		return true;
	parent = first_basic_block(bb->parents);
	if (!parent || parent != bb->idom)
		return true;
	br = last_instruction(parent->insns);
	if (!br)
		return true;

	if (br->opcode == OP_CBR && br->bb_true != br->bb_false)
		return refine_cond(ctx, br->cond, bb == br->bb_true, 0);

	if (br->opcode == OP_SWITCH && br->cond) {
		struct multijmp *jmp, *match = NULL;
		unsigned int w = insn_effective_width(br);

		if (!w || w > 128)
			return true;
		FOR_EACH_PTR(br->multijmp_list, jmp) {
			if (jmp->target != bb)
				continue;
			if (match || jmp->is_default)
				return true;
			match = jmp;
		} END_FOR_EACH_PTR(jmp);
		if (match && cmp_int_128(match->end_hi, match->end,
					 match->begin_hi, match->begin,
					 match->is_signed) >= 0) {
			struct int_range r = range_top(w);
			vrp_u128 lo = { (unsigned long long)match->begin, match->begin_hi };
			vrp_u128 hi = { (unsigned long long)match->end, match->end_hi };
			if (match->is_signed) {
				r.smin = u128_sext(lo, w);
				r.smax = u128_sext(hi, w);
			} else {
				r.umin = u128_zext(lo, w);
				r.umax = u128_zext(hi, w);
			}
			range_normalize(&r);
			return narrow_pseudo(ctx, br->cond, r, 0);
		}
	}
	return true;
}

static bool vrp_const_fits_pseudo(vrp_u128 val, unsigned int expected_w,
				  bool is_signed)
{
	if (expected_w <= 64)
		return true;
	if (!val.hi && (long long)val.lo >= 0)
		return true;
	return expected_w == 128 && is_signed &&
	       val.hi == ~0ULL && (long long)val.lo < 0;
}

static bool vrp_pseudo_is_signed(const struct vrp_ctx *ctx, pseudo_t p)
{
	if (!p)
		return false;
	if (p->type == PSEUDO_REG && p->def)
		return p->def->type && is_signed_type(p->def->type);
	if (p->type == PSEUDO_ARG && p->nr > 0 && ctx->ep && ctx->ep->name) {
		struct symbol *fntype = ctx->ep->name->ctype.base_type;

		if (fntype && fntype->type == SYM_FN) {
			struct symbol *arg = ptr_list_nth(fntype->arguments,
							  p->nr - 1);
			if (arg) {
				if (fntype->kr_args) {
					struct symbol *promoted =
						kr_promoted_param_type_abi(arg);
					if (promoted)
						arg = promoted;
				}
				return is_signed_type(arg);
			}
		}
	}
	return false;
}

static bool replace_const_operand(struct vrp_ctx *ctx, struct instruction *insn,
				  pseudo_t *pp, unsigned int expected_w,
				  bool is_signed)
{
	pseudo_t p = *pp;
	struct int_range r;
	vrp_u128 val;
	long long pval;
	pseudo_t newp;

	if (!expected_w || expected_w > 128 || !p ||
	    (p->type != PSEUDO_REG && p->type != PSEUDO_ARG))
		return false;

	r = query_range(ctx, p, 0, true, 0);
	if (r.width != expected_w || !range_is_const(&r, &val))
		return false;

	if (!vrp_const_fits_pseudo(val, expected_w, is_signed))
		return false;
	pval = expected_w <= 64
	       ? (long long)zero_extend(val.lo, expected_w)
	       : (long long)val.lo;
	newp = value_pseudo(pval);
	ctx->changed |= replace_pseudo(insn, pp, newp);
	return true;
}

static bool replace_shift_count(struct vrp_ctx *ctx, struct instruction *insn,
				unsigned int w)
{
	pseudo_t p = insn->src2;
	unsigned int sw = 0;
	unsigned int orig_w = 0;
	struct int_range r;
	vrp_u128 val;
	bool is_signed;
	long long pval;

	if (!w || w > 128 || !p ||
	    (p->type != PSEUDO_REG && p->type != PSEUDO_ARG))
		return false;

	if (p->type == PSEUDO_REG && p->def) {
		sw = cond_native_width(ctx, p);
		if (p->def->opcode == OP_TRUNC && p->def->src &&
		    insn->shift_count_width > sw &&
		    insn->shift_count_width <= 128 &&
		    cast_orig_width(p->def) >= insn->shift_count_width) {
			orig_w = cast_orig_width(p->def);
			p = p->def->src;
			sw = orig_w;
		}
	} else if (p->type == PSEUDO_ARG) {
		sw = cond_native_width(ctx, p);
	}
	if (!sw && insn->shift_count_width > 0 && insn->shift_count_width <= 128)
		sw = insn->shift_count_width;
	r = query_range(ctx, p, sw, true, 0);
	if (orig_w > insn->shift_count_width && insn->shift_count_width > 0)
		r = range_cast(r, insn->shift_count_width, false);
	if (!range_is_const(&r, &val))
		return false;

	is_signed = insn->shift_count_width > 0 ?
		    insn->shift_count_signed : vrp_pseudo_is_signed(ctx, p);
	{
		long long sval = 0;
		bool neg_meta = shift_count_is_negative(insn, val.lo, &sval);
		bool width_matches = !insn->shift_count_width ||
				     r.width == insn->shift_count_width;
		bool neg = neg_meta ||
			   (is_signed && width_matches && u128_is_neg(r.smin));

		if (!neg && !val.hi && val.lo < w) {
			clear_shift_count_meta(insn);
			ctx->changed |= replace_pseudo(insn, &insn->src2,
						       value_pseudo((long long)val.lo));
			return true;
		}

		if (neg_meta) {
			pval = sval;
		} else if (neg) {
			pval = (r.smin.hi == ~0ULL && (long long)r.smin.lo < 0)
			       ? (long long)r.smin.lo
			       : LLONG_MIN;
		} else {
			bool clamp_u32 = w <= bits_in_int && !val.hi &&
					 val.lo > (unsigned long long)INT_MAX &&
					 val.lo <= 0xffffffffULL;

			pval = (!val.hi && !clamp_u32 &&
				val.lo <= (unsigned long long)LLONG_MAX)
			       ? (long long)val.lo
			       : (w < 64 ? (long long)w : LLONG_MAX);
		}
	}
	clear_shift_count_meta(insn);
	insn->tainted = 1;
	ctx->changed |= replace_pseudo(insn, &insn->src2, value_pseudo(pval));
	return true;
}

static void warn_unsigned_zero_compare(const struct instruction *insn,
				       const struct int_range *a,
				       const struct int_range *b)
{
	pseudo_t pseudo = NULL;
	const struct int_range *val_r = NULL;
	struct instruction *def;

	if (!insn->bb)
		return;
	if ((insn->opcode == OP_SET_B || insn->opcode == OP_SET_AE) &&
	    range_is_zero(b)) {
		pseudo = insn->src1;
		val_r = a;
	} else if ((insn->opcode == OP_SET_A || insn->opcode == OP_SET_BE) &&
		   range_is_zero(a)) {
		pseudo = insn->src2;
		val_r = b;
	}
	if (!pseudo || pseudo->type != PSEUDO_REG || !pseudo->def)
		return;
	if (val_r && val_r->width && !val_r->empty && !u128_is_neg(val_r->smin))
		return;
	def = pseudo->def;
	if (def->opcode == OP_SEXT ||
	    (def->opcode == OP_ZEXT && def->orig_type && def->type &&
	     is_signed_type(def->orig_type) &&
	     effective_int_width(def->orig_type) ==
	     effective_int_width(def->type)) ||
	    (def->type && is_signed_type(def->type)))
		defer_warning(insn->bb, insn->pos,
			      "unsigned value that used to be signed checked against zero?",
			      def->pos, "signed value source");
}

static bool is_int_binop(int op)
{
	if (op < OP_BINARY || op > OP_BINARY_END)
		return false;
	return op < OP_FADD || op > OP_FDIV;
}

static void simplify_bb_with_vrp(struct vrp_ctx *ctx, struct basic_block *bb)
{
	struct instruction *insn;
	bool convert_jump = false;
	struct basic_block *jump_target = NULL;
	struct instruction *br_insn = NULL;

	FOR_EACH_PTR(bb->insns, insn) {
		unsigned int w;

		if (!insn->bb)
			continue;

		if (insn->opcode == OP_CBR) {
			struct int_range c = query_range(ctx, insn->cond, 0,
							 true, 0);
			if (range_is_zero(&c)) {
				br_insn = insn;
				jump_target = insn->bb_false;
				convert_jump = true;
				break;
			}
			if (range_excludes_zero(&c)) {
				br_insn = insn;
				jump_target = insn->bb_true;
				convert_jump = true;
				break;
			}
			continue;
		}

		if (insn->opcode >= OP_BINCMP && insn->opcode <= OP_BINCMP_END) {
			unsigned int cw = insn_effective_width(insn);
			struct int_range a = query_range(ctx, insn->src1, cw,
							 true, 0);
			struct int_range b = query_range(ctx, insn->src2, cw,
							 true, 0);
			int cmp = eval_compare_range(insn->opcode, cw, a, b);

			if (cmp >= 0) {
				warn_unsigned_zero_compare(insn, &a, &b);
				ctx->changed |= replace_with_pseudo(
					insn, value_pseudo((long long)cmp));
				continue;
			}
			/* Preserve used_to_be_signed checks on non-const cmp */
			bool cmp_signed = insn->itype &&
					  is_signed_type(insn->itype);

			if (insn->src1->type != PSEUDO_VAL)
				replace_const_operand(ctx, insn, &insn->src1,
						      cw, cmp_signed);
			if (insn->src2->type != PSEUDO_VAL)
				replace_const_operand(ctx, insn, &insn->src2,
						      cw, cmp_signed);
			continue;
		}

		if (insn->opcode == OP_SEL) {
			struct int_range c = query_range(ctx, insn->src1, 0,
							 true, 0);
			if (range_is_zero(&c)) {
				ctx->changed |= replace_with_pseudo(insn,
								    insn->src3);
				continue;
			}
			if (range_excludes_zero(&c)) {
				ctx->changed |= replace_with_pseudo(insn,
								    insn->src2);
				continue;
			}
		}

		if (!insn_has_int_type(insn))
			continue;
		w = insn_effective_width(insn);
		if (!w || w > 128)
			continue;

		if (insn->opcode == OP_SHL || insn->opcode == OP_LSR ||
		    insn->opcode == OP_ASR) {
			if (!insn->tainted) {
				bool op_signed = insn->type &&
						 is_signed_type(insn->type);
				replace_const_operand(ctx, insn, &insn->src1,
						      w, op_signed);
				replace_shift_count(ctx, insn, w);
			}
		} else if (is_int_binop(insn->opcode)) {
			bool op_signed = insn->type &&
					 is_signed_type(insn->type);
			replace_const_operand(ctx, insn, &insn->src1, w,
					      op_signed);
			replace_const_operand(ctx, insn, &insn->src2, w,
					      op_signed);
		} else if (insn->opcode == OP_ZEXT || insn->opcode == OP_SEXT ||
			   insn->opcode == OP_TRUNC) {
			unsigned int ow = cast_orig_width(insn);
			if (ow)
				replace_const_operand(ctx, insn, &insn->src, ow,
						      insn->orig_type &&
						      is_signed_type(insn->orig_type));
		} else if (insn->opcode == OP_NEG || insn->opcode == OP_NOT) {
			replace_const_operand(ctx, insn, &insn->src, w,
					      insn->type &&
					      is_signed_type(insn->type));
		}

		if (!insn->bb)
			continue;

		/* Forward-update range of pure insn target using active ranges */
		if ((opcode_table[insn->opcode].flags & OPF_TARGET) &&
		    insn->target && insn->target->type == PSEUDO_REG &&
		    insn->opcode != OP_LOAD && insn->opcode != OP_PHI &&
		    insn->opcode != OP_CALL && insn->opcode != OP_ASM) {
			struct int_range nr = eval_insn_range(ctx, insn, true,
							      0);
			if (nr.width)
				narrow_pseudo(ctx, insn->target, nr, 0);
		}
	} END_FOR_EACH_PTR(insn);

	if (convert_jump)
		ctx->changed |= convert_to_jump(br_insn, jump_target);
}

static bool refine_incoming_edge(struct vrp_ctx *ctx, struct basic_block *bb);

static void record_dead_edge(struct vrp_ctx *ctx, struct basic_block *parent,
			     struct basic_block *dead)
{
	if (!parent || !dead)
		return;
	if (ctx->dead_nr == ctx->dead_cap) {
		unsigned int cap = ctx->dead_cap ? ctx->dead_cap * 2 : 16;

		ctx->dead_edges = realloc(ctx->dead_edges,
					  cap * sizeof(*ctx->dead_edges));
		if (!ctx->dead_edges)
			return;
		ctx->dead_cap = cap;
	}
	ctx->dead_edges[ctx->dead_nr].parent = parent;
	ctx->dead_edges[ctx->dead_nr].dead = dead;
	ctx->dead_nr++;
}

static void prune_dead_edges(struct vrp_ctx *ctx)
{
	unsigned int i;

	for (i = 0; i < ctx->dead_nr; i++) {
		struct basic_block *parent = ctx->dead_edges[i].parent;
		struct basic_block *dead = ctx->dead_edges[i].dead;
		struct instruction *br = last_instruction(parent->insns);

		if (!br || !br->bb)
			continue;
		if (br->opcode == OP_CBR && br->bb_true != br->bb_false) {
			struct basic_block *other = NULL;

			if (dead == br->bb_true)
				other = br->bb_false;
			else if (dead == br->bb_false)
				other = br->bb_true;
			if (other)
				ctx->changed |= convert_to_jump(br, other);
		} else if (br->opcode == OP_SWITCH) {
			struct multijmp *jmp;
			bool removed = false;
			bool still_targeted = false;

			FOR_EACH_PTR(br->multijmp_list, jmp) {
				if (jmp->target == dead) {
					if (!jmp->is_default && !removed) {
						DELETE_CURRENT_PTR(jmp);
						removed = true;
					} else {
						still_targeted = true;
					}
				}
			} END_FOR_EACH_PTR(jmp);
			if (removed) {
				PACK_PTR_LIST(&br->multijmp_list);
				if (!still_targeted) {
					remove_bb_from_list(&dead->parents,
							    parent, 1);
					remove_bb_from_list(&parent->children,
							    dead, 1);
					remove_phisources(parent, dead);
				}
				if (ptr_list_size((struct ptr_list *)br->multijmp_list) == 1) {
					struct multijmp *only =
						first_ptr_list((struct ptr_list *)br->multijmp_list);

					if (only && only->is_default) {
						struct basic_block *target =
							only->target;

						free_ptr_list(&br->multijmp_list);
						kill_use(&br->cond);
						br->cond = NULL;
						br->opcode = OP_BR;
						br->size = 0;
						br->bb_true = target;
						br->bb_false = NULL;
					}
				}
				ctx->changed |= REPEAT_CSE | REPEAT_CFG_CLEANUP;
			}
		}
	}
}

static void vrp_dom_walk(struct vrp_ctx *ctx, struct basic_block *bb)
{
	unsigned int mark = ctx->trail_nr;
	struct basic_block *child;

	if (bb != ctx->ep->entry->bb && !bb->parents)
		return;

	if (!refine_incoming_edge(ctx, bb)) {
		record_dead_edge(ctx, first_basic_block(bb->parents), bb);
		pop_trail(ctx, mark);
		return;
	}
	simplify_bb_with_vrp(ctx, bb);

	FOR_EACH_PTR(bb->doms, child) {
		vrp_dom_walk(ctx, child);
	} END_FOR_EACH_PTR(child);

	pop_trail(ctx, mark);
}

int simplify_vrp(struct entrypoint *ep)
{
	struct vrp_ctx ctx = {
		.ep = ep,
	};
	pseudo_t p;

	if (!ep || !ep->entry || !ep->entry->bb)
		return 0;

	kill_unreachable_bbs(ep);
	domtree_build(ep);

	compute_rpo_ranges(&ctx);
	vrp_dom_walk(&ctx, ep->entry->bb);
	prune_dead_edges(&ctx);

	FOR_EACH_PTR(ctx.tracked, p) {
		struct vrp_slot *slot = p->priv;
		p->priv = NULL;
		if (slot)
			__free_vrp_slot(slot);
	} END_FOR_EACH_PTR(p);
	free_ptr_list(&ctx.tracked);
	free(ctx.trail);
	free(ctx.dead_edges);

	repeat_phase |= ctx.changed;
	return ctx.changed;
}
