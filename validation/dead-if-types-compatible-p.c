/*
 * Dead constant if-branches gated on __builtin_types_compatible_p() must
 * suppress warnings while live branches still diagnose them.
 */
#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

int test_dead_and_live(be32 b)
{
	int r = 0;

	if (__builtin_types_compatible_p(int, long))
		r += b;
	if (__builtin_types_compatible_p(int, int))
		r += b;
	return r;
}

/*
 * check-name: dead-if-types-compatible-p
 * check-command: sparse -m64 -std=gnu11 -Wbitwise -Wno-decl $file
 *
 * check-error-start
dead-if-types-compatible-p.c:15:19: warning: invalid assignment: +=
dead-if-types-compatible-p.c:15:19:    left side has type int
dead-if-types-compatible-p.c:15:19:    right side has type restricted be32
 * check-error-end
 */
