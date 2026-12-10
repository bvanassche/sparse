int dd_mul_tie_pos(void)
{
	return (0x1p-538L + 0x1p-592L) * 0x1p-537L == 0x1p-1074L;
}

int dd_mul_tie_neg(void)
{
	return -(0x1p-538L + 0x1p-592L) * 0x1p-537L == -0x1p-1074L;
}

int dd_mul_underflow_zero(void)
{
	return (0x1p-550L + 0x1p-604L) * 0x1p-550L == 0.0L;
}

/*
 * check-name: ppc64-dd-mul-subnormal
 * check-command: test-linearize --arch=ppc64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(3): ret\\.32 *\\$1$
 */
