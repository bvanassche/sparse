void outer(void)
{
	static int s(void)
	{
		return 1;
	}
	extern int e(void)
	{
		return 2;
	}
	extern int h(void);
	int h(void)
	{
		return 3;
	}
	(void)s();
	(void)e();
	(void)h();
}

/*
 * check-name: nested-fn-linkage
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
nested-fn-linkage.c:3:20: error: invalid storage class for function 's'
nested-fn-linkage.c:7:20: error: nested function 'e' declared 'extern'
nested-fn-linkage.c:12:13: error: static declaration of 'h' follows non-static declaration
nested-fn-linkage.c:11:20: originally declared here
 * check-error-end
 */
