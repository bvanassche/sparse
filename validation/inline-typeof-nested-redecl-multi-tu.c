/*
 * Like inline-typeof-redecl-multi-tu.c but with a nested typeof(type-name)
 * whose examination is deferred until evaluation.
 */
inline int f(int x)
{
	return x + 1;
}

inline typeof(typeof(f)) f;

/*
 * check-name: inline-typeof-nested-redecl-multi-tu
 * check-command: sparse -Wno-decl $file ./inline-typeof-redecl-multi-tu-tu2.inc
 */
