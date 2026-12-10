/*
 * A block-scope extern declaration must not hide the declarations of the
 * same symbol from an earlier translation unit.
 */
static int u(void)
{
	extern int x;
	extern int f(int a);
	extern int y;
	extern int z;

	return x + f(1) + y + z;
}

int x = 2;
int f(int a) { return a; }
int y;
int z = 2;

/*
 * check-name: block-scope extern and earlier translation unit
 * check-command: sparse -Wno-decl -include ./extern-redecl-block-multi-init.inc ./extern-redecl-block-multi-init-tu1.inc $file
 *
 * check-error-start
extern-redecl-block-multi-init.c:16:5: warning: multiple definitions for function 'f'
extern-redecl-block-multi-init.c: note: in included file:
./extern-redecl-block-multi-init-tu1.inc:2:5:  the previous one is here
extern-redecl-block-multi-init.c:15:5: error: symbol 'x' has multiple initializers (originally initialized at ./extern-redecl-block-multi-init-tu1.inc:1)
extern-redecl-block-multi-init.c:17:5: error: symbol 'y' redeclared with different type (different type sizes):
extern-redecl-block-multi-init.c:17:5:    int [addressable] [toplevel] y
./extern-redecl-block-multi-init-tu1.inc:3:6: note: previously declared as:
./extern-redecl-block-multi-init-tu1.inc:3:6:    long [addressable] [toplevel] y
extern-redecl-block-multi-init.c:18:5: error: symbol 'z' has multiple initializers (originally initialized at ./extern-redecl-block-multi-init-tu1.inc:5)
 * check-error-end
 */
