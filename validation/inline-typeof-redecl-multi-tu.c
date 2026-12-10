/*
 * A bare inline redeclaration through typeof() declares a function like
 * 'inline int f(int x);' does. Hence it must stay in the file scope of its
 * translation unit and must not conflict with a different external
 * definition of 'f' in another translation unit.
 */
inline int f(int x)
{
	return x + 1;
}

inline typeof(f) f;

inline int pf(int x)
{
	return x + 1;
}

inline typeof((pf)) pf;

static double (*fp_d)(double);
inline typeof(*fp_d) g_fp;
extern inline typeof(*fp_d) g_fp_ext;

/*
 * check-name: inline-typeof-redecl-multi-tu
 * check-command: sparse -Wno-decl $file ./inline-typeof-redecl-multi-tu-tu2.inc
 */
