int test_u128_branch(unsigned __int128 x)
{
	if (x == ~(unsigned __int128)0) {
		if (x == (unsigned __int128)0xffffffffffffffffULL)
			return 1;
		return 2;
	}
	return 0;
}

int test_u128_bi_branch(unsigned _BitInt(128) x)
{
	if (x == ~(unsigned _BitInt(128))0) {
		if (x == (unsigned _BitInt(128))0xffffffffffffffffULL)
			return 1;
		return 2;
	}
	return 0;
}

int test_u128_eq_var(unsigned __int128 x, unsigned __int128 y)
{
	if (x == ~(unsigned __int128)0)
		return x == y;
	return 0;
}

int test_s128_branch(__int128 x)
{
	if (x == -1) {
		if (x != -1)
			return 1;
		return 2;
	}
	return 0;
}

/*
 * check-name: llvm-vrp-u128-cmp
 * check-command: sparse-llvm-dis -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: 18446744073709551615
 * check-output-pattern(5): icmp eq i128
 * check-output-contains: icmp eq i128 %ARG1\., -1$
 */
