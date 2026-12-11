int g(int x);

void outer(void)
{
	int g(int x)
	{
		return x + 1;
	}
	(void)g(1);
}

int g(int x)
{
	return x + 2;
}

int g2(int x);
extern int (*fp2)(int);

void outer2(void)
{
	extern typeof(*fp2) g2;
	int g2(int x)
	{
		return x + 1;
	}
}

int caller2(void)
{
	return g2(3);
}

/*
 * check-name: nested-fn-file-scope
 * check-command: sparse -Wno-decl $file
 */
