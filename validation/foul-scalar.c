#define __bitwise __attribute__((bitwise))

typedef unsigned short __bitwise __be16;

static void foo(__be16 x)
{
	if (~x)
		;
}

/*
 * check-name: foul-scalar
 *
 * check-error-start
foul-scalar.c:7:13: warning: restricted __be16 degrades to integer
 * check-error-end
 */
