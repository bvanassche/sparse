/*
 * Verify compile-i386 tests all four 32-bit words of >64-bit _BitInt(N)
 * conditions in if, ternary ?:, while, and do-while statements (including
 * constant >64-bit expressions with low 64 bits zero).
 */

int if128(unsigned _BitInt(128) x)
{
	if (x)
		return 1;
	return 0;
}

int tern128(unsigned _BitInt(128) x)
{
	return x ? 11 : 22;
}

int while128(unsigned _BitInt(128) x)
{
	int n = 0;
	while (x) {
		n++;
		x = 0;
	}
	return n;
}

int dowhile128(unsigned _BitInt(128) x)
{
	int n = 0;
	do {
		n++;
		if (n >= 2)
			x = 0;
	} while (x);
	return n;
}

int const_while128(void)
{
	int n = 0;
	while ((unsigned _BitInt(128))1 << 100) {
		n = 7;
		break;
	}
	return n;
}

int const_dowhile128(void)
{
	int n = 0;
	do {
		n++;
		if (n == 3)
			break;
	} while ((unsigned _BitInt(128))1 << 100);
	return n;
}

/*
 * check-name: compile-i386-i128-cond
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^if128:
 * check-output-contains: ^tern128:
 * check-output-contains: ^while128:
 * check-output-contains: ^dowhile128:
 * check-output-contains: ^const_while128:
 * check-output-contains: ^const_dowhile128:
 * check-output-pattern(12): orl[[:space:]]
 */
