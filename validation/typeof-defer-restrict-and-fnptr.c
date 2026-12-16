/*
 * Deferred typeof() inside pointer and nested function-pointer parameter types
 * must still diagnose invalid __bitwise modifiers and invalid void parameters.
 */
#define __bitwise __attribute__((bitwise))

typedef typeof(1.0) td_d;
td_d force_td_d;
typedef typeof(1.0) __attribute__((aligned(8))) td_aligned;

void test_restrict_ptrs(void)
{
	(void)sizeof(td_d __bitwise *);
	(void)sizeof(td_aligned __bitwise *);
	(void)sizeof(typeof(typeof(({ 1.0; })) __bitwise) *);
	(void)sizeof(typeof(typeof(1.0) __bitwise [2]) *);
}

void test_nested_fn_ptrs(void)
{
	(void)sizeof(void (void (*)(typeof(1.0) __bitwise)));
	(void)sizeof(void (typeof(1.0) __bitwise (*)(void)));
	(void)sizeof(void (void (*)(typeof((void)0), int)));
}

/*
 * check-name: typeof-defer-restrict-and-fnptr
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
typeof-defer-restrict-and-fnptr.c:13:37: error: invalid modifier
typeof-defer-restrict-and-fnptr.c:14:43: error: invalid modifier
typeof-defer-restrict-and-fnptr.c:15:57: error: invalid modifier
typeof-defer-restrict-and-fnptr.c:16:51: error: invalid modifier
typeof-defer-restrict-and-fnptr.c:21:58: error: invalid modifier
typeof-defer-restrict-and-fnptr.c:22:50: error: invalid modifier
typeof-defer-restrict-and-fnptr.c:23:37: error: 'void' must be the only parameter
 * check-error-end
 */
