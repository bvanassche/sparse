extern int err_decl;
extern double err_decl;

extern int g(void);
extern inline __attribute__((gnu_inline)) int g(void)
{
	int *p = 123;
	return *p;
}

void foo(void)
{
	extern typeof(g) g;
	(void)g;
}

extern int sym_err = 123;
static void *bad_ptr = 456;

extern int g2(void);
extern inline __attribute__((gnu_inline)) int g2(void)
{
	int *p = 789;
	return *p;
}

void bar(void)
{
	extern typeof(g2) g2;
	(void)g2;
}

/*
 * check-name: extern-redecl-block-error-no-suppress
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
extern-redecl-block-error-no-suppress.c:17:12: warning: symbol with external linkage has initializer
extern-redecl-block-error-no-suppress.c:18:24: warning: incorrect type in initializer (different base types)
extern-redecl-block-error-no-suppress.c:18:24:    expected void *static [toplevel] bad_ptr
extern-redecl-block-error-no-suppress.c:18:24:    got int
extern-redecl-block-error-no-suppress.c:7:18: warning: incorrect type in initializer (different base types)
extern-redecl-block-error-no-suppress.c:7:18:    expected int *p
extern-redecl-block-error-no-suppress.c:7:18:    got int
extern-redecl-block-error-no-suppress.c:23:18: warning: incorrect type in initializer (different base types)
extern-redecl-block-error-no-suppress.c:23:18:    expected int *p
extern-redecl-block-error-no-suppress.c:23:18:    got int
extern-redecl-block-error-no-suppress.c:2:15: error: symbol 'err_decl' redeclared with different type (different base types):
extern-redecl-block-error-no-suppress.c:2:15:    double extern [addressable] [toplevel] err_decl
extern-redecl-block-error-no-suppress.c:1:12: note: previously declared as:
extern-redecl-block-error-no-suppress.c:1:12:    int extern [addressable] [toplevel] err_decl
 * check-error-end
 */
