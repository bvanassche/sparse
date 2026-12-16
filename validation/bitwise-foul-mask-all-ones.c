#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned short __bitwise be16;

static int test(be16 a, be16 b)
{
	int r = (((~a) & ~0) == ((~b) & ~0)) + (((~a) & -1) == b) +
		(((~a) & ~0) < 0) + ((-1 & (~a)) < 0);
	int ok = (((~a) & b) == a) + (((~a) & (__force be16)~0) == a) +
		 (((~a) & 0) == a) + ((0 & (~a)) == a);

	_Static_assert(__builtin_types_compatible_p(typeof((~a) & ~0), typeof(~a)),
		       "~a & ~0 must remain fouled");
	_Static_assert(__builtin_types_compatible_p(typeof((~a) & b), be16),
		       "~a & be16 unfouls");
	return r + ok;
}

/*
 * check-name: bitwise-foul-mask-all-ones
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-foul-mask-all-ones.c:7:24: warning: restricted be16 degrades to integer
bitwise-foul-mask-all-ones.c:7:39: warning: restricted be16 degrades to integer
bitwise-foul-mask-all-ones.c:7:55: warning: restricted be16 degrades to integer
bitwise-foul-mask-all-ones.c:7:64: warning: restricted be16 degrades to integer
bitwise-foul-mask-all-ones.c:8:24: warning: restricted be16 degrades to integer
bitwise-foul-mask-all-ones.c:8:42: warning: restricted be16 degrades to integer
 * check-error-end
 */
