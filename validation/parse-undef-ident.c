int top = undef_top;

static long f(void)
{
	int x = undef_local;
	long y = (long)undef_cast;

	(void)x;
	(void)y;
	return undef_ret;
}

static void g(int a)
{
	a + 1;
}

static void bad_lvalues(void)
{
	1 = 2;
	1++;
	++1;
}

struct bad_cast_s { int a; };

static void bad_cast_init(void)
{
	struct bad_cast_s ls = (int);
	(void)ls;
}

/*
 * check-name: parse-undef-ident
 * check-command: test-parsing -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: no symbol 'undef_top'
 * check-output-contains: no symbol 'undef_local'
 * check-output-contains: no symbol 'undef_cast'
 * check-output-contains: no symbol 'undef_ret'
 *
 * check-error-start
parse-undef-ident.c:1:11: error: undefined identifier 'undef_top'
parse-undef-ident.c:5:17: error: undefined identifier 'undef_local'
parse-undef-ident.c:6:24: error: undefined identifier 'undef_cast'
parse-undef-ident.c:10:16: error: undefined identifier 'undef_ret'
parse-undef-ident.c:20:11: error: not an lvalue
parse-undef-ident.c:21:10: error: need lvalue expression for ++/--
parse-undef-ident.c:22:9: error: need lvalue expression for ++/--
parse-undef-ident.c:29:33: error: invalid initializer
 * check-error-end
 */
