/*
 * Nested typeof(typeof(x)) self-redeclarations of an address-space-annotated
 * object (scalar or array) must inherit the address space and noderef/safe
 * modifiers just like single typeof(x).
 */
#define __percpu __attribute__((noderef, address_space(__percpu)))

extern int __percpu x;
extern typeof(typeof(x)) x;

int *leak_x(void)
{
	return &x;
}

extern int __percpu y;
extern typeof(typeof(typeof(y))) z, y;

int *leak_y(void)
{
	return &y;
}

extern int __percpu arr[4];
extern typeof(typeof(arr)) arr;

int *leak_arr(void)
{
	return arr;
}

extern int __percpu uarr[];
extern typeof(typeof(uarr)) uarr;

int *leak_uarr(void)
{
	return uarr;
}

/*
 * check-name: redecl-typeof-nested-as
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
redecl-typeof-nested-as.c:13:17: warning: incorrect type in return expression (different address spaces)
redecl-typeof-nested-as.c:13:17:    expected int *
redecl-typeof-nested-as.c:13:17:    got int [noderef] __percpu *
redecl-typeof-nested-as.c:21:17: warning: incorrect type in return expression (different address spaces)
redecl-typeof-nested-as.c:21:17:    expected int *
redecl-typeof-nested-as.c:21:17:    got int [noderef] __percpu *
redecl-typeof-nested-as.c:29:16: warning: incorrect type in return expression (different address spaces)
redecl-typeof-nested-as.c:29:16:    expected int *
redecl-typeof-nested-as.c:29:16:    got int [noderef] __percpu *
redecl-typeof-nested-as.c:37:16: warning: incorrect type in return expression (different address spaces)
redecl-typeof-nested-as.c:37:16:    expected int *
redecl-typeof-nested-as.c:37:16:    got int [noderef] __percpu *
 * check-error-end
 */
