/*
 * Compound bitwise assignments with acceptable unrestricted constants (0 or
 * all-ones) on a __bitwise __nocast target must cast to the stripped
 * restricted type rather than the SYM_NODE carrying MOD_NOCAST so they do not
 * emit a spurious "implicit cast to nocast type" warning, while invalid
 * constants must still be diagnosed.
 */
#define __bitwise __attribute__((bitwise))
#define __nocast __attribute__((nocast))

typedef unsigned short __bitwise __nocast nc_be16;
typedef unsigned int __bitwise __nocast nc_be32;
typedef unsigned long long __bitwise __nocast nc_be64;
typedef unsigned long long __bitwise be64;

void ok_cases(nc_be64 a, nc_be64 *p, be64 __nocast b, nc_be32 a32, nc_be16 a16)
{
	a = a | 0;
	a |= 0;
	a &= ~0;
	a ^= 0;
	b |= 0;
	*p |= 0;
	a |= 0ULL;
	a32 |= 0U;
	a16 |= 0;
	a16 &= ~0;
	a16 ^= 0;
}

void bad_cases(nc_be64 a, nc_be32 a32)
{
	a |= 1;
	a32 |= 1U;
}

/*
 * check-name: bitwise-nocast-compound-assign
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
bitwise-nocast-compound-assign.c:33:11: warning: invalid assignment: |=
bitwise-nocast-compound-assign.c:33:11:    left side has type restricted nc_be64
bitwise-nocast-compound-assign.c:33:11:    right side has type int
bitwise-nocast-compound-assign.c:33:14: warning: implicit cast to nocast type
bitwise-nocast-compound-assign.c:34:13: warning: invalid assignment: |=
bitwise-nocast-compound-assign.c:34:13:    left side has type restricted nc_be32
bitwise-nocast-compound-assign.c:34:13:    right side has type unsigned int
bitwise-nocast-compound-assign.c:34:16: warning: implicit cast to nocast type
 * check-error-end
 */
