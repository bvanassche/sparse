/*
 * Verify logical negation (!) on constant >64-bit _BitInt(N) values whose
 * low 64 bits are zero and high bits are non-zero.
 */

_Static_assert(!((unsigned _BitInt(128))1 << 100) == 0, "!u128_hi_only");
_Static_assert(!!((unsigned _BitInt(128))1 << 100) == 1, "!!u128_hi_only");
_Static_assert(!((_BitInt(128))1 << 100) == 0, "!s128_hi_only");
_Static_assert(!((unsigned _BitInt(65))1 << 64) == 0, "!u65_hi_only");
_Static_assert(!((unsigned _BitInt(128))0) == 1, "!u128_zero");
_Static_assert(!((_BitInt(128))0) == 1, "!s128_zero");
_Static_assert(!((_BitInt(128))-1) == 0, "!s128_neg1");

int not_u128_hi(void)
{
	return !((unsigned _BitInt(128))1 << 100);
}

int not_u128_zero(void)
{
	return !((unsigned _BitInt(128))0);
}

/*
 * check-name: expand-bitint-not
 * check-command: test-linearize -Wno-decl -std=c23 $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32[[:space:]]*\\$0
 * check-output-contains: ret\\.32[[:space:]]*\\$1
 */
