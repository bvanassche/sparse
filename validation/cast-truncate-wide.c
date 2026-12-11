unsigned _BitInt(70) f1(void)
{
	return (unsigned _BitInt(70))(-((_BitInt(80))1 << 75));
}

int f2(void)
{
	return (int)((__int128)1 << 100);
}

/*
 * check-name: cast-truncate-wide
 * check-command: sparse -m64 -std=c23 -Wcast-truncate -Wno-decl $file
 *
 * check-error-start
cast-truncate-wide.c:3:39: warning: cast truncates bits from constant value (f8000000000000000000 becomes 0)
cast-truncate-wide.c:8:34: warning: cast truncates bits from constant value (10000000000000000000000000 becomes 0)
 * check-error-end
 */
