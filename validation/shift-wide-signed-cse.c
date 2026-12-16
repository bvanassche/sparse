int order1(int a)
{
	int x = a << (long long)0xffffffffULL;
	int y = a << (unsigned int)0xffffffffU;
	return x + y;
}

int order2(int a)
{
	int y = a << (unsigned int)0xffffffffU;
	int x = a << (long long)0xffffffffULL;
	return x + y;
}

/*
 * check-name: shift-wide-signed-cse
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
shift-wide-signed-cse.c:3:23: warning: shift too big (4294967295) for type int
shift-wide-signed-cse.c:4:23: warning: shift count is negative (-1)
shift-wide-signed-cse.c:10:23: warning: shift count is negative (-1)
shift-wide-signed-cse.c:11:23: warning: shift too big (4294967295) for type int
 * check-error-end
 */
