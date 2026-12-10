static void f_nested_auto(void)
{
	auto int n1(int);
	auto int n1(long);
}

static int f_shadow_ok(void)
{
	int x = 1;
	{
		int x = 2;
		(void)x;
	}
	return x;
}

/*
 * check-name: dup-defs-nested-fn
 *
 * check-error-start
dup-defs-nested-fn.c:4:18: error: symbol 'n1' redeclared with different type (incompatible argument 1 (different type sizes)):
dup-defs-nested-fn.c:4:18:    int auto [signed] n1( ... )
dup-defs-nested-fn.c:3:18: note: previously declared as:
dup-defs-nested-fn.c:3:18:    int auto [signed] n1( ... )
 * check-error-end
 */
