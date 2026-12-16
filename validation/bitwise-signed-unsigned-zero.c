/*
 * Combining a signed bitwise operand with an unsigned zero constant whose
 * usual arithmetic conversion makes the result unsigned must warn -Wbitwise
 * and degrade to the unsigned result type.
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef short __bitwise sbe16;
typedef int __bitwise sbe32;
typedef long long __bitwise sbe64;
typedef _BitInt(8) __bitwise sbbi8;

_Static_assert((((__force sbe32)-1) | 0U) > 0, "must be unsigned > 0");

int cmp_u(sbe32 a)
{
	return (a | 0U) > 1;
}

void warn_cases(sbe16 a16, sbe32 a32, sbe64 a64, sbbi8 a8)
{
	(void)(a16 | 0U);
	(void)(a32 | 0U);
	(void)(a64 | 0ULL);
	(void)(a8 | (unsigned _BitInt(8))0);
	/* Signed usual conversion stays valid and quiet. */
	(void)(a16 | 0);
	(void)(a64 | 0U);
}

/*
 * check-name: bitwise-signed-unsigned-zero
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: seta\\.32
 * check-output-excludes: setgt\\.32
 * check-error-start
bitwise-signed-unsigned-zero.c:14:19: warning: restricted sbe32 degrades to integer
bitwise-signed-unsigned-zero.c:18:17: warning: restricted sbe32 degrades to integer
bitwise-signed-unsigned-zero.c:23:16: warning: restricted sbe16 degrades to integer
bitwise-signed-unsigned-zero.c:24:16: warning: restricted sbe32 degrades to integer
bitwise-signed-unsigned-zero.c:25:16: warning: restricted sbe64 degrades to integer
bitwise-signed-unsigned-zero.c:26:16: warning: restricted sbbi8 degrades to integer
 * check-error-end
 */
