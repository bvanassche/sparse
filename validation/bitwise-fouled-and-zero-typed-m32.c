/*
 * 32-bit target check: bitwise AND of a fouled narrow bitwise expression with
 * typed zero constants (0U, 0L, 0LL, 0ULL) must degrade to integer, while
 * plain int 0 unfouls cleanly.
 */
#define __bitwise __attribute__((bitwise))
typedef unsigned short __bitwise be16;

void test_fouled_and_zero_m32(be16 a)
{
	be16 ok = (~a) & 0;
	be16 b_u = (~a) & 0U;
	be16 b_l = (~a) & 0L;
	be16 b_ll = (~a) & 0LL;
	be16 b_ull = (~a) & 0ULL;

	(void)ok;
	(void)b_u;
	(void)b_l;
	(void)b_ll;
	(void)b_ull;
}

/*
 * check-name: bitwise-fouled-and-zero-typed-m32
 * check-command: sparse -m32 -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-fouled-and-zero-typed-m32.c:12:21: warning: restricted be16 degrades to integer
bitwise-fouled-and-zero-typed-m32.c:12:25: warning: incorrect type in initializer (different base types)
bitwise-fouled-and-zero-typed-m32.c:12:25:    expected restricted be16 [usertype] b_u
bitwise-fouled-and-zero-typed-m32.c:12:25:    got unsigned int
bitwise-fouled-and-zero-typed-m32.c:13:21: warning: restricted be16 degrades to integer
bitwise-fouled-and-zero-typed-m32.c:13:25: warning: incorrect type in initializer (different base types)
bitwise-fouled-and-zero-typed-m32.c:13:25:    expected restricted be16 [usertype] b_l
bitwise-fouled-and-zero-typed-m32.c:13:25:    got long
bitwise-fouled-and-zero-typed-m32.c:14:22: warning: restricted be16 degrades to integer
bitwise-fouled-and-zero-typed-m32.c:14:26: warning: incorrect type in initializer (different base types)
bitwise-fouled-and-zero-typed-m32.c:14:26:    expected restricted be16 [usertype] b_ll
bitwise-fouled-and-zero-typed-m32.c:14:26:    got long long
bitwise-fouled-and-zero-typed-m32.c:15:23: warning: restricted be16 degrades to integer
bitwise-fouled-and-zero-typed-m32.c:15:27: warning: incorrect type in initializer (different base types)
bitwise-fouled-and-zero-typed-m32.c:15:27:    expected restricted be16 [usertype] b_ull
bitwise-fouled-and-zero-typed-m32.c:15:27:    got unsigned long long
 * check-error-end
 */
