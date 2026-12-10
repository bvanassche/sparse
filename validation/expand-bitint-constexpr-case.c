/*
 * Initializer memoization (init_expanded = 2 when fold_wide_neg_cast == 0)
 * must not block folding of constexpr >64-bit negative-to-unsigned _BitInt
 * casts in case labels or array bounds, and __builtin_constant_p() must fold
 * them consistently in both constant and runtime contexts.
 */
constexpr unsigned _BitInt(128) c = (unsigned _BitInt(128))-1;

int arr[(c == ~(unsigned _BitInt(128))0)];

int sw(int x)
{
	switch (x) {
	case (c == ~(unsigned _BitInt(128))0):
		return 1;
	default:
		return 0;
	}
}

static const int bcp_static = __builtin_constant_p((unsigned _BitInt(128))-1);
_Static_assert(__builtin_constant_p((unsigned _BitInt(128))-1) == 1, "");

int bcp_rt(void)
{
	return __builtin_constant_p((unsigned _BitInt(128))-1);
}

/*
 * check-name: expand-bitint-constexpr-case
 * check-command: test-linearize -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: switch\\.32.*1 ->
 * check-output-contains: ret\\.32[[:space:]]*\\$1
 */
