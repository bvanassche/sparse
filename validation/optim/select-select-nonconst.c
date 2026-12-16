int sel1(int k, int y)
{
	return (k ? 1 : y) ? 2 : 0;
}

int sel_lsr(int k, int y)
{
	return (k ? 4 : y) ? 2 : 0;
}

int sel_rev(int k, int y)
{
	return (k ? y : 1) ? 2 : 0;
}

unsigned long long sel_u64(int k, unsigned long long y)
{
	return (k ? 2ULL : y) ? 8ULL : 0ULL;
}

/*
 * check-name: select-select-nonconst
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(8): select\\.
 * check-output-excludes: shl\\.
 * check-output-excludes: lsr\\.
 */
