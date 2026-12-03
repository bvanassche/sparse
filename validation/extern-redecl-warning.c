/*
 * Reporting conflicting declarations must not suppress the warnings that
 * are reported while expanding and linearizing other symbols.
 */
int sh(int x);
int sh(int x)
{
	return x << 40;
}

extern int e;
extern long e;

/*
 * check-name: extern-redecl-warning
 *
 * check-error-start
extern-redecl-warning.c:12:13: error: symbol 'e' redeclared with different type (different type sizes):
extern-redecl-warning.c:12:13:    long extern [addressable] [toplevel] e
extern-redecl-warning.c:11:12: note: previously declared as:
extern-redecl-warning.c:11:12:    int extern [addressable] [toplevel] e
extern-redecl-warning.c:8:21: warning: shift too big (40) for type int
 * check-error-end
 */
