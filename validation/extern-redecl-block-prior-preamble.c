struct S;
static void g(void)
{
	typeof(*((struct S *)0)->p) pfn;
	typeof(*((struct S *)0)->p) pfn2;
}
struct S {
	void (*p)(int, int);
};

void pfn(int x);
void pfn2(int x)
{
	(void)x;
}

/*
 * check-name: extern-redecl-block-prior-preamble
 * check-command: sparse -std=gnu17 -Wno-decl -include ./extern-redecl-block-prior-preamble.inc $file
 *
 * check-error-start
extern-redecl-block-prior-preamble.c:12:6: error: symbol 'pfn2' redeclared with different type (different argument counts):
extern-redecl-block-prior-preamble.c:12:6:    void extern [addressable] [toplevel] pfn2( ... )
extern-redecl-block-prior-preamble.c:5:37: note: previously declared as:
extern-redecl-block-prior-preamble.c:5:37:    void extern pfn2( ... )
extern-redecl-block-prior-preamble.c:11:6: error: symbol 'pfn' redeclared with different type (different argument counts):
extern-redecl-block-prior-preamble.c:11:6:    void extern [addressable] [toplevel] pfn( ... )
extern-redecl-block-prior-preamble.c:4:37: note: previously declared as:
extern-redecl-block-prior-preamble.c:4:37:    void extern pfn( ... )
 * check-error-end
 */
