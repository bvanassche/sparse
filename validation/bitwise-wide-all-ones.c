#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;
typedef unsigned short __bitwise be16;
typedef unsigned _BitInt(16) __bitwise bbi16;
typedef typeof(~((be16)0)) fouled_be16;

void test(be32 a32, be16 a16, bbi16 b16, unsigned long long ull)
{
	be16 x1 = a16 & (unsigned _BitInt(16))-1;
	be16 x2 = a16 & (_BitInt(16))-1;
	be16 u1 = a16 | (_BitInt(16))-1;
	be32 y = a32 & -1LL;
	be32 bad_or = a32 | -1LL;
	bbi16 z = b16 & ~0;
	bbi16 bad_bor = b16 | ~0;
	bbi16 bad_bxor = b16 ^ ~0;
	fouled_be16 f_u = ~a16 | 0U;
	fouled_be16 f_ull = ~a16 | 0ULL;
	fouled_be16 f_ll = ~a16 | 0LL;
	be32 bad1 = a32 & ull;

	_Static_assert(__builtin_types_compatible_p(typeof(a16 | (_BitInt(16))-1),
						    fouled_be16),
		       "be16 | _BitInt(16) -1 promotes to fouled be16");

	(void)x1;
	(void)x2;
	(void)u1;
	(void)y;
	(void)bad_or;
	(void)z;
	(void)bad_bor;
	(void)bad_bxor;
	(void)f_u;
	(void)f_ull;
	(void)f_ll;
	(void)bad1;
}

/*
 * check-name: bitwise-wide-all-ones
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-wide-all-ones.c:13:23: warning: restricted be32 degrades to integer
bitwise-wide-all-ones.c:13:27: warning: incorrect type in initializer (different base types)
bitwise-wide-all-ones.c:13:27:    expected restricted be32 [usertype] bad_or
bitwise-wide-all-ones.c:13:27:    got long long
bitwise-wide-all-ones.c:15:25: warning: restricted bbi16 degrades to integer
bitwise-wide-all-ones.c:15:29: warning: incorrect type in initializer (different base types)
bitwise-wide-all-ones.c:15:29:    expected restricted bbi16 [usertype] bad_bor
bitwise-wide-all-ones.c:15:29:    got int
bitwise-wide-all-ones.c:16:26: warning: restricted bbi16 degrades to integer
bitwise-wide-all-ones.c:16:30: warning: incorrect type in initializer (different base types)
bitwise-wide-all-ones.c:16:30:    expected restricted bbi16 [usertype] bad_bxor
bitwise-wide-all-ones.c:16:30:    got int
bitwise-wide-all-ones.c:17:27: warning: restricted be16 degrades to integer
bitwise-wide-all-ones.c:17:32: warning: incorrect type in initializer (different base types)
bitwise-wide-all-ones.c:17:32:    expected fouled restricted be16 [signed] [usertype] f_u
bitwise-wide-all-ones.c:17:32:    got unsigned int
bitwise-wide-all-ones.c:18:29: warning: restricted be16 degrades to integer
bitwise-wide-all-ones.c:18:34: warning: incorrect type in initializer (different base types)
bitwise-wide-all-ones.c:18:34:    expected fouled restricted be16 [signed] [usertype] f_ull
bitwise-wide-all-ones.c:18:34:    got unsigned long long
bitwise-wide-all-ones.c:19:28: warning: restricted be16 degrades to integer
bitwise-wide-all-ones.c:19:33: warning: incorrect type in initializer (different base types)
bitwise-wide-all-ones.c:19:33:    expected fouled restricted be16 [signed] [usertype] f_ll
bitwise-wide-all-ones.c:19:33:    got long long
bitwise-wide-all-ones.c:20:21: warning: restricted be32 degrades to integer
bitwise-wide-all-ones.c:20:25: warning: incorrect type in initializer (different base types)
bitwise-wide-all-ones.c:20:25:    expected restricted be32 [usertype] bad1
bitwise-wide-all-ones.c:20:25:    got unsigned long long
 * check-error-end
 */
