unsigned _BitInt(5) shl_20(unsigned _BitInt(5) x, int y)
{
	return x << (20 + (y & 0));
}

unsigned _BitInt(5) shl_5(unsigned _BitInt(5) x)
{
	return x << 5;
}

unsigned _BitInt(5) shl_neg(unsigned _BitInt(5) x)
{
	return x << -1;
}

/*
 * check-name: bitint-shift-count
 * check-command: test-linearize -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-error-start
linear/bitint-shift-count.c:3:32: warning: shift too big (20) for type unsigned _BitInt(5)
linear/bitint-shift-count.c:8:21: warning: shift too big (5) for type unsigned _BitInt(5)
linear/bitint-shift-count.c:13:21: warning: shift count is negative (-1)
 * check-error-end
 */
