unsigned int test_lsr_neg_bi5(signed _BitInt(5) s)
{
	if (s == -1wb) {
		unsigned int r = 0x80000000U >> s;

		if (r != 1U)
			return 42;
		return r;
	}
	return 0;
}

unsigned int test_shl_neg_bi5(signed _BitInt(5) s)
{
	if (s < 0wb) {
		unsigned int r = 1U << s;

		if (r < 65536U)
			return 42;
		return r;
	}
	return 0;
}

int test_asr_neg_bi5(signed _BitInt(5) s)
{
	if (s < 0wb) {
		int r = (-0x10000) >> s;

		if (r != -1)
			return 42;
		return r;
	}
	return 0;
}

unsigned int test_shl_pos_bi5(signed _BitInt(5) s)
{
	if (s >= 1wb && s <= 3wb) {
		unsigned int r = 1U << s;

		if (r < 2U)
			return 99;
		return r;
	}
	return 0;
}

/*
 * check-name: vrp ignores negative sub-promoted _BitInt shift counts
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(3): phisrc\\.32 .*<- \\$42$
 * check-output-excludes: \\$99$
 *
 * check-error-start
optim/vrp-bitint-neg-shift.c:4:49: warning: shift count is negative (-1)
 * check-error-end
 */
