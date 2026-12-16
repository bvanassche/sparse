/*
 * Compound shift assignments involving _BitInt operands must preserve the
 * promoted LHS operation type without truncating or re-signing the RHS shift
 * count to the LHS type.
 */
typedef unsigned _BitInt(70) u70;
typedef _BitInt(5) s5;
typedef _BitInt(17) s17;

u70 f_shift_neg(u70 a)
{
	s5 s = -1;

	return a <<= s;
}

s17 f_wide_count(s17 a, unsigned _BitInt(70) s)
{
	return a >>= s;
}

/*
 * check-name: compound-shift-bitint
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: shl\\.128.*\\$-1
 * check-output-contains: asr\\.32.*%arg2
 *
 * check-error-start
linear/compound-shift-bitint.c:14:22: warning: shift count is negative (-1)
 * check-error-end
 */
