void f(int n)
{
	int a = 1 || sizeof(*(int(*)[n])0);
	int b = 1 ? 1 : sizeof(char[1.5]);
	(void)a;
	(void)b;
}

/*
 * check-name: uneval-probe-vla-const
 * check-command: sparse -Wvla -Wno-decl $file
 *
 * check-error-start
uneval-probe-vla-const.c:3:38: warning: Variable length array is used.
uneval-probe-vla-const.c:4:37: error: size of array has non-integer type
 * check-error-end
 */
