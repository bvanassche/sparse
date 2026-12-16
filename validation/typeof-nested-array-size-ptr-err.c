/*
 * Nested deferred typeof() array types behind pointers must still be examined
 * so invalid non-integer array bounds are diagnosed.
 */
void f_direct(void)
{
	typeof(typeof(int[1.0])) *p = 0;
	(void)p;
}

void f_typedef(void)
{
	typedef typeof(int[1.0]) T1;
	typedef typeof(T1) T2;
	T2 *p = 0;
	(void)p;
}

/*
 * check-name: typeof-nested-array-size-ptr-err
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
typeof-nested-array-size-ptr-err.c:7:27: error: size of array has non-integer type
typeof-nested-array-size-ptr-err.c:13:28: error: size of array has non-integer type
 * check-error-end
 */
