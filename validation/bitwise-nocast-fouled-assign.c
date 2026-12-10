/*
 * Compound bitwise assignments to a __bitwise __nocast target from its own
 * fouled type must cast to the stripped restricted type rather than the
 * SYM_NODE carrying MOD_NOCAST so they do not emit a false "implicit cast to
 * nocast type" warning, while mismatched fouled restricted types must still
 * be diagnosed.
 */
#define __bitwise __attribute__((bitwise))
#define __nocast __attribute__((nocast))

typedef unsigned short __bitwise be16;
typedef unsigned short __bitwise __nocast nc_be16;
typedef unsigned short __bitwise other_be16;

void ok_same_fouled(be16 x, be16 __nocast y, be16 __nocast *py)
{
	y |= ~x;
	y &= ~x;
	y ^= ~x;
	*py |= ~x;
}

void ok_self_fouled(nc_be16 x)
{
	x |= ~x;
	x &= ~x;
	x ^= ~x;
}

void bad_mismatched_fouled(be16 __nocast y, nc_be16 x, other_be16 o)
{
	y |= ~o;
	x |= ~o;
}

/*
 * check-name: bitwise-nocast-fouled-assign
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
bitwise-nocast-fouled-assign.c:25:15: warning: implicit cast from nocast type
bitwise-nocast-fouled-assign.c:26:15: warning: implicit cast from nocast type
bitwise-nocast-fouled-assign.c:27:15: warning: implicit cast from nocast type
bitwise-nocast-fouled-assign.c:32:11: warning: invalid assignment: |=
bitwise-nocast-fouled-assign.c:32:11:    left side has type restricted be16
bitwise-nocast-fouled-assign.c:32:11:    right side has type fouled restricted other_be16
bitwise-nocast-fouled-assign.c:32:14: warning: implicit cast to nocast type
bitwise-nocast-fouled-assign.c:33:11: warning: invalid assignment: |=
bitwise-nocast-fouled-assign.c:33:11:    left side has type restricted nc_be16
bitwise-nocast-fouled-assign.c:33:11:    right side has type fouled restricted other_be16
bitwise-nocast-fouled-assign.c:33:14: warning: implicit cast to nocast type
 * check-error-end
 */
