int check(void);

int test_used_signed_vrp(unsigned int z, int flag)
{
	unsigned int ret = check();

	if (z == 0U && flag)
		return ret < z;
	return 0;
}

int test_sext_narrow(short x)
{
	int y = x;

	if (y >= 0 && y <= 5) {
		if (x < 0)
			return 999;
		return y;
	}
	return 0;
}

long long test_trunc_narrow(long long x)
{
	if (x >= 0 && x <= 10) {
		int c = (int)x;

		if (c == 5) {
			if (x != 5)
				return 888;
			return 5;
		}
		return c;
	}
	return 0;
}

/*
 * check-name: vrp-sext-trunc-narrow
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: \\$999$
 * check-output-excludes: \\$888$
 *
 * check-error-start
optim/vrp-sext-trunc-narrow.c:8:30: warning: unsigned value that used to be signed checked against zero?
optim/vrp-sext-trunc-narrow.c:5:33: signed value source
 * check-error-end
 */
