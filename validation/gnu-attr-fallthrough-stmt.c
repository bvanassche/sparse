/*
 * GNU __attribute__((...)) statement attributes (such as __fallthrough__;)
 * must be accepted in unbraced control-flow substatements, after switch
 * labels, and after declarations, while attribute-prefixed declarations in
 * unbraced substatements still diagnose "declaration is not a statement".
 */
static int test_gnu_fallthrough_stmt(int a, int b)
{
	int res = 0;

	switch (a) {
	case 0:
		if (b)
			return 10;
		else
			__attribute__((__fallthrough__));
	case 1:
		__attribute__((__fallthrough__));
	case 2:
		res += 1;
		break;
	case 3:
		if (b)
			__attribute__((__fallthrough__));
		__attribute__((__fallthrough__));
	default:
		res += 2;
		break;
	}

	if (b)
		__attribute__((unused)) res += 3;

	while (0)
		__attribute__((__fallthrough__));

	for (; 0;)
		__attribute__((__fallthrough__));

	if (a)
		__attribute__((unused)) int bad = 1;

	return res;
}

/*
 * check-name: gnu-attr-fallthrough-stmt
 * check-command: sparse -std=gnu11 -Wpedantic -Wdeclaration-after-statement -Wno-decl $file
 *
 * check-error-start
gnu-attr-fallthrough-stmt.c:41:17: error: declaration is not a statement
 * check-error-end
 */
