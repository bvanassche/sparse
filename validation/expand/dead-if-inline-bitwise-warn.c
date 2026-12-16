#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

static inline void mix(be32 x, int plain)
{
	x = plain;
	(void)x;
}

void dead_inline(void)
{
	if (0)
		mix(0, 1);
}

void dead_float(int *p)
{
	if (0)
		*p = (int)(1.0 / 0.0);
}

/*
 * check-name: dead-if-inline-bitwise-warn
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
expand/dead-if-inline-bitwise-warn.c:19:32: warning: division by zero
 * check-error-end
 */
