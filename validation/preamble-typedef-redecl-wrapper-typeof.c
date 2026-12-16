/*
 * Preamble extern declarations and typeof() declarations using an anonymous
 * typedef_source wrapper over a redeclared preamble function typedef must
 * refresh per TU rather than freezing to TU0's type.
 */
struct __attribute__((aligned(16))) S {
	int x;
};

void call_tu1(long *lp, int *ip)
{
	f(lp);
	f_typeof(lp);
	f(ip);
	f_typeof(ip);
}

/*
 * check-name: preamble-typedef-redecl-wrapper-typeof
 * check-command: sparse -std=gnu11 -Wno-decl -include preamble-typedef-redecl-wrapper-typeof.inc preamble-typedef-redecl-wrapper-typeof-tu0.inc $file
 *
 * check-error-start
preamble-typedef-redecl-wrapper-typeof.c:14:11: warning: incorrect type in argument 1 (different type sizes)
preamble-typedef-redecl-wrapper-typeof.c:14:11:    expected long *[usertype]
preamble-typedef-redecl-wrapper-typeof.c:14:11:    got int *ip
preamble-typedef-redecl-wrapper-typeof.c:15:18: warning: incorrect type in argument 1 (different type sizes)
preamble-typedef-redecl-wrapper-typeof.c:15:18:    expected long *[usertype]
preamble-typedef-redecl-wrapper-typeof.c:15:18:    got int *ip
 * check-error-end
 */
