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
