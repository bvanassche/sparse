/*
 * Earlier-TU non-inline definitions in global_scope must not shadow preamble
 * inline declarations in later TUs via lookup_symbol().
 */
int call_warn(int x)
{
	return f_warn(x);
}

inline int f_warn(int x)
{
	int *p = 1;

	return (int)(long)p + x + 2;
}

int call_nodef(int x)
{
	return f_nodef(x);
}

int (*addr_fn)(int) = f_addr;

inline int f_addr(int x)
{
	int *p = 1;

	return (int)(long)p + x + 3;
}

/*
 * check-name: extern-redecl-include-global-shadow
 * check-command: sparse -std=gnu11 -Wno-decl -include ./extern-redecl-include-global-shadow.inc ./extern-redecl-include-global-shadow-tu1.inc $file
 *
 * check-error-start
extern-redecl-include-global-shadow.c:26:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-global-shadow.c:26:18:    expected int *p
extern-redecl-include-global-shadow.c:26:18:    got int
extern-redecl-include-global-shadow.c:12:18: warning: incorrect type in initializer (different base types)
extern-redecl-include-global-shadow.c:12:18:    expected int *p
extern-redecl-include-global-shadow.c:12:18:    got int
extern-redecl-include-global-shadow.c:19:23: error: marked inline, but without a definition
 * check-error-end
 */
