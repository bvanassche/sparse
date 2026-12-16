int memops_addr_taken(unsigned char v)
{
	union {
		unsigned char c;
		signed _BitInt(7) b;
	} u;
	void *volatile p = &u;
	(void)p;
	u.c = v;
	if (u.b)
		return 1;
	return 0;
}

int memops_no_cast(unsigned char v)
{
	union {
		unsigned char c;
		signed _BitInt(7) b;
	} u;
	u.c = v;
	if (u.b)
		return 1;
	return 0;
}

/*
 * check-name: ssa-union-bitint
 * check-command: test-linearize -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): load\.8
 */
