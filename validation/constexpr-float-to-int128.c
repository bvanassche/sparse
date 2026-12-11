constexpr unsigned _BitInt(70) bi70_from_f = (unsigned _BitInt(70))42.0;
_Static_assert((unsigned __int128)42.0 == 42, "u128");
_Static_assert((__int128)42.5L == 42, "i128");
int arr[(unsigned _BitInt(70))42.0 == 42 ? 1 : -1];

int sw(unsigned _BitInt(70) x)
{
	switch (x) {
	case (unsigned _BitInt(70))42.0:
		return 1;
	default:
		return 0;
	}
}

__int128 neg_folded(void)
{
	return (__int128)-42.5L;
}

/*
 * check-name: constexpr-float-to-int128
 * check-command: test-linearize -m64 -std=gnu23 -Wvla -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.128 *\\$-42
 */
