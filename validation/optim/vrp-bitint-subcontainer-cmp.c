int check_u1(int a, int b)
{
	unsigned _BitInt(1) c = (a < b);
	unsigned _BitInt(1) d = (unsigned _BitInt(1))(a == b);

	if (c == 1wb)
		return (int)(c + d);
	return 0;
}

/*
 * check-name: vrp-bitint-subcontainer-cmp
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: cbr[[:space:]].*%r[0-9]
 * check-output-contains: add\.8
 */
