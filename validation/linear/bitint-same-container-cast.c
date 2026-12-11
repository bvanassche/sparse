unsigned _BitInt(24) u32_to_u24(unsigned int x)
{
	return (unsigned _BitInt(24))x;
}

signed _BitInt(24) u32_to_s24(unsigned int x)
{
	return (signed _BitInt(24))x;
}

unsigned _BitInt(10) s12_to_u10(signed _BitInt(12) x)
{
	return (unsigned _BitInt(10))x;
}

unsigned _BitInt(12) u10_to_u12(unsigned _BitInt(10) x)
{
	return (unsigned _BitInt(12))x;
}

signed _BitInt(12) u12_to_s12(unsigned _BitInt(12) x)
{
	return (signed _BitInt(12))x;
}

unsigned _BitInt(5) s3_to_u5(signed _BitInt(3) x)
{
	return (unsigned _BitInt(5))x;
}

unsigned _BitInt(70) s65_to_u70(signed _BitInt(65) x)
{
	return (unsigned _BitInt(70))x;
}

unsigned int s24_to_u32(signed _BitInt(24) x)
{
	return (unsigned int)x;
}

signed _BitInt(24) s24_to_s24(signed _BitInt(24) x)
{
	return (signed _BitInt(24))x;
}

int branch_u24(unsigned int x)
{
	if ((unsigned _BitInt(24))x == 0)
		return 1;
	return 0;
}

unsigned _BitInt(24) trunc_diff_sign(unsigned long long x,
				     signed _BitInt(24) *out)
{
	*out = (signed _BitInt(24))x;
	return (unsigned _BitInt(24))x;
}

/*
 * check-name: bitint-same-container-cast
 * check-command: test-linearize -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(4): trunc\\.32
 * check-output-pattern(1): and\\.32 .*\\$0xffffff
 * check-output-pattern(1): trunc\\.16
 * check-output-pattern(1): zext\\.16
 * check-output-pattern(1): sext\\.16
 * check-output-pattern(1): sext\\.8
 * check-output-pattern(1): sext\\.128
 * check-output-pattern(1): sext\\.32
 * check-output-excludes: zext\\.32
 * check-output-excludes: zext\\.128
 */
