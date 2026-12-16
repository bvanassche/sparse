/*
 * Promoting a fouled sub-int bitwise type in switch() prevents truncating
 * negative expressions like ~a (for unsigned short __bitwise) before case
 * comparisons.
 */
typedef unsigned short __attribute__((bitwise)) __be16;

int f(__be16 a)
{
	switch (~a) {
	case ~0:
		return 1;
	default:
		return 0;
	}
}

/*
 * check-name: fouled-switch-default-no-trunc
 * check-command: test-linearize -Wbitwise -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: trunc\\.16
 * check-output-contains: switch\\.32.*-1 ->
 *
 * check-error-start
fouled-switch-default-no-trunc.c:10:17: warning: restricted __be16 degrades to integer
 * check-error-end
 */
