/*
 * Compound shift assignments with non-ICE shift counts wider than the LHS
 * must not insert a synthetic narrowing cast that corrupts negative/overflow
 * shift diagnostics or folds UB select counts to valid shifts.
 */
unsigned int s128_local_neg(unsigned int x)
{
	__int128 s = -1;
	x <<= s;
	return x;
}

unsigned int s128_comma_neg(unsigned int x)
{
	x <<= (0, (__int128)-1);
	return x;
}

unsigned int u64_local_big(unsigned int x)
{
	unsigned long long s = 0x100000001ULL;
	x <<= s;
	return x;
}

unsigned int s64_local_neg_low0(unsigned int x)
{
	long long s = -(1LL << 32);
	x <<= s;
	return x;
}

unsigned int sel_u64_big(unsigned int x, int c)
{
	unsigned long long s = c ? 0x100000001ULL : 0x200000001ULL;
	x <<= s;
	return x;
}

/*
 * check-name: shift-compound-wide-nonconst
 * check-command: test-linearize -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: shl\\.32 .*, \\$1$
 * check-error-start
shift-compound-wide-nonconst.c:9:15: warning: shift count is negative (-1)
shift-compound-wide-nonconst.c:15:20: warning: shift count is negative (-1)
shift-compound-wide-nonconst.c:22:15: warning: shift too big (4294967297) for type unsigned int
shift-compound-wide-nonconst.c:29:15: warning: shift count is negative (-4294967296)
 * check-error-end
 */
