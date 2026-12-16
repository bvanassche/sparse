enum eb : bool { EB0, EB1 };

int dead_shift(enum eb e)
{
	if (e == EB0)
		return (int)e ? (1 << 99) : 0;
	return 1;
}

int zext_chain(enum eb e)
{
	return (int)(unsigned char)(unsigned int)e;
}

/*
 * check-name: vrp-enum-bool-width
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: zext\\.8
 * check-output-excludes: shl\\.
 */
