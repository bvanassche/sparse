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

int float_format_tag(struct symbol *ctype)
{
	ctype = unwrap_float_type(ctype);
	if (!ctype || ctype->type != SYM_BASETYPE ||
	    ctype->ctype.base_type != &fp_type || ctype->bit_size <= 0)
		return 0;
	if (is_binary128_float_type(ctype))
		return 3;
	if (is_ibm_double_double_type(ctype))
		return 4;
	if (is_extended80_float_type(ctype))
		return 2;
	return 1;
}

bool same_float_format(struct symbol *a, struct symbol *b)
{
	int fa = float_format_tag(a);

	return fa && fa == float_format_tag(b) && a->bit_size == b->bit_size;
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

	if (is_ibm_double_double_type(ctype)) {
		unsigned long long dhi, dlo;

		binary128_to_ibm_dd(*hi, *lo, &dhi, &dlo);
		ibm_dd_to_binary128(dhi, dlo, hi, lo);
		return;
	}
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

static bool fit_mag_to_int128(bool neg, unsigned long long uhi,
			       unsigned long long ulo, int size,
			       bool is_unsigned, unsigned long long *rhi,
			       unsigned long long *rlo)
{
	if (is_unsigned) {
		if (neg && (uhi || ulo))
			return false;
		if (size <= 64) {
			if (uhi)
				return false;
			if (size < 64 && ulo >= (1ULL << size))
				return false;
		} else if (size < 128 && uhi >= (1ULL << (size - 64))) {
			return false;
		}
		*rhi = uhi;
		*rlo = ulo;
	} else {
		unsigned long long lim_hi = 0, lim_lo = 0;

		if (size <= 64)
			lim_lo = 1ULL << (size - 1);
		else
			lim_hi = 1ULL << (size - 65);
		if (neg) {
			if (uhi > lim_hi || (uhi == lim_hi && ulo > lim_lo))
				return false;
			*rlo = 0ULL - ulo;
			*rhi = 0ULL - uhi - (ulo != 0 ? 1ULL : 0ULL);
		} else {
			if (uhi > lim_hi || (uhi == lim_hi && ulo >= lim_lo))
				return false;
			*rhi = uhi;
			*rlo = ulo;
		}
	}
	return true;
}

/*
 * Convert the IEEE 754 binary128 value (@hi, @lo) to an integer with @size
 * (1..128) bits by truncating toward zero and store the result in (@rhi, @rlo).
 * Return false if the value is not finite or if the truncated value is not
 * representable in the integer type.
 */
bool binary128_to_int128(unsigned long long hi, unsigned long long lo,
			 int size, bool is_unsigned,
			 unsigned long long *rhi, unsigned long long *rlo)
{
	bool neg = (hi >> 63) != 0;
	unsigned long long nhi, nlo, uhi = 0, ulo = 0;
	int exp;

	if (size <= 0 || size > 128 || ((hi >> 48) & 0x7fff) == 0x7fff)
		return false;
	if (is_zero_binary128(hi, lo)) {
		*rhi = 0;
		*rlo = 0;
		return true;
	}
	unpack_binary128(hi, lo, &exp, &nhi, &nlo);
	if (exp < 0) {
		uhi = 0;
		ulo = 0;
	} else if (exp >= 128) {
		return false;
	} else {
		int sh = 127 - exp;

		if (sh == 0) {
			uhi = nhi;
			ulo = nlo;
		} else if (sh < 64) {
			uhi = nhi >> sh;
			ulo = (nlo >> sh) | (nhi << (64 - sh));
		} else {
			uhi = 0;
			ulo = nhi >> (sh - 64);
		}
	}
	return fit_mag_to_int128(neg, uhi, ulo, size, is_unsigned, rhi, rlo);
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
	unsigned long long rhi, rlo;

	if (size > 64 ||
	    !binary128_to_int128(hi, lo, size, is_unsigned, &rhi, &rlo))
		return false;
	*val = (long long)rlo;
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

/*
 * Return whether the normalized nonzero magnitude (@exp, @nhi, @nlo) (bit 63
 * of @nhi set) is exactly representable as a canonical IBM double-double pair
 * (hi + lo) of IEEE 754 binary64 values.
 */
static bool norm_sig_exact_in_ibm_dd(int exp, unsigned long long nhi,
				     unsigned long long nlo)
{
	int hi_exp = exp, res_exp, chk_exp, lz;
	unsigned long long hi_hi = nhi, hi_lo = nlo;
	unsigned long long diff_hi, diff_lo, res_hi, res_lo;

	if (exp > 1023)
		return false;
	if (!round_norm_sig(&hi_exp, &hi_hi, &hi_lo, 53, -1022))
		return false;
	if (hi_exp > 1023)
		return false;
	if (hi_exp > exp) {
		diff_lo = 0ULL - nlo;
		diff_hi = (0ULL - nhi) - (nlo != 0 ? 1ULL : 0ULL);
	} else if (hi_hi > nhi) {
		diff_lo = 0ULL - nlo;
		diff_hi = hi_hi - nhi - (nlo != 0 ? 1ULL : 0ULL);
	} else {
		diff_hi = nhi - hi_hi;
		diff_lo = nlo;
	}
	if (!diff_hi && !diff_lo)
		return true;
	lz = norm_u128(diff_hi, diff_lo, &res_hi, &res_lo);
	res_exp = exp - lz;
	chk_exp = res_exp;
	diff_hi = res_hi;
	diff_lo = res_lo;
	if (!round_norm_sig(&chk_exp, &diff_hi, &diff_lo, 53, -1022))
		return false;
	return chk_exp == res_exp && diff_hi == res_hi && diff_lo == res_lo;
}

/*
 * Return whether the IEEE 754 binary128 value (@hi, @lo) is exactly
 * representable in the floating-point format of @ctype (or is NaN).
 */
bool binary128_exact_in_float(unsigned long long hi, unsigned long long lo,
			      struct symbol *ctype)
{
	unsigned long long rhi = hi, rlo = lo;
	int prec, min_exp, max_exp;

	if (is_nan_binary128(hi, lo))
		return true;
	if (is_ibm_double_double_type(ctype)) {
		unsigned long long mag_hi = hi & ~(1ULL << 63);
		unsigned long long nhi, nlo;
		int exp;

		if (!mag_hi && !lo)
			return true;
		if (((hi >> 48) & 0x7fff) == 0x7fff)
			return true;
		unpack_binary128(hi, lo, &exp, &nhi, &nlo);
		return norm_sig_exact_in_ibm_dd(exp, nhi, nlo);
	}
	if (!float_format_params(ctype, &prec, &min_exp, &max_exp))
		return false;
	round_binary128(&rhi, &rlo, ctype);
	return rhi == hi && rlo == lo;
}

/*
 * Return whether the 128-bit integer (@hi, @lo) is exactly representable in
 * the floating-point format of @ctype.
 */
bool int128_exact_in_float(long long lo, unsigned long long hi,
			   bool is_signed, struct symbol *ctype)
{
	unsigned long long ulo = (unsigned long long)lo;
	unsigned long long uhi = hi;
	unsigned long long nhi, nlo;
	int prec, min_exp, max_exp, exp, lz, drop;

	if (is_signed && (uhi & (1ULL << 63))) {
		ulo = 0ULL - ulo;
		uhi = ~uhi + (ulo == 0 ? 1ULL : 0ULL);
	}
	if (!uhi && !ulo)
		return true;
	lz = norm_u128(uhi, ulo, &nhi, &nlo);
	exp = 127 - lz;
	if (is_ibm_double_double_type(ctype))
		return norm_sig_exact_in_ibm_dd(exp, nhi, nlo);
	if (!float_format_params(ctype, &prec, &min_exp, &max_exp))
		return false;
	if (exp > max_exp)
		return false;
	drop = 128 - prec;
	if (drop < 64)
		return (nlo & ((1ULL << drop) - 1)) == 0;
	if (drop == 64)
		return nlo == 0;
	return nlo == 0 && (nhi & ((1ULL << (drop - 64)) - 1)) == 0;
}

static bool is_nan_b64(unsigned long long d)
{
	return (d & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL &&
	       (d & ((1ULL << 52) - 1)) != 0;
}

static bool is_inf_b64(unsigned long long d)
{
	return (d & ~(1ULL << 63)) == 0x7ff0000000000000ULL;
}

static bool is_zero_b64(unsigned long long d)
{
	return (d & ~(1ULL << 63)) == 0;
}

static void binary64_to_binary128(unsigned long long d,
				  unsigned long long *hi,
				  unsigned long long *lo)
{
	unsigned long long sign = d & (1ULL << 63);
	int bexp = (int)((d >> 52) & 0x7ff);
	unsigned long long frac = d & ((1ULL << 52) - 1);

	if (bexp == 0x7ff) {
		*hi = sign | (frac ? 0x7fff800000000000ULL :
				     0x7fff000000000000ULL);
		*lo = 0;
		return;
	}
	if (bexp == 0) {
		int lz;

		if (!frac) {
			*hi = sign;
			*lo = 0;
			return;
		}
		lz = __builtin_clzll(frac);
		pack_binary128(sign, -1011 - lz, frac << lz, 0, hi, lo);
		return;
	}
	pack_binary128(sign, bexp - 1023, (1ULL << 63) | (frac << 11), 0,
		       hi, lo);
}

static int compare_b64(unsigned long long a, unsigned long long b)
{
	bool neg1, neg2;
	unsigned long long mag1, mag2;

	if (is_zero_b64(a) && is_zero_b64(b))
		return 0;
	neg1 = (a >> 63) != 0;
	neg2 = (b >> 63) != 0;
	if (neg1 != neg2)
		return neg1 ? -1 : 1;
	mag1 = a & ~(1ULL << 63);
	mag2 = b & ~(1ULL << 63);
	if (mag1 == mag2)
		return 0;
	return (mag1 < mag2) ^ neg1 ? -1 : 1;
}

static unsigned long long add_b64(unsigned long long a, unsigned long long b)
{
	unsigned long long ha, la, hb, lb, hr, lr;

	if (is_nan_b64(a))
		return a | 0x0008000000000000ULL;
	if (is_nan_b64(b))
		return b | 0x0008000000000000ULL;
	binary64_to_binary128(a, &ha, &la);
	binary64_to_binary128(b, &hb, &lb);
	add_binary128_prec(ha, la, hb, lb, 53, -1022, 1023, &hr, &lr);
	return encode_binary64(hr, lr);
}

static unsigned long long sub_b64(unsigned long long a, unsigned long long b)
{
	if (is_nan_b64(a))
		return a | 0x0008000000000000ULL;
	if (is_nan_b64(b))
		return b | 0x0008000000000000ULL;
	return add_b64(a, b ^ (1ULL << 63));
}

static void two_sum_b64(unsigned long long a, unsigned long long b,
			unsigned long long *s, unsigned long long *e)
{
	unsigned long long sum = add_b64(a, b);
	unsigned long long bb;

	*s = sum;
	if (is_inf_b64(sum) || is_nan_b64(sum) || is_zero_b64(sum)) {
		*e = 0;
		return;
	}
	bb = sub_b64(sum, a);
	if (is_inf_b64(bb)) {
		unsigned long long ha, la, hb, lb, hs, ls, r_hi, r_lo;

		binary64_to_binary128(a, &ha, &la);
		binary64_to_binary128(b, &hb, &lb);
		add_binary128(ha, la, hb, lb, &r_hi, &r_lo);
		binary64_to_binary128(sum, &hs, &ls);
		add_binary128(r_hi, r_lo, hs ^ (1ULL << 63), ls, &r_hi, &r_lo);
		*e = encode_binary64(r_hi, r_lo);
	} else {
		*e = add_b64(sub_b64(a, sub_b64(sum, bb)), sub_b64(b, bb));
	}
	if (is_zero_b64(*e))
		*e = 0;
}

void negate_ibm_dd(unsigned long long *hi, unsigned long long *lo)
{
	*hi ^= 1ULL << 63;
	if (*lo & ~(1ULL << 63))
		*lo ^= 1ULL << 63;
	else
		*lo = 0;
}

/*
 * Convert the IEEE 754 binary128 value (@hi, @lo) to canonical IBM
 * double-double (@dhi, @dlo).
 */
void binary128_to_ibm_dd(unsigned long long hi, unsigned long long lo,
			 unsigned long long *dhi, unsigned long long *dlo)
{
	unsigned long long sign = hi & (1ULL << 63);
	unsigned long long h, l, h128_hi, h128_lo, r_hi, r_lo;

	if (is_nan_binary128(hi, lo)) {
		*dhi = sign | 0x7ff8000000000000ULL;
		*dlo = 0;
		return;
	}
	if (is_inf_binary128(hi, lo)) {
		*dhi = sign | 0x7ff0000000000000ULL;
		*dlo = 0;
		return;
	}
	if (is_zero_binary128(hi, lo)) {
		*dhi = sign;
		*dlo = 0;
		return;
	}
	h = encode_binary64(hi, lo);
	if (is_inf_b64(h) || is_zero_b64(h)) {
		*dhi = h;
		*dlo = 0;
		return;
	}
	binary64_to_binary128(h, &h128_hi, &h128_lo);
	add_binary128(hi, lo, h128_hi ^ (1ULL << 63), h128_lo, &r_hi, &r_lo);
	l = encode_binary64(r_hi, r_lo);
	if (is_zero_b64(l)) {
		*dhi = h;
		*dlo = 0;
		return;
	}
	two_sum_b64(h, l, dhi, dlo);
}

/*
 * Convert the IBM double-double value (@dhi, @dlo) to IEEE 754 binary128
 * (@hi, @lo).
 */
void ibm_dd_to_binary128(unsigned long long dhi, unsigned long long dlo,
			 unsigned long long *hi, unsigned long long *lo)
{
	unsigned long long h128_hi, h128_lo, l128_hi, l128_lo;

	binary64_to_binary128(dhi, &h128_hi, &h128_lo);
	if (is_nan_b64(dhi) || is_inf_b64(dhi) || is_zero_b64(dlo)) {
		*hi = h128_hi;
		*lo = h128_lo;
		return;
	}
	binary64_to_binary128(dlo, &l128_hi, &l128_lo);
	add_binary128(h128_hi, h128_lo, l128_hi, l128_lo, hi, lo);
}

/*
 * Convert the IBM double-double value (@dhi, @dlo) to the IEEE 754 format of
 * @ctype with single rounding and store the result in binary128 (@hi, @lo).
 */
void ibm_dd_to_float_b128(unsigned long long dhi, unsigned long long dlo,
			  struct symbol *ctype, unsigned long long *hi,
			  unsigned long long *lo)
{
	int prec, min_exp, max_exp;
	unsigned long long h128_hi, h128_lo, l128_hi, l128_lo;

	if (!float_format_params(ctype, &prec, &min_exp, &max_exp)) {
		ibm_dd_to_binary128(dhi, dlo, hi, lo);
		return;
	}
	binary64_to_binary128(dhi, &h128_hi, &h128_lo);
	if (is_nan_b64(dhi) || is_inf_b64(dhi)) {
		*hi = h128_hi;
		*lo = h128_lo;
		return;
	}
	if (is_zero_b64(dlo)) {
		*hi = h128_hi;
		*lo = h128_lo;
		round_binary128(hi, lo, ctype);
		return;
	}
	binary64_to_binary128(dlo, &l128_hi, &l128_lo);
	add_binary128_prec(h128_hi, h128_lo, l128_hi, l128_lo,
			   prec, min_exp, max_exp, hi, lo);
}

/*
 * Convert the 128-bit integer (@hi, @lo) directly to canonical IBM
 * double-double (@dhi, @dlo) without losing 128-bit span in binary128.
 */
void int128_to_ibm_dd(long long lo, unsigned long long hi, bool is_signed,
		      unsigned long long *dhi, unsigned long long *dlo)
{
	unsigned long long ulo = (unsigned long long)lo;
	unsigned long long uhi = hi;
	unsigned long long sign = 0, nhi, nlo, h_hi, h_lo;
	unsigned long long m_hi, m_lo, diff_hi, diff_lo, l_nhi, l_nlo;
	unsigned long long h, l, lsign;
	int exp, h_exp, l_exp, lz, shift;

	if (is_signed && (uhi & (1ULL << 63))) {
		sign = 1ULL << 63;
		ulo = 0ULL - ulo;
		uhi = ~uhi + (ulo == 0 ? 1ULL : 0ULL);
	}
	if (!uhi && !ulo) {
		*dhi = 0;
		*dlo = 0;
		return;
	}
	lz = norm_u128(uhi, ulo, &nhi, &nlo);
	exp = 127 - lz;
	h_exp = exp;
	h_hi = nhi;
	h_lo = nlo;
	round_norm_sig(&h_exp, &h_hi, &h_lo, 53, -1022);
	h = pack_binary64(sign, h_exp, h_hi);
	if (h_exp == 128) {
		diff_lo = 0ULL - ulo;
		diff_hi = (0ULL - uhi) - (ulo != 0 ? 1ULL : 0ULL);
		lsign = sign ^ (1ULL << 63);
	} else {
		shift = 127 - h_exp;
		if (shift == 0) {
			m_hi = h_hi;
			m_lo = 0;
		} else if (shift < 64) {
			m_hi = h_hi >> shift;
			m_lo = h_hi << (64 - shift);
		} else {
			m_hi = 0;
			m_lo = h_hi >> (shift - 64);
		}
		if (uhi > m_hi || (uhi == m_hi && ulo >= m_lo)) {
			diff_lo = ulo - m_lo;
			diff_hi = uhi - m_hi - (ulo < m_lo ? 1ULL : 0ULL);
			lsign = sign;
		} else {
			diff_lo = m_lo - ulo;
			diff_hi = m_hi - uhi - (m_lo < ulo ? 1ULL : 0ULL);
			lsign = sign ^ (1ULL << 63);
		}
	}
	if (!diff_hi && !diff_lo) {
		*dhi = h;
		*dlo = 0;
		return;
	}
	lz = norm_u128(diff_hi, diff_lo, &l_nhi, &l_nlo);
	l_exp = 127 - lz;
	round_norm_sig(&l_exp, &l_nhi, &l_nlo, 53, -1022);
	l = pack_binary64(lsign, l_exp, l_nhi);
	if (is_zero_b64(l)) {
		*dhi = h;
		*dlo = 0;
		return;
	}
	two_sum_b64(h, l, dhi, dlo);
}

static bool split_b64_int_frac(unsigned long long d, bool *neg,
			       unsigned long long *utop,
			       unsigned long long *uhi, unsigned long long *ulo,
			       unsigned long long *frac_b64)
{
	int bexp = (int)((d >> 52) & 0x7ff);
	unsigned long long frac = d & ((1ULL << 52) - 1);
	unsigned long long sig;
	int exp;

	*neg = (d >> 63) != 0;
	if (bexp == 0x7ff)
		return false;
	if (bexp == 0) {
		*utop = 0;
		*uhi = 0;
		*ulo = 0;
		*frac_b64 = is_zero_b64(d) ? 0 : d;
		return true;
	}
	exp = bexp - 1023;
	if (exp < 0) {
		*utop = 0;
		*uhi = 0;
		*ulo = 0;
		*frac_b64 = d;
		return true;
	}
	if (exp > 128)
		return false;
	if (exp == 128) {
		if (frac)
			return false;
		*utop = 1;
		*uhi = 0;
		*ulo = 0;
		*frac_b64 = 0;
		return true;
	}
	*utop = 0;
	sig = (1ULL << 52) | frac;
	if (exp >= 52) {
		int sh = exp - 52;

		if (sh == 0) {
			*uhi = 0;
			*ulo = sig;
		} else if (sh < 64) {
			*uhi = sig >> (64 - sh);
			*ulo = sig << sh;
		} else {
			*uhi = sig << (sh - 64);
			*ulo = 0;
		}
		*frac_b64 = 0;
		return true;
	}
	{
		int frac_bits = 52 - exp;
		unsigned long long rem = sig & ((1ULL << frac_bits) - 1);

		*uhi = 0;
		*ulo = sig >> frac_bits;
		if (!rem) {
			*frac_b64 = 0;
		} else {
			int lz = __builtin_clzll(rem);

			*frac_b64 = pack_binary64(*neg ? (1ULL << 63) : 0ULL,
						 (63 - lz) - frac_bits,
						 rem << lz);
		}
		return true;
	}
}

static void add_s192(long long *stop, unsigned long long *shi,
		     unsigned long long *slo, long long atop,
		     unsigned long long ahi, unsigned long long alo)
{
	unsigned long long nlo = *slo + alo;
	unsigned long long c1 = nlo < *slo ? 1ULL : 0ULL;
	unsigned long long nhi = *shi + ahi + c1;
	long long c2 = (nhi < *shi || (c1 && nhi == *shi)) ? 1LL : 0LL;

	*slo = nlo;
	*shi = nhi;
	*stop += atop + c2;
}

static void add_mag_s192(long long *stop, unsigned long long *shi,
			 unsigned long long *slo, bool neg,
			 unsigned long long utop,
			 unsigned long long uhi, unsigned long long ulo)
{
	if (!neg) {
		add_s192(stop, shi, slo, (long long)utop, uhi, ulo);
	} else {
		unsigned long long nlo = 0ULL - ulo;
		unsigned long long nhi = 0ULL - uhi - (ulo != 0 ? 1ULL : 0ULL);
		long long ntop = -(long long)utop - ((uhi || ulo) ? 1LL : 0LL);

		add_s192(stop, shi, slo, ntop, nhi, nlo);
	}
}

/*
 * Convert the IBM double-double value (@dhi, @dlo) to an integer with @size
 * (1..128) bits by truncating toward zero and store the result in (@rhi, @rlo).
 */
bool ibm_dd_to_int128(unsigned long long dhi, unsigned long long dlo,
		      int size, bool is_unsigned,
		      unsigned long long *rhi, unsigned long long *rlo)
{
	bool neg1, neg2, neg;
	unsigned long long utop1, uhi1, ulo1, f1, utop2, uhi2, ulo2, f2;
	long long stop = 0;
	unsigned long long shi = 0, slo = 0;
	int carry = 0, rem_sign = 0;

	if (size <= 0 || size > 128 || is_nan_b64(dhi) || is_inf_b64(dhi))
		return false;
	if (!split_b64_int_frac(dhi, &neg1, &utop1, &uhi1, &ulo1, &f1))
		return false;
	if (!split_b64_int_frac(dlo, &neg2, &utop2, &uhi2, &ulo2, &f2))
		return false;
	add_mag_s192(&stop, &shi, &slo, neg1, utop1, uhi1, ulo1);
	add_mag_s192(&stop, &shi, &slo, neg2, utop2, uhi2, ulo2);

	if (is_zero_b64(f1)) {
		rem_sign = is_zero_b64(f2) ? 0 : ((f2 >> 63) ? -1 : 1);
	} else if (is_zero_b64(f2)) {
		rem_sign = (f1 >> 63) ? -1 : 1;
	} else if ((f1 ^ f2) & (1ULL << 63)) {
		int cmp = compare_b64(f1 & ~(1ULL << 63),
				      f2 & ~(1ULL << 63));

		if (cmp > 0)
			rem_sign = (f1 >> 63) ? -1 : 1;
		else if (cmp < 0)
			rem_sign = (f2 >> 63) ? -1 : 1;
	} else {
		unsigned long long a1 = f1 & ~(1ULL << 63);
		unsigned long long a2 = f2 & ~(1ULL << 63);
		int fsign = (f1 >> 63) ? -1 : 1;

		if (compare_b64(a1, a2) < 0) {
			unsigned long long t = a1;

			a1 = a2;
			a2 = t;
		}
		if (compare_b64(a1, 0x3fe0000000000000ULL) < 0) {
			rem_sign = fsign;
		} else {
			unsigned long long rem1 =
				sub_b64(0x3ff0000000000000ULL, a1);
			int cmp = compare_b64(a2, rem1);

			if (cmp < 0) {
				rem_sign = fsign;
			} else {
				carry = fsign;
				rem_sign = cmp == 0 ? 0 : fsign;
			}
		}
	}
	if (carry > 0)
		add_s192(&stop, &shi, &slo, 0, 0, 1);
	else if (carry < 0)
		add_s192(&stop, &shi, &slo, -1, ~0ULL, ~0ULL);
	if (stop || shi || slo) {
		if (stop >= 0 && rem_sign < 0)
			add_s192(&stop, &shi, &slo, -1, ~0ULL, ~0ULL);
		else if (stop < 0 && rem_sign > 0)
			add_s192(&stop, &shi, &slo, 0, 0, 1);
	}
	neg = stop < 0;
	if (neg) {
		unsigned long long nlo = 0ULL - slo;
		unsigned long long nhi = 0ULL - shi - (slo != 0 ? 1ULL : 0ULL);
		long long ntop = -stop - ((shi || slo) ? 1LL : 0LL);

		if (ntop != 0)
			return false;
		shi = nhi;
		slo = nlo;
	} else if (stop != 0) {
		return false;
	}
	return fit_mag_to_int128(neg, shi, slo, size, is_unsigned, rhi, rlo);
}

/*
 * Convert the IBM double-double value (@dhi, @dlo) to an integer with @size
 * (1..64) bits by truncating toward zero and store the result in *@val.
 */
bool ibm_dd_to_int64(unsigned long long dhi, unsigned long long dlo,
		     int size, bool is_unsigned, long long *val)
{
	unsigned long long rhi, rlo;

	if (size > 64 ||
	    !ibm_dd_to_int128(dhi, dlo, size, is_unsigned, &rhi, &rlo))
		return false;
	*val = (long long)rlo;
	return true;
}

static void ibm_dd_add(unsigned long long hi1, unsigned long long lo1,
		       unsigned long long hi2, unsigned long long lo2,
		       unsigned long long *hi, unsigned long long *lo)
{
	unsigned long long s1, s2, t1, t2;

	if (is_inf_b64(hi1) || is_inf_b64(hi2)) {
		if (is_inf_b64(hi1) && is_inf_b64(hi2) &&
		    ((hi1 ^ hi2) & (1ULL << 63))) {
			*hi = 0x7ff8000000000000ULL;
			*lo = 0;
		} else {
			*hi = is_inf_b64(hi1) ? hi1 : hi2;
			*lo = 0;
		}
		return;
	}
	if (is_zero_b64(hi1) && is_zero_b64(lo1) &&
	    is_zero_b64(hi2) && is_zero_b64(lo2)) {
		*hi = (hi1 & hi2) & (1ULL << 63);
		*lo = 0;
		return;
	}
	if (is_zero_b64(hi2) && is_zero_b64(lo2)) {
		*hi = hi1;
		*lo = is_zero_b64(lo1) ? 0 : lo1;
		return;
	}
	if (is_zero_b64(hi1) && is_zero_b64(lo1)) {
		*hi = hi2;
		*lo = is_zero_b64(lo2) ? 0 : lo2;
		return;
	}
	two_sum_b64(hi1, hi2, &s1, &s2);
	if (is_inf_b64(s1)) {
		*hi = s1;
		*lo = 0;
		return;
	}
	two_sum_b64(lo1, lo2, &t1, &t2);
	s2 = add_b64(s2, t1);
	two_sum_b64(s1, s2, &s1, &s2);
	if (is_inf_b64(s1)) {
		*hi = s1;
		*lo = 0;
		return;
	}
	s2 = add_b64(s2, t2);
	two_sum_b64(s1, s2, hi, lo);
	if (is_inf_b64(*hi) || (is_zero_b64(*hi) && is_zero_b64(*lo)))
		*lo = 0;
}

static void ibm_dd_mul(unsigned long long hi1, unsigned long long lo1,
		       unsigned long long hi2, unsigned long long lo2,
		       unsigned long long *hi, unsigned long long *lo)
{
	unsigned long long sign = (hi1 ^ hi2) & (1ULL << 63);
	unsigned long long h1, l1, h2, l2, p_hi, p_lo;
	unsigned long long p128_hi, p128_lo;
	unsigned long long c1_hi, c1_lo, c2_hi, c2_lo, c3_hi, c3_lo;
	unsigned long long t128_hi, t128_lo, t_hi, t_lo;

	if (is_inf_b64(hi1) || is_inf_b64(hi2)) {
		if (is_zero_b64(hi1) || is_zero_b64(hi2)) {
			*hi = 0x7ff8000000000000ULL;
			*lo = 0;
		} else {
			*hi = sign | 0x7ff0000000000000ULL;
			*lo = 0;
		}
		return;
	}
	if (is_zero_b64(hi1) || is_zero_b64(hi2)) {
		*hi = sign;
		*lo = 0;
		return;
	}
	binary64_to_binary128(hi1, &h1, &l1);
	binary64_to_binary128(hi2, &h2, &l2);
	mul_binary128(h1, l1, h2, l2, &p128_hi, &p128_lo);
	binary128_to_ibm_dd(p128_hi, p128_lo, &p_hi, &p_lo);
	if (is_zero_b64(lo1) && is_zero_b64(lo2)) {
		*hi = p_hi;
		*lo = p_lo;
		return;
	}
	binary64_to_binary128(lo1, &c1_hi, &c1_lo);
	binary64_to_binary128(lo2, &c2_hi, &c2_lo);
	mul_binary128(h1, l1, c2_hi, c2_lo, &t128_hi, &t128_lo);
	mul_binary128(c1_hi, c1_lo, h2, l2, &c3_hi, &c3_lo);
	add_binary128(t128_hi, t128_lo, c3_hi, c3_lo, &t128_hi, &t128_lo);
	mul_binary128(c1_hi, c1_lo, c2_hi, c2_lo, &c3_hi, &c3_lo);
	add_binary128(t128_hi, t128_lo, c3_hi, c3_lo, &t128_hi, &t128_lo);
	if (is_inf_b64(p_hi) || is_zero_b64(p_hi)) {
		int pexp;
		unsigned long long nh, nl;

		unpack_binary128(p128_hi, p128_lo, &pexp, &nh, &nl);
		if (is_inf_b64(p_hi) && pexp > 1024) {
			*hi = p_hi;
			*lo = 0;
			return;
		}
		if (is_zero_b64(p_hi) && pexp < -1076) {
			*hi = sign;
			*lo = 0;
			return;
		}
		add_binary128(p128_hi, p128_lo, t128_hi, t128_lo,
			      &p128_hi, &p128_lo);
		binary128_to_ibm_dd(p128_hi, p128_lo, hi, lo);
		if (is_zero_b64(*hi)) {
			*hi = sign;
			*lo = 0;
		}
		return;
	}
	binary128_to_ibm_dd(t128_hi, t128_lo, &t_hi, &t_lo);
	ibm_dd_add(p_hi, p_lo, t_hi, t_lo, hi, lo);
	if (is_zero_b64(*hi)) {
		*hi = sign;
		*lo = 0;
	}
}

static void ibm_dd_div(unsigned long long hi1, unsigned long long lo1,
		       unsigned long long hi2, unsigned long long lo2,
		       unsigned long long *hi, unsigned long long *lo)
{
	unsigned long long sign = (hi1 ^ hi2) & (1ULL << 63);
	unsigned long long h1, l1, h2, l2, q1_128_hi, q1_128_lo;
	unsigned long long l1_hi, l1_lo, r1_hi, r1_lo, b_hi, b_lo, t_hi, t_lo;
	unsigned long long q2_128_hi, q2_128_lo, q1, q2_hi, q2_lo;
	unsigned long long nh, nl;
	int exp;

	if (is_inf_b64(hi1)) {
		*hi = is_inf_b64(hi2) ? 0x7ff8000000000000ULL :
		      (sign | 0x7ff0000000000000ULL);
		*lo = 0;
		return;
	}
	if (is_inf_b64(hi2)) {
		*hi = sign;
		*lo = 0;
		return;
	}
	if (is_zero_b64(hi2)) {
		*hi = is_zero_b64(hi1) ? 0x7ff8000000000000ULL :
		      (sign | 0x7ff0000000000000ULL);
		*lo = 0;
		return;
	}
	if (is_zero_b64(hi1)) {
		*hi = sign;
		*lo = 0;
		return;
	}
	binary64_to_binary128(hi1, &h1, &l1);
	binary64_to_binary128(hi2, &h2, &l2);
	div_binary128(h1, l1, h2, l2, &q1_128_hi, &q1_128_lo);
	q1 = encode_binary64(q1_128_hi, q1_128_lo);
	if (is_inf_b64(q1)) {
		unpack_binary128(q1_128_hi, q1_128_lo, &exp, &nh, &nl);
		if (exp > 1024) {
			*hi = q1;
			*lo = 0;
			return;
		}
		round_norm_sig(&exp, &nh, &nl, 53, -1022);
		pack_binary128(sign, exp, nh, nl, &q1_128_hi, &q1_128_lo);
	} else if (is_zero_b64(q1)) {
		unpack_binary128(q1_128_hi, q1_128_lo, &exp, &nh, &nl);
		if (exp < -1076) {
			*hi = sign;
			*lo = 0;
			return;
		}
		q1_128_hi = sign;
		q1_128_lo = 0;
	} else {
		binary64_to_binary128(q1, &q1_128_hi, &q1_128_lo);
	}
	binary64_to_binary128(lo1, &l1_hi, &l1_lo);
	mul_binary128(q1_128_hi, q1_128_lo, h2, l2, &t_hi, &t_lo);
	add_binary128(h1, l1, t_hi ^ (1ULL << 63), t_lo, &r1_hi, &r1_lo);
	binary64_to_binary128(lo2, &t_hi, &t_lo);
	add_binary128(h2, l2, t_hi, t_lo, &b_hi, &b_lo);
	mul_binary128(q1_128_hi, q1_128_lo, t_hi, t_lo, &t_hi, &t_lo);
	add_binary128(r1_hi, r1_lo, t_hi ^ (1ULL << 63), t_lo, &r1_hi, &r1_lo);
	add_binary128(r1_hi, r1_lo, l1_hi, l1_lo, &r1_hi, &r1_lo);
	div_binary128(r1_hi, r1_lo, b_hi, b_lo, &q2_128_hi, &q2_128_lo);
	if (is_inf_b64(q1)) {
		add_binary128(q1_128_hi, q1_128_lo, q2_128_hi, q2_128_lo,
			      &r1_hi, &r1_lo);
		binary128_to_ibm_dd(r1_hi, r1_lo, hi, lo);
		return;
	}
	binary128_to_ibm_dd(q2_128_hi, q2_128_lo, &q2_hi, &q2_lo);
	ibm_dd_add(q1, 0, q2_hi, q2_lo, hi, lo);
	if (is_zero_b64(*hi)) {
		*hi = sign;
		*lo = 0;
	}
}

/*
 * Compute (@hi1, @lo1) @op (@hi2, @lo2) for the IBM double-double operands
 * and the operator @op ('+', '-', '*' or '/') and store the canonical IBM
 * double-double result in (*@hi, *@lo).
 */
bool ibm_dd_arith(int op, unsigned long long hi1, unsigned long long lo1,
		  unsigned long long hi2, unsigned long long lo2,
		  unsigned long long *hi, unsigned long long *lo)
{
	if (op != '+' && op != '-' && op != '*' && op != '/')
		return false;
	if (is_nan_b64(hi1) || is_nan_b64(hi2)) {
		if (is_nan_b64(hi1))
			*hi = hi1 | 0x0008000000000000ULL;
		else
			*hi = hi2 | 0x0008000000000000ULL;
		*lo = 0;
		return true;
	}
	switch (op) {
	case '+':
		ibm_dd_add(hi1, lo1, hi2, lo2, hi, lo);
		break;
	case '-':
		negate_ibm_dd(&hi2, &lo2);
		ibm_dd_add(hi1, lo1, hi2, lo2, hi, lo);
		break;
	case '*':
		ibm_dd_mul(hi1, lo1, hi2, lo2, hi, lo);
		break;
	case '/':
		ibm_dd_div(hi1, lo1, hi2, lo2, hi, lo);
		break;
	}
	return true;
}

/*
 * Compare two IBM double-double values (@hi1, @lo1) and (@hi2, @lo2).
 * If either operand is NaN, set *@unordered to true and return 0.
 * Otherwise set *@unordered to false and return -1, 0, or 1.
 */
int compare_ibm_dd(unsigned long long hi1, unsigned long long lo1,
		   unsigned long long hi2, unsigned long long lo2,
		   bool *unordered)
{
	int cmp;

	if (is_nan_b64(hi1) || is_nan_b64(hi2)) {
		*unordered = true;
		return 0;
	}
	*unordered = false;
	if (is_zero_b64(hi1) && !is_zero_b64(lo1))
		two_sum_b64(hi1, lo1, &hi1, &lo1);
	if (is_zero_b64(hi2) && !is_zero_b64(lo2))
		two_sum_b64(hi2, lo2, &hi2, &lo2);
	if (is_inf_b64(hi1) || is_inf_b64(hi2))
		return compare_b64(hi1, hi2);
	if (is_zero_b64(hi1) && is_zero_b64(hi2))
		return 0;
	cmp = compare_b64(hi1, hi2);
	if (cmp == 0)
		return compare_b64(lo1, lo2);
	if (((hi1 ^ hi2) & (1ULL << 63)) == 0) {
		int e1 = (int)((hi1 >> 52) & 0x7ff);
		int e2 = (int)((hi2 >> 52) & 0x7ff);

		if (e1 - e2 >= -1 && e1 - e2 <= 1) {
			unsigned long long dhi, dlo;

			ibm_dd_arith('-', hi1, lo1, hi2, lo2, &dhi, &dlo);
			if (is_zero_b64(dhi))
				return 0;
			return (dhi >> 63) ? -1 : 1;
		}
	}
	return cmp;
}

long double decode_ibm_dd_ld(unsigned long long dhi, unsigned long long dlo)
{
	unsigned long long h128_hi, h128_lo, l128_hi, l128_lo, bhi, blo;

	if (is_nan_b64(dhi))
		return (dhi >> 63) ? -NAN : NAN;
	if (is_inf_b64(dhi))
		return (dhi >> 63) ? -INFINITY : INFINITY;
	if (is_zero_b64(dhi) && is_zero_b64(dlo))
		return (dhi >> 63) ? -0.0L : 0.0L;
	binary64_to_binary128(dhi, &h128_hi, &h128_lo);
	if (is_zero_b64(dlo))
		return decode_binary128_ld(h128_hi, h128_lo);
	binary64_to_binary128(dlo, &l128_hi, &l128_lo);
	add_binary128_prec(h128_hi, h128_lo, l128_hi, l128_lo,
			   LDBL_MANT_DIG, LDBL_MIN_EXP - 1, LDBL_MAX_EXP - 1,
			   &bhi, &blo);
	return decode_binary128_ld(bhi, blo);
}

/*
 * Return whether the IBM double-double value (@dhi, @dlo) is exactly
 * representable in the floating-point format of @ctype (or is NaN).
 */
bool ibm_dd_exact_in_float(unsigned long long dhi, unsigned long long dlo,
			   struct symbol *ctype)
{
	int prec, min_exp, max_exp;
	unsigned long long chi, clo, h128_hi, h128_lo, l128_hi, l128_lo;
	unsigned long long bhi, blo, rhi, rlo;
	bool unord;

	if (is_ibm_double_double_type(ctype))
		return true;
	if (!float_format_params(ctype, &prec, &min_exp, &max_exp))
		return false;
	if (is_nan_b64(dhi))
		return true;
	if (is_inf_b64(dhi))
		return true;
	if (is_zero_b64(dhi)) {
		chi = dlo;
		clo = 0;
	} else if (is_zero_b64(dlo)) {
		chi = dhi;
		clo = 0;
	} else {
		two_sum_b64(dhi, dlo, &chi, &clo);
		if (is_inf_b64(chi)) {
			chi = dhi;
			clo = dlo;
		}
	}
	binary64_to_binary128(chi, &h128_hi, &h128_lo);
	if (is_zero_b64(clo))
		return binary128_exact_in_float(h128_hi, h128_lo, ctype);
	binary64_to_binary128(clo, &l128_hi, &l128_lo);
	add_binary128(h128_hi, h128_lo, l128_hi, l128_lo, &bhi, &blo);
	add_binary128(bhi, blo, h128_hi ^ (1ULL << 63), h128_lo, &rhi, &rlo);
	if (compare_binary128(rhi, rlo, l128_hi, l128_lo, &unord) != 0 ||
	    unord)
		return false;
	return binary128_exact_in_float(bhi, blo, ctype);
}
