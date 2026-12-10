/*
 * Referencing an outer prototype parameter from a nested prototype scope
 * inside an inline function must not falsely mark the declaration
 * context-dependent (suppressing real redeclaration conflicts), whereas
 * referencing an enclosing inline function's own parameter still must.
 */
static inline void foo_nested(void)
{
	extern void bar_bad(int n, void (*cb)(typeof(n) m));
	(void)bar_bad;
}

void bar_bad(short n, void (*cb)(int m))
{
	(void)n;
	(void)cb;
}

/* Positive control: enclosing inline param IS context-dependent. */
static inline void foo_ctx_param(int x)
{
	extern void baz_ok(typeof(x) n, void (*cb)(typeof(n) m));
	(void)baz_ok;
}

/*
 * check-name: extern-redecl-block-inline-nested-proto
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
extern-redecl-block-inline-nested-proto.c:13:6: error: symbol 'bar_bad' redeclared with different type (incompatible argument 1 (different type sizes)):
extern-redecl-block-inline-nested-proto.c:13:6:    void extern [addressable] [toplevel] bar_bad( ... )
extern-redecl-block-inline-nested-proto.c:9:21: note: previously declared as:
extern-redecl-block-inline-nested-proto.c:9:21:    void extern bar_bad( ... )
 * check-error-end
 */
