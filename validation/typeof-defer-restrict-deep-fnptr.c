int test_deep_fnptr_and_ptrs(void)
{
	int a = (int)sizeof(typeof(1.0) __attribute__((bitwise)) (*(*(*)(void))(void))(void));
	int b = (int)sizeof(typeof(1.0) __attribute__((bitwise)) **********************************);
	return a + b;
}

/*
 * check-name: typeof-defer-restrict-deep-fnptr
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
typeof-defer-restrict-deep-fnptr.c:3:66: error: invalid modifier
typeof-defer-restrict-deep-fnptr.c:4:66: error: invalid modifier
 * check-error-end
 */
