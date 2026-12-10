#define __force __attribute__((force))

typedef unsigned long long __attribute__((bitwise)) be64;
typedef unsigned int __attribute__((bitwise)) be32;
typedef unsigned short __attribute__((bitwise)) be16;
typedef signed int __attribute__((bitwise)) sbe32;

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

static void test_bad_narrow_and_signed(sbe32 sx)
{
	be64 bad_u32 = ~0U;
	be32 bad_u16 = (unsigned short)~0;
	be32 bad_c16 = (be16)~0;
	be32 bad_f16 = (__force be16)~0;
	int bad_ord = (sx > 0);

	(void)bad_u32;
	(void)bad_u16;
	(void)bad_c16;
	(void)bad_f16;
	(void)bad_ord;
}

typedef unsigned char __attribute__((bitwise)) be8;
typedef signed char __attribute__((bitwise)) sbe8;
typedef signed short __attribute__((bitwise)) sbe16;
typedef _Bool __attribute__((bitwise)) bw_bool;
typedef unsigned _BitInt(8) __attribute__((bitwise)) bw_ubi8;
typedef unsigned _BitInt(8) my_u8;
typedef my_u8 __attribute__((bitwise)) bw_my_u8;

static void test_bitint_tilde(bw_ubi8 x, bw_my_u8 y)
{
	_Static_assert(sizeof(~x) == 1, "sizeof(~bw_ubi8)");
	_Static_assert(sizeof(~y) == 1, "sizeof(~bw_my_u8)");
	if ((~x) < 0)
		__context__(1);
	if ((~y) < 0)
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

	res += (x < 0);
	res += (y < 0);
	res += ((~((be16)0)) < 0U);
	res += ((~((sbe16)0)) < 0U);
	return res;
}

/*
 * check-name: bitwise-all-bits-and-casts
 * check-command: sparse -Wbitwise $file
 *
 * check-error-start
bitwise-all-bits-and-casts.c:136:26: warning: restricted be16 degrades to integer
bitwise-all-bits-and-casts.c:137:26: warning: restricted be16 degrades to integer
bitwise-all-bits-and-casts.c:140:26: warning: restricted bw_bool degrades to integer
bitwise-all-bits-and-casts.c:141:26: warning: restricted bw_bool degrades to integer
bitwise-all-bits-and-casts.c:68:24: warning: incorrect type in initializer (different base types)
bitwise-all-bits-and-casts.c:68:24:    expected restricted be64 [usertype] bad_u32
bitwise-all-bits-and-casts.c:68:24:    got unsigned int
bitwise-all-bits-and-casts.c:69:25: warning: incorrect type in initializer (different base types)
bitwise-all-bits-and-casts.c:69:25:    expected restricted be32 [usertype] bad_u16
bitwise-all-bits-and-casts.c:69:25:    got unsigned short
bitwise-all-bits-and-casts.c:70:25: warning: incorrect type in initializer (different base types)
bitwise-all-bits-and-casts.c:70:25:    expected restricted be32 [usertype] bad_c16
bitwise-all-bits-and-casts.c:70:25:    got restricted be16 [usertype]
bitwise-all-bits-and-casts.c:71:25: warning: incorrect type in initializer (different base types)
bitwise-all-bits-and-casts.c:71:25:    expected restricted be32 [usertype] bad_f16
bitwise-all-bits-and-casts.c:71:25:    got restricted be16 [usertype]
bitwise-all-bits-and-casts.c:72:24: warning: restricted sbe32 degrades to integer
bitwise-all-bits-and-casts.c:160:17: warning: restricted be16 degrades to integer
bitwise-all-bits-and-casts.c:161:17: warning: restricted sbe16 degrades to integer
bitwise-all-bits-and-casts.c:162:18: warning: restricted be16 degrades to integer
bitwise-all-bits-and-casts.c:163:18: warning: restricted sbe16 degrades to integer
 * check-error-end
 */
