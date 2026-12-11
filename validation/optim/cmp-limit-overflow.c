int cmpu_b_smin(unsigned long long x)
{
	return x < 0x8000000000000000ULL;
}

int cmpu_ae_smin(unsigned long long x)
{
	return x >= 0x8000000000000000ULL;
}

int cmps_bi63_le_m1(signed _BitInt(63) x)
{
	return x <= (signed _BitInt(63))-1;
}

int cmps_bi63_gt_m1(signed _BitInt(63) x)
{
	return x > (signed _BitInt(63))-1;
}

int cmp_and_lt_zero(long long x)
{
	return (x & 0xffLL) < 0LL;
}

int cmp_and_ge_zero(long long x)
{
	return (x & 0xffLL) >= 0LL;
}

int cmp_and_lt_one(long long x)
{
	return (x & 0xffLL) < 1LL;
}

int cmp_and_ge_one(long long x)
{
	return (x & 0xffLL) >= 1LL;
}

int cmp_and_le_zero(long long x)
{
	return (x & 0xffLL) <= 0LL;
}

int cmp_and_gt_zero(long long x)
{
	return (x & 0xffLL) > 0LL;
}

/*
 * check-name: cmp-limit-overflow
 * check-command: test-linearize -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): setge\\.32 .*, \\$0$
 * check-output-pattern(2): setlt\\.32 .*, \\$0$
 * check-output-pattern(2): seteq\\.32 .*, \\$0$
 * check-output-pattern(2): setne\\.32 .*, \\$0$
 * check-output-pattern(1): ret\\.32 .*\\$0$
 * check-output-pattern(1): ret\\.32 .*\\$1$
 */
