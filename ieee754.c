/*
 * Portable IEEE 754 floating-point rounding and encoding helpers.
 * Only use the classification macros of <math.h> since sparse is not
 * linked against libm.
 */
#include <float.h>
#include <math.h>

#include "bits.h"
#include "ieee754.h"
#include "machine.h"
#include "symbol.h"
#include "target.h"

static struct symbol *unwrap_float_type(struct symbol *ctype)
{
	while (ctype && ctype->type == SYM_NODE)
		ctype = ctype->ctype.base_type;
	return ctype;
}

static bool is_extended80_base_type(struct symbol *ctype)
{
	ctype = unwrap_float_type(ctype);
	if (!ctype || (ctype != &ldouble_ctype && ctype != &float64x_ctype))
		return false;
	return ctype->bit_size == 96 || ctype->bit_size == 128;
}

/* Whether the floating-point type @ctype has the x87 extended format. */
bool is_x87_float_type(struct symbol *ctype)
{
	if (!is_extended80_base_type(ctype))
		return false;
	return arch_target->mach == MACH_I386 ||
	       arch_target->mach == MACH_X86_64;
}

/*
 * Whether the floating-point type @ctype has the 80-bit extended format used
 * on x87 and Motorola 68881/m68k.
 */
bool is_extended80_float_type(struct symbol *ctype)
{
	if (!is_extended80_base_type(ctype))
		return false;
	return arch_target->mach == MACH_I386 ||
	       arch_target->mach == MACH_X86_64 ||
	       arch_target->mach == MACH_M68K;
}

/*
 * Whether the floating-point type @ctype has the IEEE 754 binary128 format:
 * _Float128 and a 128-bit long double that has neither the 80-bit extended
 * format nor the IBM double-double format, which is the default format
 * of the 128-bit long double of PowerPC.
 */
bool is_binary128_float_type(struct symbol *ctype)
{
	ctype = unwrap_float_type(ctype);
	if (!ctype || ctype->bit_size != 128)
		return false;
	if (ctype == &float128_ctype)
		return true;
	if (ctype != &ldouble_ctype && ctype != &float64x_ctype)
		return false;
	return !is_extended80_float_type(ctype) &&
	       arch_target->mach != MACH_PPC32 &&
	       arch_target->mach != MACH_PPC64;
}

bool is_ibm_double_double_type(struct symbol *ctype)
{
	ctype = unwrap_float_type(ctype);
	if (!ctype || ctype->bit_size != 128)
		return false;
	if (ctype != &ldouble_ctype && ctype != &float64x_ctype)
		return false;
	return arch_target->mach == MACH_PPC32 ||
	       arch_target->mach == MACH_PPC64;
}

/*
 * Return the IEEE 754 precision (including the implicit or explicit integer
 * bit) and unbiased exponent range [min_exp, max_exp] of @ctype, or false if
 * @ctype does not have a supported IEEE 754 format.
 */
static bool float_format_params(struct symbol *ctype, int *prec, int *min_exp,
				int *max_exp)
{
	struct symbol *base = unwrap_float_type(ctype);
	unsigned int bytes = base && base->bit_size > 0 ?
			     bits_to_bytes(base->bit_size) : 0;

	if (bytes == 4) {
		*prec = 24;
		*min_exp = -126;
		*max_exp = 127;
		return true;
	}
	if (bytes == 8) {
		*prec = 53;
		*min_exp = -1022;
		*max_exp = 1023;
		return true;
	}
	if (is_extended80_float_type(ctype)) {
		*prec = 64;
		*min_exp = -16382;
		*max_exp = 16383;
		return true;
	}
	if (is_binary128_float_type(ctype)) {
		*prec = 113;
		*min_exp = -16382;
		*max_exp = 16383;
		return true;
	}
	return false;
}

/*
 * Normalize the nonzero 128-bit unsigned integer (@uhi, @ulo) so that its
 * most significant bit is at bit 127 (bit 63 of *@nhi), returning the number
 * of left-shift bits in [0, 127].
 */
static int norm_u128(unsigned long long uhi, unsigned long long ulo,
		     unsigned long long *nhi, unsigned long long *nlo)
{
	int lz;

	if (uhi) {
		lz = __builtin_clzll(uhi);
		if (lz == 0) {
			*nhi = uhi;
			*nlo = ulo;
		} else {
			*nhi = (uhi << lz) | (ulo >> (64 - lz));
			*nlo = ulo << lz;
		}
		return lz;
	}
	lz = __builtin_clzll(ulo);
	*nhi = ulo << lz;
	*nlo = 0;
	return 64 + lz;
}

/*
 * Round the normalized nonzero 128-bit significand (*@nhi, *@nlo) (with bit
 * 63 of *@nhi set) and unbiased exponent *@exp to an IEEE 754 format with
 * @prec significant bits (<= 113) and minimum normal exponent @min_exp, using
 * round-to-nearest-even. Return false if the value underflows to zero.
 */
static bool round_norm_sig(int *exp, unsigned long long *nhi,
			   unsigned long long *nlo, int prec, int min_exp)
{
	int keep = prec, drop;
	unsigned long long hi = *nhi, lo = *nlo;
	bool round_up;

	if (*exp < min_exp) {
		int sub = min_exp - *exp;

		if (sub > prec)
			return false;
		if (sub == prec) {
			if (hi == (1ULL << 63) && lo == 0)
				return false;
			*exp = min_exp - prec + 1;
			*nhi = 1ULL << 63;
			*nlo = 0;
			return true;
		}
		keep = prec - sub;
	}
	drop = 128 - keep;
	if (drop < 64) {
		unsigned long long half = 1ULL << (drop - 1);
		unsigned long long mask = (1ULL << drop) - 1;
		unsigned long long rem = lo & mask;

		round_up = rem > half || (rem == half && ((lo >> drop) & 1));
		lo &= ~mask;
		if (round_up) {
			lo += 1ULL << drop;
			if (lo == 0 && ++hi == 0) {
				hi = 1ULL << 63;
				(*exp)++;
			}
		}
	} else if (drop == 64) {
		unsigned long long half = 1ULL << 63;

		round_up = lo > half || (lo == half && (hi & 1));
		lo = 0;
		if (round_up && ++hi == 0) {
			hi = 1ULL << 63;
			(*exp)++;
		}
	} else {
		int d = drop - 64;
		unsigned long long half = 1ULL << (d - 1);
		unsigned long long mask = (1ULL << d) - 1;
		unsigned long long rem = hi & mask;

		round_up = rem > half ||
			   (rem == half && (lo != 0 || ((hi >> d) & 1)));
		hi &= ~mask;
		lo = 0;
		if (round_up) {
			hi += 1ULL << d;
			if (hi == 0) {
				hi = 1ULL << 63;
				(*exp)++;
			}
		}
	}
	*nhi = hi;
	*nlo = lo;
	return true;
}

/*
 * Pack a normalized nonzero value with sign bit @sign (0 or 1ULL << 63),
 * unbiased exponent @exp and rounded significand (@nhi, @nlo) (already
 * rounded to at most 113 significant bits) into IEEE 754 binary128.
 */
static void pack_binary128(unsigned long long sign, int exp,
			   unsigned long long nhi, unsigned long long nlo,
			   unsigned long long *hi, unsigned long long *lo)
{
	int shift;

	if (exp > 16383) {
		*hi = sign | 0x7fff000000000000ULL;
		*lo = 0;
		return;
	}
	if (exp >= -16382) {
		unsigned long long bexp = (unsigned long long)(exp + 16383);

		*hi = sign | (bexp << 48) | ((nhi >> 15) & ((1ULL << 48) - 1));
		*lo = (nhi << 49) | (nlo >> 15);
		return;
	}
	shift = 15 + (-16382 - exp);
	if (shift < 64) {
		*hi = sign | (nhi >> shift);
		*lo = (nhi << (64 - shift)) | (nlo >> shift);
	} else if (shift == 64) {
		*hi = sign;
		*lo = nhi;
	} else if (shift < 128) {
		*hi = sign;
		*lo = nhi >> (shift - 64);
	} else {
		*hi = sign;
		*lo = 0;
	}
}

/*
 * Unpack a finite nonzero IEEE 754 binary128 value (@hi, @lo) into its
 * unbiased exponent *@exp and normalized 128-bit significand (*@nhi, *@nlo)
 * with bit 63 of *@nhi set.
 */
static void unpack_binary128(unsigned long long hi, unsigned long long lo,
			     int *exp, unsigned long long *nhi,
			     unsigned long long *nlo)
{
	int bexp = (int)((hi >> 48) & 0x7fff);
	unsigned long long fhi = hi & ((1ULL << 48) - 1);

	if (bexp > 0) {
		*exp = bexp - 16383;
		*nhi = (1ULL << 63) | (fhi << 15) | (lo >> 49);
		*nlo = lo << 15;
	} else {
		int lz = norm_u128(fhi, lo, nhi, nlo);

		*exp = -16367 - lz;
	}
}

/*
 * Encode @v in the IEEE 754 binary128 format: a sign bit, a 15-bit biased
 * exponent and a 112-bit significand with an implicit integer bit. Return
 * the most significant 64 bits in @hi and the least significant 64 bits
 * in @lo. Every finite host long double value, whether it has the double,
 * x87 extended or binary128 format, is exactly representable in binary128.
 */
void encode_binary128(long double v, unsigned long long *hi,
		      unsigned long long *lo)
{
	const long double two64 = 18446744073709551616.0L;
	const long double two112 = two64 * 281474976710656.0L;
	unsigned long long sign = 0, mhi, mlo;
	int exp = 16383 + 112;
	long double t;

	*lo = 0;
	if (signbit(v))
		sign = 1ULL << 63;
	if (isnan(v)) {
		*hi = sign | 0x7fff800000000000ULL;
		return;
	}
	if (sign)
		v = -v;
	if (v == 0) {
		*hi = sign;
		return;
	}
	if (isinf(v)) {
		*hi = sign | 0x7fff000000000000ULL;
		return;
	}
	/*
	 * Scale v into [2^112, 2^113), or below 2^112 for a subnormal: the
	 * value is v * 2^(exp - 16383 - 112) and v is an integer.
	 */
	while (v >= 2 * two112 && exp < 0x7fff) {
		v /= 2;
		exp++;
	}
	while (v < two112 && exp > 1) {
		v *= 2;
		exp--;
	}
	if (exp >= 0x7fff) {
		*hi = sign | 0x7fff000000000000ULL;
		return;
	}
	/* Split the significand exactly into its upper and lower 64 bits. */
	mhi = (unsigned long long)(v / two64);
	t = v - (long double)mhi * two64;
	mlo = (unsigned long long)t;
	if (exp == 1 && !(mhi >> 48))
		exp = 0;
	*hi = sign | (unsigned long long)exp << 48 |
	      (mhi & ((1ULL << 48) - 1));
	*lo = mlo;
}

/*
 * Round the IEEE 754 binary128 value (*@hi, *@lo) to the precision and
 * exponent range of @ctype, keeping the result encoded as binary128.
 */
void round_binary128(unsigned long long *hi, unsigned long long *lo,
		     struct symbol *ctype)
{
	int prec, min_exp, max_exp, exp;
	unsigned long long sign, nhi, nlo;

	if (!float_format_params(ctype, &prec, &min_exp, &max_exp) ||
	    prec == 113)
		return;
	sign = *hi & (1ULL << 63);
	if (((*hi >> 48) & 0x7fff) == 0x7fff) {
		if ((*hi & ((1ULL << 48) - 1)) || *lo) {
			*hi = sign | 0x7fff800000000000ULL;
			*lo = 0;
		}
		return;
	}
	if (!(*hi & ~(1ULL << 63)) && !*lo)
		return;
	unpack_binary128(*hi, *lo, &exp, &nhi, &nlo);
	if (!round_norm_sig(&exp, &nhi, &nlo, prec, min_exp)) {
		*hi = sign;
		*lo = 0;
		return;
	}
	if (exp > max_exp) {
		*hi = sign | 0x7fff000000000000ULL;
		*lo = 0;
		return;
	}
	pack_binary128(sign, exp, nhi, nlo, hi, lo);
}

/*
 * Convert the 128-bit integer (@hi, @lo) directly to the IEEE 754 format of
 * @ctype with exact round-to-nearest-even and store the result in binary128.
 */
void int128_to_binary128(long long lo, unsigned long long hi,
			 bool is_signed, struct symbol *ctype,
			 unsigned long long *fhi, unsigned long long *flo)
{
	unsigned long long ulo = (unsigned long long)lo;
	unsigned long long uhi = hi;
	unsigned long long sign = 0, nhi, nlo;
	int prec = 113, min_exp = -16382, max_exp = 16383, exp, lz;

	if (is_signed && (uhi & (1ULL << 63))) {
		sign = 1ULL << 63;
		ulo = 0ULL - ulo;
		uhi = ~uhi + (ulo == 0 ? 1ULL : 0ULL);
	}
	if (!uhi && !ulo) {
		*fhi = 0;
		*flo = 0;
		return;
	}
	float_format_params(ctype, &prec, &min_exp, &max_exp);
	lz = norm_u128(uhi, ulo, &nhi, &nlo);
	exp = 127 - lz;
	round_norm_sig(&exp, &nhi, &nlo, prec, min_exp);
	if (exp > max_exp) {
		*fhi = sign | 0x7fff000000000000ULL;
		*flo = 0;
		return;
	}
	pack_binary128(sign, exp, nhi, nlo, fhi, flo);
}

/* Encode the IEEE 754 binary128 value (@hi, @lo) as IEEE 754 binary32. */
unsigned int encode_binary32(unsigned long long hi, unsigned long long lo)
{
	unsigned int sign = (hi >> 63) ? 0x80000000U : 0;
	unsigned long long nhi, nlo;
	int exp;

	if (((hi >> 48) & 0x7fff) == 0x7fff) {
		if ((hi & ((1ULL << 48) - 1)) || lo)
			return sign | 0x7fc00000U;
		return sign | 0x7f800000U;
	}
	if (!(hi & ~(1ULL << 63)) && !lo)
		return sign;
	unpack_binary128(hi, lo, &exp, &nhi, &nlo);
	if (!round_norm_sig(&exp, &nhi, &nlo, 24, -126))
		return sign;
	if (exp > 127)
		return sign | 0x7f800000U;
	if (exp >= -126)
		return sign | ((unsigned int)(exp + 127) << 23) |
		       (unsigned int)((nhi >> 40) & 0x7fffffU);
	return sign | (unsigned int)(nhi >> (40 + (-126 - exp)));
}

static unsigned long long pack_binary64(unsigned long long sign, int exp,
					unsigned long long nhi)
{
	if (exp > 1023)
		return sign | 0x7ff0000000000000ULL;
	if (exp >= -1022)
		return sign | ((unsigned long long)(exp + 1023) << 52) |
		       ((nhi >> 11) & ((1ULL << 52) - 1));
	return sign | (nhi >> (11 + (-1022 - exp)));
}

/* Encode the IEEE 754 binary128 value (@hi, @lo) as IEEE 754 binary64. */
unsigned long long encode_binary64(unsigned long long hi, unsigned long long lo)
{
	unsigned long long sign = hi & (1ULL << 63);
	unsigned long long nhi, nlo;
	int exp;

	if (((hi >> 48) & 0x7fff) == 0x7fff) {
		if ((hi & ((1ULL << 48) - 1)) || lo)
			return sign | 0x7ff8000000000000ULL;
		return sign | 0x7ff0000000000000ULL;
	}
	if (!(hi & ~(1ULL << 63)) && !lo)
		return sign;
	unpack_binary128(hi, lo, &exp, &nhi, &nlo);
	if (!round_norm_sig(&exp, &nhi, &nlo, 53, -1022))
		return sign;
	return pack_binary64(sign, exp, nhi);
}

/*
 * Encode the IEEE 754 binary128 value (@hi, @lo) in the x87 80-bit extended
 * precision format: a 64-bit significand with an explicit integer bit, a
 * 15-bit biased exponent and a sign bit.
 */
void encode_x87(unsigned long long hi, unsigned long long lo,
		unsigned long long *mant, unsigned int *sexp)
{
	unsigned int sign = (hi >> 63) ? 0x8000 : 0;
	unsigned long long nhi, nlo;
	int exp;

	if (((hi >> 48) & 0x7fff) == 0x7fff) {
		if ((hi & ((1ULL << 48) - 1)) || lo)
			*mant = 0xc000000000000000ULL;
		else
			*mant = 1ULL << 63;
		*sexp = sign | 0x7fff;
		return;
	}
	if (!(hi & ~(1ULL << 63)) && !lo) {
		*mant = 0;
		*sexp = sign;
		return;
	}
	unpack_binary128(hi, lo, &exp, &nhi, &nlo);
	if (!round_norm_sig(&exp, &nhi, &nlo, 64, -16382)) {
		*mant = 0;
		*sexp = sign;
		return;
	}
	if (exp > 16383) {
		*mant = 1ULL << 63;
		*sexp = sign | 0x7fff;
		return;
	}
	if (exp >= -16382) {
		*mant = nhi;
		*sexp = sign | (unsigned int)(exp + 16383);
		return;
	}
	*mant = nhi >> (-16382 - exp);
	*sexp = sign;
}

long double decode_binary128_ld(unsigned long long hi, unsigned long long lo)
{
	unsigned long long nhi, nlo;
	bool neg = (hi >> 63) != 0;
	int exp;
	long double v;

	if (((hi >> 48) & 0x7fff) == 0x7fff) {
		if ((hi & ((1ULL << 48) - 1)) || lo)
			return neg ? -NAN : NAN;
		return neg ? -INFINITY : INFINITY;
	}
	if (!(hi & ~(1ULL << 63)) && !lo)
		return neg ? -0.0L : 0.0L;
	unpack_binary128(hi, lo, &exp, &nhi, &nlo);
	/*
	 * Round once to the precision and exponent range of the host long
	 * double such that the conversion and the scaling below are exact.
	 */
	if (!round_norm_sig(&exp, &nhi, &nlo, LDBL_MANT_DIG, LDBL_MIN_EXP - 1))
		return neg ? -0.0L : 0.0L;
	if (exp > LDBL_MAX_EXP - 1)
		return neg ? -INFINITY : INFINITY;
	v = (long double)nhi * 18446744073709551616.0L + (long double)nlo;
	exp -= 127;
	while (exp >= 512) {
		v *= 0x1p512L;
		exp -= 512;
	}
	while (exp <= -512) {
		v *= 0x1p-512L;
		exp += 512;
	}
	while (exp > 0) {
		v *= 2.0L;
		exp--;
	}
	while (exp < 0) {
		v *= 0.5L;
		exp++;
	}
	return neg ? -v : v;
}

static bool is_nan_binary128(unsigned long long hi, unsigned long long lo)
{
	return ((hi >> 48) & 0x7fff) == 0x7fff &&
	       ((hi & ((1ULL << 48) - 1)) || lo);
}

static bool is_zero_binary128(unsigned long long hi, unsigned long long lo)
{
	return !(hi & ~(1ULL << 63)) && !lo;
}

static bool is_inf_binary128(unsigned long long hi, unsigned long long lo)
{
	return (hi & ~(1ULL << 63)) == 0x7fff000000000000ULL && !lo;
}

/*
 * Shift the 128-bit unsigned integer (*@hi, *@lo) right by @n bits and
 * return whether any nonzero bit has been shifted out.
 */
static bool shr_u128(unsigned long long *hi, unsigned long long *lo, int n)
{
	unsigned long long h = *hi, l = *lo;
	bool lost;

	if (n <= 0)
		return false;
	if (n >= 128) {
		*hi = 0;
		*lo = 0;
		return h || l;
	}
	if (n >= 64) {
		lost = l || (n > 64 && (h & ((1ULL << (n - 64)) - 1)));
		*lo = h >> (n - 64);
		*hi = 0;
		return lost;
	}
	lost = (l & ((1ULL << n) - 1)) != 0;
	*lo = (l >> n) | (h << (64 - n));
	*hi = h >> n;
	return lost;
}

/* Compute the 128-bit product (*@hi, *@lo) of @a and @b. */
static void mul_u64(unsigned long long a, unsigned long long b,
		    unsigned long long *hi, unsigned long long *lo)
{
	unsigned long long a0 = a & 0xffffffffULL, a1 = a >> 32;
	unsigned long long b0 = b & 0xffffffffULL, b1 = b >> 32;
	unsigned long long p00 = a0 * b0, p01 = a0 * b1;
	unsigned long long p10 = a1 * b0, p11 = a1 * b1;
	unsigned long long mid = (p00 >> 32) + (p01 & 0xffffffffULL) +
				 (p10 & 0xffffffffULL);

	*lo = (mid << 32) | (p00 & 0xffffffffULL);
	*hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
}

static unsigned long long add_carry(unsigned long long a, unsigned long long b,
				    unsigned int *carry)
{
	unsigned long long s = a + b;

	*carry += s < a;
	return s;
}

/*
 * Round (-1)^@sign * (@nhi, @nlo) * 2^(@exp - 127) to binary128, where
 * (@nhi, @nlo) is normalized and has bit 0 set if any nonzero bits of the
 * exact value have been discarded (sticky bit).
 */
static void round_pack_binary128(unsigned long long sign, int exp,
				 unsigned long long nhi, unsigned long long nlo,
				 unsigned long long *hi, unsigned long long *lo)
{
	if (!round_norm_sig(&exp, &nhi, &nlo, 113, -16382)) {
		*hi = sign;
		*lo = 0;
		return;
	}
	pack_binary128(sign, exp, nhi, nlo, hi, lo);
}

static void add_binary128_prec(unsigned long long hi1, unsigned long long lo1,
			       unsigned long long hi2, unsigned long long lo2,
			       int prec, int min_exp, int max_exp,
			       unsigned long long *hi, unsigned long long *lo)
{
	unsigned long long s1 = hi1 & (1ULL << 63), s2 = hi2 & (1ULL << 63);
	unsigned long long ah, al, bh, bl, rh, rl, nh, nl;
	int e1, e2;
	bool sticky;

	if (is_inf_binary128(hi1, lo1) || is_inf_binary128(hi2, lo2)) {
		if (is_inf_binary128(hi1, lo1) && is_inf_binary128(hi2, lo2) &&
		    s1 != s2) {
			*hi = 0x7fff800000000000ULL;
			*lo = 0;
		} else if (is_inf_binary128(hi1, lo1)) {
			*hi = hi1;
			*lo = lo1;
		} else {
			*hi = hi2;
			*lo = lo2;
		}
		return;
	}
	if (is_zero_binary128(hi2, lo2)) {
		/* -0 + -0 is -0 and +0 + -0 is +0 when rounding to nearest. */
		if (is_zero_binary128(hi1, lo1)) {
			*hi = s1 & s2;
			*lo = 0;
			return;
		}
		if (prec == 113) {
			*hi = hi1;
			*lo = lo1;
			return;
		}
		unpack_binary128(hi1, lo1, &e1, &nh, &nl);
		goto pack;
	}
	if (is_zero_binary128(hi1, lo1)) {
		if (prec == 113) {
			*hi = hi2;
			*lo = lo2;
			return;
		}
		s1 = s2;
		unpack_binary128(hi2, lo2, &e1, &nh, &nl);
		goto pack;
	}
	unpack_binary128(hi1, lo1, &e1, &ah, &al);
	unpack_binary128(hi2, lo2, &e2, &bh, &bl);
	/* Make the first operand the one with the largest magnitude. */
	if (e1 < e2 || (e1 == e2 && (ah < bh || (ah == bh && al < bl)))) {
		unsigned long long t;
		int te;

		t = s1; s1 = s2; s2 = t;
		t = ah; ah = bh; bh = t;
		t = al; al = bl; bl = t;
		te = e1; e1 = e2; e2 = te;
	}
	/*
	 * Make room for a carry. The 15 least significant bits of an unpacked
	 * binary128 significand are zero so this shift is exact. Shifting the
	 * second operand by more than one extra bit can only discard bits if
	 * the result does not suffer from cancellation of more than a few bits.
	 */
	shr_u128(&ah, &al, 2);
	sticky = shr_u128(&bh, &bl, 2 + e1 - e2);
	if (s1 == s2) {
		rl = al + bl;
		rh = ah + bh + (rl < al);
	} else {
		rl = al - bl;
		rh = ah - bh - (al < bl);
		/* Subtract the discarded fraction of the second operand. */
		if (sticky && rl-- == 0)
			rh--;
		if (!rh && !rl) {
			/* x - x is +0 when rounding to nearest. */
			*hi = 0;
			*lo = 0;
			return;
		}
	}
	if (sticky)
		rl |= 1;
	e1 = e1 + 2 - norm_u128(rh, rl, &nh, &nl);
pack:
	if (!round_norm_sig(&e1, &nh, &nl, prec, min_exp)) {
		*hi = s1;
		*lo = 0;
		return;
	}
	if (e1 > max_exp) {
		*hi = s1 | 0x7fff000000000000ULL;
		*lo = 0;
		return;
	}
	pack_binary128(s1, e1, nh, nl, hi, lo);
}

static void add_binary128(unsigned long long hi1, unsigned long long lo1,
			  unsigned long long hi2, unsigned long long lo2,
			  unsigned long long *hi, unsigned long long *lo)
{
	add_binary128_prec(hi1, lo1, hi2, lo2, 113, -16382, 16383, hi, lo);
}

static void mul_binary128(unsigned long long hi1, unsigned long long lo1,
			  unsigned long long hi2, unsigned long long lo2,
			  unsigned long long *hi, unsigned long long *lo)
{
	unsigned long long sign = (hi1 ^ hi2) & (1ULL << 63);
	unsigned long long ah, al, bh, bl, t1, x0, x1, y0, y1, z0, z1;
	unsigned long long r0, r1, r2, r3;
	unsigned int c1 = 0, c2 = 0;
	int e1, e2, exp;

	if (is_inf_binary128(hi1, lo1) || is_inf_binary128(hi2, lo2)) {
		if (is_zero_binary128(hi1, lo1) ||
		    is_zero_binary128(hi2, lo2)) {
			*hi = 0x7fff800000000000ULL;
			*lo = 0;
		} else {
			*hi = sign | 0x7fff000000000000ULL;
			*lo = 0;
		}
		return;
	}
	if (is_zero_binary128(hi1, lo1) || is_zero_binary128(hi2, lo2)) {
		*hi = sign;
		*lo = 0;
		return;
	}
	unpack_binary128(hi1, lo1, &e1, &ah, &al);
	unpack_binary128(hi2, lo2, &e2, &bh, &bl);
	/* Compute the 256-bit product (r3, r2, r1, r0) in [2^254, 2^256). */
	mul_u64(al, bl, &t1, &r0);
	mul_u64(al, bh, &x1, &x0);
	mul_u64(ah, bl, &y1, &y0);
	mul_u64(ah, bh, &z1, &z0);
	r1 = add_carry(t1, x0, &c1);
	r1 = add_carry(r1, y0, &c1);
	r2 = add_carry(x1, y1, &c2);
	r2 = add_carry(r2, z0, &c2);
	r2 = add_carry(r2, c1, &c2);
	r3 = z1 + c2;
	exp = e1 + e2 + 1;
	if (!(r3 >> 63)) {
		r3 = (r3 << 1) | (r2 >> 63);
		r2 = (r2 << 1) | (r1 >> 63);
		r1 <<= 1;
		exp--;
	}
	if (r1 || r0)
		r2 |= 1;
	round_pack_binary128(sign, exp, r3, r2, hi, lo);
}

static void div_binary128(unsigned long long hi1, unsigned long long lo1,
			  unsigned long long hi2, unsigned long long lo2,
			  unsigned long long *hi, unsigned long long *lo)
{
	unsigned long long sign = (hi1 ^ hi2) & (1ULL << 63);
	unsigned long long ah, al, bh, bl, qh = 0, ql = 0;
	int e1, e2, exp, i;

	if (is_inf_binary128(hi1, lo1)) {
		*hi = is_inf_binary128(hi2, lo2) ? 0x7fff800000000000ULL :
		      sign | 0x7fff000000000000ULL;
		*lo = 0;
		return;
	}
	if (is_inf_binary128(hi2, lo2)) {
		*hi = sign;
		*lo = 0;
		return;
	}
	if (is_zero_binary128(hi2, lo2)) {
		*hi = is_zero_binary128(hi1, lo1) ? 0x7fff800000000000ULL :
		      sign | 0x7fff000000000000ULL;
		*lo = 0;
		return;
	}
	if (is_zero_binary128(hi1, lo1)) {
		*hi = sign;
		*lo = 0;
		return;
	}
	unpack_binary128(hi1, lo1, &e1, &ah, &al);
	unpack_binary128(hi2, lo2, &e2, &bh, &bl);
	/* Use the 113-bit integer significands and long division. */
	shr_u128(&ah, &al, 15);
	shr_u128(&bh, &bl, 15);
	for (i = 0; i < 128; i++) {
		qh = (qh << 1) | (ql >> 63);
		ql <<= 1;
		if (ah > bh || (ah == bh && al >= bl)) {
			ah = ah - bh - (al < bl);
			al -= bl;
			ql |= 1;
		}
		ah = (ah << 1) | (al >> 63);
		al <<= 1;
	}
	/* (qh, ql) = floor(2^127 * a / b) is in [2^126, 2^128). */
	exp = e1 - e2;
	if (!(qh >> 63)) {
		qh = (qh << 1) | (ql >> 63);
		ql <<= 1;
		exp--;
	}
	if (ah || al)
		ql |= 1;
	round_pack_binary128(sign, exp, qh, ql, hi, lo);
}

/*
 * Compute (@hi1, @lo1) @op (@hi2, @lo2) for the IEEE 754 binary128 operands
 * and the operator @op ('+', '-', '*' or '/') with round-to-nearest-even and
 * store the binary128 result in (*@hi, *@lo). A NaN operand propagates as a
 * quiet NaN and an invalid operation yields the positive default quiet NaN.
 * Return false if @op is not supported.
 */
bool binary128_arith(int op, unsigned long long hi1, unsigned long long lo1,
		     unsigned long long hi2, unsigned long long lo2,
		     unsigned long long *hi, unsigned long long *lo)
{
	if (op != '+' && op != '-' && op != '*' && op != '/')
		return false;
	if (is_nan_binary128(hi1, lo1) || is_nan_binary128(hi2, lo2)) {
		if (is_nan_binary128(hi1, lo1)) {
			*hi = hi1 | 0x0000800000000000ULL;
			*lo = lo1;
		} else {
			*hi = hi2 | 0x0000800000000000ULL;
			*lo = lo2;
		}
		return true;
	}
	switch (op) {
	case '+':
		add_binary128(hi1, lo1, hi2, lo2, hi, lo);
		break;
	case '-':
		add_binary128(hi1, lo1, hi2 ^ (1ULL << 63), lo2, hi, lo);
		break;
	case '*':
		mul_binary128(hi1, lo1, hi2, lo2, hi, lo);
		break;
	case '/':
		div_binary128(hi1, lo1, hi2, lo2, hi, lo);
		break;
	}
	return true;
}

/*
 * Convert the IEEE 754 binary128 value (@hi, @lo) to an integer with @size
 * (1..64) bits by truncating toward zero and store the result in *@val.
 * Return false if the value is not finite or if the truncated value is not
 * representable in the integer type.
 */
bool binary128_to_int64(unsigned long long hi, unsigned long long lo,
			int size, bool is_unsigned, long long *val)
{
	bool neg = (hi >> 63) != 0;
	unsigned long long nhi, nlo, mag;
	int exp;

	if (((hi >> 48) & 0x7fff) == 0x7fff)
		return false;
	if (is_zero_binary128(hi, lo)) {
		*val = 0;
		return true;
	}
	unpack_binary128(hi, lo, &exp, &nhi, &nlo);
	if (exp < 0)
		mag = 0;
	else if (exp >= 64)
		return false;
	else
		mag = nhi >> (63 - exp);
	if (is_unsigned) {
		if (neg && mag)
			return false;
		if (size < 64 && mag >= (1ULL << size))
			return false;
		*val = (long long)mag;
	} else {
		unsigned long long lim = 1ULL << (size - 1);

		if (neg ? mag > lim : mag >= lim)
			return false;
		*val = (long long)(neg ? 0ULL - mag : mag);
	}
	return true;
}

/*
 * Compare two IEEE 754 binary128 values (@hi1, @lo1) and (@hi2, @lo2).
 * If either operand is NaN, set *@unordered to true and return 0.
 * Otherwise set *@unordered to false and return -1, 0, or 1.
 */
int compare_binary128(unsigned long long hi1, unsigned long long lo1,
		      unsigned long long hi2, unsigned long long lo2,
		      bool *unordered)
{
	bool neg1, neg2;
	unsigned long long mag1, mag2;

	if (is_nan_binary128(hi1, lo1) || is_nan_binary128(hi2, lo2)) {
		*unordered = true;
		return 0;
	}
	*unordered = false;
	if (is_zero_binary128(hi1, lo1) && is_zero_binary128(hi2, lo2))
		return 0;
	neg1 = (hi1 >> 63) != 0;
	neg2 = (hi2 >> 63) != 0;
	if (neg1 != neg2)
		return neg1 ? -1 : 1;
	mag1 = hi1 & ~(1ULL << 63);
	mag2 = hi2 & ~(1ULL << 63);
	if (mag1 != mag2)
		return (mag1 < mag2) ^ neg1 ? -1 : 1;
	if (lo1 != lo2)
		return (lo1 < lo2) ^ neg1 ? -1 : 1;
	return 0;
}

