static void f1(void)
{
	typeof(*(int (*)(void))0) g;
}

static void f2(void)
{
	extern long (*g(void))[({ 1; })];
}

/*
 * check-name: later block-extern catches earlier deferred typeof conflict
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
extern-redecl-block-typeof-after.c:8:21: error: symbol 'g' redeclared with different type (different base types):
extern-redecl-block-typeof-after.c:8:21:    long ( *extern g( ... ) )[1]
extern-redecl-block-typeof-after.c:3:35: note: previously declared as:
extern-redecl-block-typeof-after.c:3:35:    int extern [signed] g( ... )
 * check-error-end
 */
