#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

static void fn_param_kr(a, b)
	int a __bitwise, b;
{
	a = 1;
	b = 1;
	a = (__force typeof(a))1;
}

/*
 * check-name: kr-bitwise-param-attr
 * check-command: sparse -std=gnu11 -Wbitwise -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
kr-bitwise-param-attr.c:7:11: warning: incorrect type in assignment (different base types)
kr-bitwise-param-attr.c:7:11:    expected restricted int a
kr-bitwise-param-attr.c:7:11:    got int
 * check-error-end
 */
