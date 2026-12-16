void fn();
void fn2();

struct S;
static void g(void)
{
	typeof(*((struct S *)0)->p) fn;
	typeof(*((struct S *)0)->p) fn2;
}
struct S {
	void (*p)(int, int);
};

void fn(int x);
void fn2(int x)
{
	(void)x;
}

/*
 * check-name: extern-redecl-block-prior-compat
 * check-command: sparse -std=gnu17 -Wno-decl $file
 *
 * check-error-start
extern-redecl-block-prior-compat.c:15:6: error: symbol 'fn2' redeclared with different type (different argument counts):
extern-redecl-block-prior-compat.c:15:6:    void extern [addressable] [toplevel] fn2( ... )
extern-redecl-block-prior-compat.c:8:37: note: previously declared as:
extern-redecl-block-prior-compat.c:8:37:    void extern fn2( ... )
extern-redecl-block-prior-compat.c:14:6: error: symbol 'fn' redeclared with different type (different argument counts):
extern-redecl-block-prior-compat.c:14:6:    void extern [addressable] [toplevel] fn( ... )
extern-redecl-block-prior-compat.c:7:37: note: previously declared as:
extern-redecl-block-prior-compat.c:7:37:    void extern fn( ... )
 * check-error-end
 */
