/*
 * VRP must preserve UB shift-count diagnostics on wide compound shift counts
 * constrained via &, |, and ~, and a dominating wide compound shift with a UB
 * shift count must neither eliminate live branches nor fold downstream uses.
 */
extern void side(void);

unsigned int vrp_and_big(unsigned int x, unsigned long long a)
{
	unsigned long long s = a & 0x100000001ULL;
	if (a == 0x100000001ULL)
		x <<= s;
	return x;
}

unsigned int vrp_or_big(unsigned int x, unsigned long long a)
{
	unsigned long long s = a | 0x100000000ULL;
	if (a == 1)
		x <<= s;
	return x;
}

unsigned int vrp_not_big(unsigned int x, unsigned long long a)
{
	unsigned long long s = ~a;
	if (a == ~0x100000001ULL)
		x <<= s;
	return x;
}

unsigned int vrp_s64_neg_low0(unsigned int x, long long a)
{
	long long s = a | -(1LL << 32);
	if (a == 0)
		x <<= s;
	return x;
}

int test_dom_shift_suppress(unsigned long long s, int y)
{
	unsigned int x = 1;

	x <<= s;
	if (s == 0x100000001ULL) {
		if (x != 2)
			return y << 40;
	}
	return 0;
}

unsigned int test_dom_shift_ret(unsigned long long s)
{
	unsigned int x = 1;

	x <<= s;
	if (s == 0x100000001ULL) {
		side();
		return x + 1;
	}
	return 0;
}

/*
 * check-name: vrp-shift-compound-wide-dom
 * check-command: test-linearize -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: select\\.32 .*, \\$3, \\$0
 * check-output-excludes: shl\\.32 .*, \\$1$
 * check-output-contains: add\\.32
 * check-error-start
optim/vrp-shift-compound-wide-dom.c:12:23: warning: shift too big (4294967297) for type unsigned int
optim/vrp-shift-compound-wide-dom.c:20:23: warning: shift too big (4294967297) for type unsigned int
optim/vrp-shift-compound-wide-dom.c:28:23: warning: shift too big (4294967297) for type unsigned int
optim/vrp-shift-compound-wide-dom.c:36:23: warning: shift count is negative (-4294967296)
optim/vrp-shift-compound-wide-dom.c:47:37: warning: shift too big (40) for type int
 * check-error-end
 */
