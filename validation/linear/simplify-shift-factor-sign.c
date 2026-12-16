/*
 * Factoring (x << s) & (y << s) must check shift-count metadata equality
 * and preserve that metadata onto the factored shift instruction.
 */
unsigned long long f_factor_diff(unsigned long long x, unsigned long long y, int s)
{
	if (s != -1)
		return 0;
	return (x << s) & (y << (unsigned int)s);
}

unsigned int f_factor_same(unsigned int x, unsigned int y, int cond, int a, int b)
{
	int s = cond ? (a ? -1 : -1) : (b ? -1 : -1);

	return (x << s) & (y << s);
}

/*
 * check-name: simplify-shift-factor-sign
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): shl\\.64
 * check-output-pattern(1): shl\\.32
 *
 * check-error-start
linear/simplify-shift-factor-sign.c:9:22: warning: shift count is negative (-1)
linear/simplify-shift-factor-sign.c:9:47: warning: shift too big (4294967295) for type unsigned long long
linear/simplify-shift-factor-sign.c:16:33: warning: shift count is negative (-1)
 * check-error-end
 */
