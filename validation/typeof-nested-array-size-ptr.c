/*
 * Nested deferred typeof() array types behind pointers must emit -Wbitwise
 * and -Wvla diagnostics for both constant and VLA bounds.
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise bw_t;

enum { CE = (__force bw_t)4 };

void f_const(void)
{
	typeof(typeof(int[CE])) *p = (void *)0;
	typedef typeof(int[CE]) T1;
	typedef typeof(T1) T2;
	T2 *q = (void *)0;
	(void)p;
	(void)q;
}

void f_vla(int n, bw_t b)
{
	typeof(typeof(int[n + (int)b + (b == 1)])) *p = (void *)0;
	typedef typeof(int[n + (b == 2)]) T1;
	typedef typeof(T1) T2;
	T2 *q = (void *)0;
	(void)p;
	(void)q;
}

/*
 * check-name: typeof-nested-array-size-ptr
 * check-command: sparse -std=gnu23 -Wbitwise -Wvla -Wno-decl $file
 *
 * check-error-start
typeof-nested-array-size-ptr.c:13:27: warning: restricted bw_t degrades to integer
typeof-nested-array-size-ptr.c:14:28: warning: restricted bw_t degrades to integer
typeof-nested-array-size-ptr.c:23:32: warning: cast from restricted bw_t
typeof-nested-array-size-ptr.c:23:41: warning: restricted bw_t degrades to integer
typeof-nested-array-size-ptr.c:23:38: warning: Variable length array is used.
typeof-nested-array-size-ptr.c:24:33: warning: restricted bw_t degrades to integer
typeof-nested-array-size-ptr.c:24:30: warning: Variable length array is used.
 * check-error-end
 */
