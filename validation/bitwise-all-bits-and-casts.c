#define __force __attribute__((force))

typedef unsigned long long __attribute__((bitwise)) be64;
typedef unsigned int __attribute__((bitwise)) be32;
typedef unsigned short __attribute__((bitwise)) be16;
typedef signed int __attribute__((bitwise)) sbe32;
typedef signed long long __attribute__((bitwise)) sbe64;

static be32 test_all_bits(void)
{
	be32 a = ~0;
	be32 b = ~0U;
	be32 c = -1;
	be32 d = 0;
	be32 e = +0;
	be32 f = -0;
	be32 g = (be32)0;
	be32 h = (__force be32)0;
	be32 i = (be32)~0;
	be32 j = (__force be32)~0;

	return a | b | c | d | e | f | g | h | i | j;
}

static be64 test_all_bits_64(void)
{
	be64 a = ~0;
	be64 b = ~0ULL;
	be64 c = -1;
	be64 d = (be64)0;
	be64 e = (__force be64)0;
	be64 f = (be64)~0;
	be64 g = (__force be64)~0;

	return a | b | c | d | e | f | g;
}

static be16 test_cross_cast_zero(void)
{
	be16 k = (be32)0;
	be16 l = (__force be32)0;
	be16 m = (be32)~0;
	be16 n = (__force be32)~0;
	be16 o = (unsigned short)~0;

	return k | l | m | n | o;
}

static int test_ordered_compare(be32 x, be16 y)
{
	int res = 0;
	if (x > 0)
		res++;
	if (x <= 0)
		res++;
	if (0 < x)
		res++;
	if (0 >= x)
		res++;
	if (x < ~0)
		res++;
	if (y <= 0xffff)
		res++;
	return res;
}

static int test_signed_constant_compare(void)
{
	int res = 0;
	if ((sbe32)-1 < (sbe32)0)
		res++;
	if ((sbe64)0 >= (sbe64)~0)
		res++;
	if ((__force sbe64)1 > (sbe64)-1)
		res++;
	return res;
}

#define is_signed_type(type) (((type)(-1)) < (__force type)1)

static int test_is_signed_type(void)
{
	_Static_assert(!is_signed_type(be16), "be16");
	_Static_assert(!is_signed_type(be32), "be32");
	_Static_assert(!is_signed_type(be64), "be64");
	_Static_assert(is_signed_type(sbe32), "sbe32");
	_Static_assert(is_signed_type(sbe64), "sbe64");

	return is_signed_type(be64) + is_signed_type(sbe64);
}

static void test_bad_narrow_and_signed(sbe32 sx, sbe32 sy, sbe64 sz)
{
	be64 bad_u32 = ~0U;
	be32 bad_u16 = (unsigned short)~0;
	be32 bad_c16 = (be16)~0;
	be32 bad_f16 = (__force be16)~0;
	int bad_ord = (sx > sy);
	int bad_val = (sx > 1);
	int bad_gt0 = (sx > 0);
	int bad_lt0 = (0 < sx);
	int bad_m1 = (sx < -1);
	int bad_ge0 = (sz >= 0);
	int bad_not0 = (sz < ~0);
	int bad_cst = ((sbe32)1 < (sbe32)2);

	(void)bad_u32;
	(void)bad_u16;
	(void)bad_c16;
	(void)bad_f16;
	(void)bad_ord;
	(void)bad_val;
	(void)bad_gt0;
	(void)bad_lt0;
	(void)bad_m1;
	(void)bad_ge0;
	(void)bad_not0;
	(void)bad_cst;
}

enum bw_enum_u { BW_E0 = 0, BW_E1 = 1 };
enum bw_enum_s { BW_SM1 = -1, BW_S0 = 0 };
typedef enum bw_enum_u __attribute__((bitwise)) ebw_u;
typedef enum bw_enum_s __attribute__((bitwise)) ebw_s;
typedef unsigned __int128 __attribute__((bitwise)) be128;
typedef signed __int128 __attribute__((bitwise)) sbe128;

static int test_enum_and_128_bitwise(sbe128 s128_arg)
{
	be128 u128 = -1;
	be128 u128_not0 = ~0;
	sbe128 s128 = -1;
	be128 bad_u64 = ~0ULL;
	int bad_s128_lt0 = (s128_arg < 0);
	int res = 0;

	_Static_assert(!is_signed_type(ebw_u), "ebw_u");
	_Static_assert(is_signed_type(ebw_s), "ebw_s");
	_Static_assert(is_signed_type(sbe128), "sbe128");

	if ((sbe128)-1 < (sbe128)0)
		res++;
	if ((sbe128)0 >= (sbe128)~0)
		res++;
	if ((__force sbe128)1 > (sbe128)-1)
		res++;

	(void)bad_u64;
	(void)bad_s128_lt0;
	return res + is_signed_type(ebw_u) + is_signed_type(ebw_s) +
	       is_signed_type(be128) + is_signed_type(sbe128) +
	       (u128 == 0) + (u128_not0 == 0) + (s128 == 0);
}

static signed int typeof_s32_var;
static unsigned int typeof_u32_var;
static unsigned _BitInt(24) typeof_ubi24_var;
static signed _BitInt(24) typeof_sbi24_var;
static unsigned _BitInt(65) typeof_ubi65_var;

typedef typeof(typeof_s32_var) t_s32;
typedef typeof(typeof_u32_var) t_u32;
typedef typeof(typeof_ubi24_var) t_ubi24;
typedef typeof(typeof_sbi24_var) t_sbi24;
typedef typeof(typeof_ubi65_var) t_ubi65;

_Static_assert(sizeof(t_s32) == 4, "force examine t_s32");
_Static_assert(sizeof(t_u32) == 4, "force examine t_u32");
_Static_assert(sizeof(t_ubi24) == 4, "force examine t_ubi24");
_Static_assert(sizeof(t_sbi24) == 4, "force examine t_sbi24");
_Static_assert(sizeof(t_ubi65) == 16, "force examine t_ubi65");

typedef t_s32 __attribute__((bitwise)) bw_t_s32;
typedef t_u32 __attribute__((bitwise)) bw_t_u32;
typedef typeof(signed int) __attribute__((bitwise)) bw_typeof_s32;
typedef t_ubi24 __attribute__((bitwise)) bw_t_ubi24;
typedef t_sbi24 __attribute__((bitwise)) bw_t_sbi24;
typedef t_ubi65 __attribute__((bitwise)) bw_t_ubi65;

static int test_typeof_and_bitint_bitwise(void)
{
	bw_t_s32 ts = -1;
	bw_t_u32 tu = ~0U;
	bw_typeof_s32 ts2 = -1;
	bw_t_ubi24 u24 = 0xffffff;
	bw_t_sbi24 s24 = -1;
	bw_t_ubi65 u65 = 0x1ffffffffffffffffuwb;
	bw_t_ubi65 u65_cast = (unsigned _BitInt(65))-1;
	bw_t_ubi24 bad_u24 = 0xffff;

	_Static_assert(is_signed_type(bw_t_s32), "bw_t_s32");
	_Static_assert(!is_signed_type(bw_t_u32), "bw_t_u32");
	_Static_assert(is_signed_type(bw_typeof_s32), "bw_typeof_s32");
	_Static_assert(!is_signed_type(bw_t_ubi24), "bw_t_ubi24");
	_Static_assert(is_signed_type(bw_t_sbi24), "bw_t_sbi24");

	(void)bad_u24;
	return is_signed_type(bw_t_ubi65) +
	       (ts == 0) + (tu == 0) + (ts2 == 0) + (u24 == 0) + (s24 == 0) +
	       (~u24 == 0xffffffU) + (u65 == 0) + (u65_cast == 0) +
	       ((bw_t_s32)-1 < (bw_t_s32)0) + ((bw_t_sbi24)-1 < (bw_t_sbi24)0);
}

static int test_signed_constant_byte_order(void)
{
	/* 0x80 is positive in one byte order and negative in the other. */
	return (__force sbe32)0x80 < 0;
}

static int test_signed_constant_casts(void)
{
	/*
	 * The sign depends on the byte order after the intermediate casts
	 * have been applied.
	 */
	return ((__force sbe32)(unsigned char)0xffffff80 < 0) +
	       ((__force sbe64)(unsigned int)-1 < 0) +
	       ((__force sbe64)(int)0x80000000 < 0) +
	       ((__force sbe128)-0x10000000000000000wb < 0);
}

static int test_signed_constant_casts_ok(void)
{
	/* The sign does not depend on the byte order. */
	return ((__force sbe32)(signed char)0x80 < 0) +
	       ((__force sbe64)(int)-128 < 0) +
	       ((__force sbe128)-0x10000000000000080wb < 0);
}

typedef signed char __attribute__((bitwise)) sbe8;
typedef signed short __attribute__((bitwise)) sbe16;

static void test_signed_unrestricted_compare(void)
{
	/*
	 * Signed 0 and -1 (or ~0) preserve C's usual arithmetic conversions
	 * when compared with a signed bitwise constant.
	 */
	_Static_assert(((sbe32)-1 < 0) == 1, "sbe32 -1 < 0");
	_Static_assert(((sbe32)0 > -1) == 1, "sbe32 0 > -1");
	_Static_assert(((sbe32)0 > ~0) == 1, "sbe32 0 > ~0");
	_Static_assert(((sbe64)0 > -1LL) == 1, "sbe64 0 > -1LL");
	_Static_assert(((sbe16)0 > -1) == 1, "sbe16 0 > -1");
	_Static_assert(((sbe128)0 > (__int128)-1) == 1, "sbe128 0 > (__int128)-1");
	_Static_assert((0 > (sbe32)-1) == 1, "0 > sbe32 -1");
	_Static_assert((-1 < (sbe32)0) == 1, "-1 < sbe32 0");

	/*
	 * Unsigned or wider positive non-restricted constants must still warn
	 * on signed bitwise ordered comparisons while evaluating under C's
	 * usual arithmetic conversions.
	 */
	_Static_assert(((sbe32)0 < ~0U) == 1, "sbe32 0 < ~0U");
	_Static_assert((~0U > (sbe32)0) == 1, "~0U > sbe32 0");
	_Static_assert(((sbe16)0 < 0xffff) == 1, "sbe16 0 < 0xffff");
	_Static_assert(((__force sbe32)1 < 0xffffffffU) == 1, "sbe32 1 < 0xffffffffU");
	_Static_assert(((__force sbe16)0x0100 < 0xffff) == 1, "sbe16 0x0100 < 0xffff");
	_Static_assert(((sbe64)0 < ~0ULL) == 1, "sbe64 0 < ~0ULL");
	_Static_assert(((sbe8)0 < 0xff) == 1, "sbe8 0 < 0xff");
	_Static_assert(((sbe32)-1 < 0U) == 0, "sbe32 -1 < 0U");
	_Static_assert((0U > (sbe32)-1) == 0, "0U > sbe32 -1");
	_Static_assert(((sbe16)-1 < 0U) == 0, "sbe16 -1 < 0U");
	_Static_assert(((__force sbe32)-5 < 0U) == 0, "sbe32 -5 < 0U");
	_Static_assert(((sbe64)-1 < 0ULL) == 0, "sbe64 -1 < 0ULL");
	(void)((sbe128)-1 < (unsigned __int128)0);
	(void)((sbe128)0 < (unsigned __int128)-1);
}

typedef unsigned char __attribute__((bitwise)) be8;
typedef _Bool __attribute__((bitwise)) bw_bool;
typedef unsigned _BitInt(8) __attribute__((bitwise)) bw_ubi8;
typedef unsigned _BitInt(8) my_u8;
typedef my_u8 __attribute__((bitwise)) bw_my_u8;

static void test_bitint_tilde(bw_ubi8 x, bw_my_u8 y)
{
	bw_ubi8 z = 0;

	_Static_assert(sizeof(~x) == 1, "sizeof(~bw_ubi8)");
	_Static_assert(sizeof(~y) == 1, "sizeof(~bw_my_u8)");
	if ((~x) < 0)
		__context__(1);
	if ((~y) < 0)
		__context__(1);
	if (!((~z) == 255))
		__context__(1);
}

static void test_compare_usual_conversions(void)
{
	/*
	 * Bitwise comparisons must convert operands according to C's usual
	 * arithmetic conversions on the underlying integer types rather than
	 * casting wider operands down to the restricted type.
	 */
	_Static_assert(((be8)0 < -1) == 0, "be8 0 < -1");
	_Static_assert(((be8)~0 == -1) == 0, "be8 ~0 == -1");
	_Static_assert(((be16)0 < -1) == 0, "be16 0 < -1");
	_Static_assert(((be16)0 < ~0) == 0, "be16 0 < ~0");
	_Static_assert(((be16)0 > -1) == 1, "be16 0 > -1");
	_Static_assert(((be16)0xffff == -1) == 0, "be16 0xffff == -1");
	_Static_assert(((be16)~0 == -1) == 0, "be16 ~0 == -1");
	_Static_assert(((be16)~0 == ~0) == 0, "be16 ~0 == ~0");
	_Static_assert(((be16)~0 != ~0) == 1, "be16 ~0 != ~0");
	_Static_assert(((be16)0 < ~0U) == 1, "be16 0 < ~0U");
	_Static_assert(((be16)~0 < ~0U) == 1, "be16 ~0 < ~0U");
	_Static_assert(((be16)~0 == ~0U) == 0, "be16 ~0 == ~0U");
	_Static_assert(((be16)~0 == 0xffff) == 1, "be16 ~0 == 0xffff");
	_Static_assert(((be16)0 < 0xffff) == 1, "be16 0 < 0xffff");
	_Static_assert(((be16)~0 <= 0xffff) == 1, "be16 ~0 <= 0xffff");
	_Static_assert(((be32)0 < -1) == 1, "be32 0 < -1");
	_Static_assert(((be32)~0 == -1) == 1, "be32 ~0 == -1");
	_Static_assert(((be32)~0 == ~0U) == 1, "be32 ~0 == ~0U");
	_Static_assert(((be32)0 < -1LL) == 0, "be32 0 < -1LL");
	_Static_assert(((be32)~0 == -1LL) == 0, "be32 ~0 == -1LL");
	_Static_assert(((be32)~0 < ~0ULL) == 1, "be32 ~0 < ~0ULL");
	_Static_assert(((be32)~0 == ~0ULL) == 0, "be32 ~0 == ~0ULL");
	_Static_assert(((be64)0 < -1) == 1, "be64 0 < -1");
	_Static_assert(((be64)~0 == -1) == 1, "be64 ~0 == -1");
	_Static_assert(((be64)~0 == ~0ULL) == 1, "be64 ~0 == ~0ULL");
	_Static_assert(((sbe8)-1 == 0xff) == 0, "sbe8 -1 == 0xff");
	_Static_assert(((sbe16)-1 == 0xffff) == 0, "sbe16 -1 == 0xffff");
	_Static_assert(((bw_bool)0 < -1) == 0, "bw_bool 0 < -1");
	_Static_assert(((bw_ubi8)0 < -1) == 0, "bw_ubi8 0 < -1");
	_Static_assert(((bw_ubi8)~0 == -1) == 0, "bw_ubi8 ~0 == -1");
	_Static_assert(((~((be16)0)) < 0) == 1, "~be16(0) < 0");
	_Static_assert(((~((be16)0)) < 0LL) == 1, "~be16(0) < 0LL");
	_Static_assert(((~((be16)0)) == -1) == 1, "~be16(0) == -1");
	_Static_assert(((~((be16)0)) == -1LL) == 1, "~be16(0) == -1LL");
	_Static_assert(((~((bw_bool)0)) < 0) == 1, "~bw_bool(0) < 0");
	_Static_assert(((~((bw_bool)0)) < 0LL) == 1, "~bw_bool(0) < 0LL");
	_Static_assert(((~((bw_ubi8)0)) < 0) == 0, "~bw_ubi8(0) < 0");
	_Static_assert(((~((bw_ubi8)0)) == 255) == 1, "~bw_ubi8(0) == 255");
}

typedef typeof(~((be16)0)) fouled_be16;
typedef typeof(~((sbe16)0)) fouled_sbe16;

static be64 test_fouled_sign_extend(void)
{
	be64 a = (fouled_be16)-1;
	be64 b = (fouled_sbe16)-1;

	return a | b;
}

static int test_fouled_ordered(fouled_be16 x, fouled_sbe16 y)
{
	int res = 0;

	_Static_assert(((~((sbe16)0)) < 0) == 1, "~sbe16(0) < 0");
	_Static_assert((((__force fouled_be16)-1) < 0) == 1, "fouled_be16 -1 < 0");
	_Static_assert((((__force fouled_be16)0) < 0) == 0, "fouled_be16 0 < 0");
	_Static_assert(((~((be8)~0)) < 0) == 1, "~be8(~0) < 0");
	_Static_assert(((~((be16)~0)) < 0) == 1, "~be16(~0) < 0");
	_Static_assert(((~((__force be8)0x80)) < 0) == 1, "~be8(0x80) < 0");
	_Static_assert(((~((__force be16)0x0080)) < 0) == 1, "~be16(0x0080) < 0");
	_Static_assert(((~((__force be16)0x0080)) < -1) == 1, "~be16(0x0080) < -1");
	_Static_assert(((~((__force be16)0x8000)) < 0) == 1, "~be16(0x8000) < 0");
	_Static_assert(((~~((be16)~0)) < 0) == 0, "~~be16(~0) < 0");
	_Static_assert(((~((__force sbe8)0x80)) < 0) == 0, "~sbe8(0x80) < 0");
	_Static_assert(((~((__force sbe16)0x8080)) < 0) == 0, "~sbe16(0x8080) < 0");
	_Static_assert((((__force sbe32)(_Bool)0) < 0) == 0, "sbe32 (_Bool)0 < 0");
	_Static_assert((((__force sbe32)(_Bool)1) < 0) == 0, "sbe32 (_Bool)1 < 0");
	_Static_assert((((__force sbe32)(_Bool)0x80) < 0) == 0, "sbe32 (_Bool)0x80 < 0");
	res += (x < 0);
	res += (y < 0);
	res += ((~((be16)0)) < 0U);
	res += ((~((sbe16)0)) < 0U);
	res += (((__force fouled_be16)0x80) < 0);
	res += (((__force fouled_be16)0x80000000) < 0);
	res += (((__force fouled_sbe16)0x80) < 0);
	res += ((~((__force sbe16)0x0080)) < 0);
	res += ((~((__force sbe16)0x8000)) < 0);
	res += ((~((__force fouled_be16)0x80)) < 0);
	return res;
}

/*
 * check-name: bitwise-all-bits-and-casts
 * check-command: sparse -Wbitwise $file
 *
 * check-error-start
bitwise-all-bits-and-casts.c:253:26: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:254:32: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:255:26: warning: restricted sbe16 degrades to integer
bitwise-all-bits-and-casts.c:256:26: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:257:26: warning: restricted sbe16 degrades to integer
bitwise-all-bits-and-casts.c:258:26: warning: restricted sbe64 degrades to integer
bitwise-all-bits-and-casts.c:259:26: warning: restricted sbe8 degrades to integer
bitwise-all-bits-and-casts.c:260:26: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:261:31: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:262:26: warning: restricted sbe16 degrades to integer
bitwise-all-bits-and-casts.c:263:26: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:264:26: warning: restricted sbe64 degrades to integer
bitwise-all-bits-and-casts.c:94:24: warning: incorrect type in initializer (different base types)
bitwise-all-bits-and-casts.c:94:24:    expected restricted be64 [usertype] bad_u32
bitwise-all-bits-and-casts.c:94:24:    got unsigned int
bitwise-all-bits-and-casts.c:95:25: warning: incorrect type in initializer (different base types)
bitwise-all-bits-and-casts.c:95:25:    expected restricted be32 [usertype] bad_u16
bitwise-all-bits-and-casts.c:95:25:    got unsigned short
bitwise-all-bits-and-casts.c:96:25: warning: incorrect type in initializer (different base types)
bitwise-all-bits-and-casts.c:96:25:    expected restricted be32 [usertype] bad_c16
bitwise-all-bits-and-casts.c:96:25:    got restricted be16 [usertype]
bitwise-all-bits-and-casts.c:97:25: warning: incorrect type in initializer (different base types)
bitwise-all-bits-and-casts.c:97:25:    expected restricted be32 [usertype] bad_f16
bitwise-all-bits-and-casts.c:97:25:    got restricted be16 [usertype]
bitwise-all-bits-and-casts.c:98:24: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:98:29: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:99:24: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:100:24: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:101:28: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:102:23: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:103:24: warning: restricted sbe64 degrades to integer
bitwise-all-bits-and-casts.c:104:25: warning: restricted sbe64 degrades to integer
bitwise-all-bits-and-casts.c:105:25: warning: cast to restricted sbe32
bitwise-all-bits-and-casts.c:105:36: warning: cast to restricted sbe32
bitwise-all-bits-and-casts.c:105:25: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:105:36: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:133:25: warning: incorrect type in initializer (different base types)
bitwise-all-bits-and-casts.c:133:25:    expected restricted be128 [usertype] bad_u64
bitwise-all-bits-and-casts.c:133:25:    got unsigned long long
bitwise-all-bits-and-casts.c:134:29: warning: restricted sbe128 degrades to integer
bitwise-all-bits-and-casts.c:189:30: warning: incorrect type in initializer (different base types)
bitwise-all-bits-and-casts.c:189:30:    expected restricted bw_t_ubi24 [usertype] bad_u24
bitwise-all-bits-and-casts.c:189:30:    got int
bitwise-all-bits-and-casts.c:207:17: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:216:18: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:217:18: warning: restricted sbe64 degrades to integer
bitwise-all-bits-and-casts.c:218:18: warning: restricted sbe64 degrades to integer
bitwise-all-bits-and-casts.c:219:18: warning: restricted sbe128 degrades to integer
bitwise-all-bits-and-casts.c:265:17: warning: restricted sbe128 degrades to integer
bitwise-all-bits-and-casts.c:266:17: warning: restricted sbe128 degrades to integer
bitwise-all-bits-and-casts.c:366:17: warning: restricted be16 degrades to integer
bitwise-all-bits-and-casts.c:367:17: warning: restricted sbe16 degrades to integer
bitwise-all-bits-and-casts.c:368:18: warning: restricted be16 degrades to integer
bitwise-all-bits-and-casts.c:369:18: warning: restricted sbe16 degrades to integer
bitwise-all-bits-and-casts.c:370:19: warning: restricted be16 degrades to integer
bitwise-all-bits-and-casts.c:371:19: warning: restricted be16 degrades to integer
bitwise-all-bits-and-casts.c:372:19: warning: restricted sbe16 degrades to integer
bitwise-all-bits-and-casts.c:373:18: warning: restricted sbe16 degrades to integer
bitwise-all-bits-and-casts.c:374:18: warning: restricted sbe16 degrades to integer
bitwise-all-bits-and-casts.c:375:18: warning: restricted be16 degrades to integer
 * check-error-end
 */
