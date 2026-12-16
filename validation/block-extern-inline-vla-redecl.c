/*
 * Block-scope VLA-parameter function declarations inside used static inline
 * functions must be checked against incompatible file-scope redeclarations
 * without duplicating diagnostics across multiple inline call sites.
 */
static inline void f1(int n)
{
	int foo1(char (*)[n]);
	(void)foo1;
}
extern double foo1(void);
void (*fp1)(int) = f1;

static inline void f2(int n)
{
	typeof(int (char (*)[n])) foo2;
	(void)foo2;
}
extern double foo2(void);
void (*fp2)(int) = f2;

static inline void f3(int n)
{
	int foo3(char (*)[n]);
	(void)foo3;
}
extern double foo3(void);
void caller3(int n)
{
	f3(n);
	f3(n);
}

static inline void f4(int n)
{
	int foo4(char (*)[n]);
	(void)foo4;
}
double foo4(void)
{
	return 0.0;
}
void caller4(int n)
{
	f4(n);
	f4(n);
}

/*
 * check-name: block-extern-inline-vla-redecl
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla $file
 *
 * check-error-start
block-extern-inline-vla-redecl.c:11:15: error: symbol 'foo1' redeclared with different type (different argument counts):
block-extern-inline-vla-redecl.c:11:15:    double extern [addressable] [toplevel] foo1( ... )
block-extern-inline-vla-redecl.c:8:13: note: previously declared as:
block-extern-inline-vla-redecl.c:8:13:    int extern [addressable] [signed] foo1( ... )
block-extern-inline-vla-redecl.c:19:15: error: symbol 'foo2' redeclared with different type (different argument counts):
block-extern-inline-vla-redecl.c:19:15:    double extern [addressable] [toplevel] foo2( ... )
block-extern-inline-vla-redecl.c:16:35: note: previously declared as:
block-extern-inline-vla-redecl.c:16:35:    int extern [addressable] [signed] foo2( ... )
block-extern-inline-vla-redecl.c:27:15: error: symbol 'foo3' redeclared with different type (different argument counts):
block-extern-inline-vla-redecl.c:27:15:    double extern [addressable] [toplevel] foo3( ... )
block-extern-inline-vla-redecl.c:24:13: note: previously declared as:
block-extern-inline-vla-redecl.c:24:13:    int extern [signed] foo3( ... )
block-extern-inline-vla-redecl.c:39:8: error: symbol 'foo4' redeclared with different type (different argument counts):
block-extern-inline-vla-redecl.c:39:8:    double extern [addressable] [toplevel] foo4( ... )
block-extern-inline-vla-redecl.c:36:13: note: previously declared as:
block-extern-inline-vla-redecl.c:36:13:    int extern [signed] foo4( ... )
 * check-error-end
 */
