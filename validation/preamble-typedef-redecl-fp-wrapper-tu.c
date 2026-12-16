/*
 * Redeclared preamble pointer typedefs wrapping a redeclared TU-dependent
 * function typedef must defer duplicate checking and clone during TU0 checks
 * so TU1 sees TU1's resolved parameter type.
 */
struct __attribute__((aligned(16))) S {
	int x;
};

void call_tu1(fp_t fp, long *lp, int *ip)
{
	fp(lp);
	fp(ip);
}

/*
 * check-name: preamble-typedef-redecl-fp-wrapper-tu
 * check-command: sparse -std=gnu11 -Wno-decl -include preamble-typedef-redecl-fp-wrapper-tu.inc preamble-typedef-redecl-fp-wrapper-tu-tu0.inc $file
 *
 * check-error-start
preamble-typedef-redecl-fp-wrapper-tu.c:13:12: warning: incorrect type in argument 1 (different type sizes)
preamble-typedef-redecl-fp-wrapper-tu.c:13:12:    expected long *[usertype]
preamble-typedef-redecl-fp-wrapper-tu.c:13:12:    got int *ip
 * check-error-end
 */
