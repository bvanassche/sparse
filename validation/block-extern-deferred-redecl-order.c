/*
 * Deferred block-scope function declarations inside static inline functions
 * must preserve their original declaration-order slot in ident->symbols when
 * uninlined so later incompatible declarations report newer vs older in source
 * order and do not skip intermediate conflicts.
 */
static inline void f1(int n)
{
	typeof(*(int (*)(char (*)[n]))0) foo;
	(void)foo;
}
extern long foo(void);
extern double foo(void);
void (*fp1)(int) = f1;

static inline void f2(int n)
{
	typeof(*(int (*)(char (*)[n]))0) bar;
	(void)bar;
}
double bar(void)
{
	return 0.0;
}
void (*fp2)(int) = f2;

/*
 * check-name: block-extern-deferred-redecl-order
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla $file
 *
 * check-error-start
block-extern-deferred-redecl-order.c:21:8: error: symbol 'bar' redeclared with different type (different argument counts):
block-extern-deferred-redecl-order.c:21:8:    double extern [addressable] [toplevel] bar( ... )
block-extern-deferred-redecl-order.c:18:42: note: previously declared as:
block-extern-deferred-redecl-order.c:18:42:    int extern [signed] bar( ... )
block-extern-deferred-redecl-order.c:12:13: error: symbol 'foo' redeclared with different type (different argument counts):
block-extern-deferred-redecl-order.c:12:13:    long extern [addressable] [signed] [toplevel] foo( ... )
block-extern-deferred-redecl-order.c:9:42: note: previously declared as:
block-extern-deferred-redecl-order.c:9:42:    int extern [addressable] [signed] foo( ... )
block-extern-deferred-redecl-order.c:13:15: error: symbol 'foo' redeclared with different type (different base types):
block-extern-deferred-redecl-order.c:13:15:    double extern [addressable] [toplevel] foo( ... )
block-extern-deferred-redecl-order.c:12:13: note: previously declared as:
block-extern-deferred-redecl-order.c:12:13:    long extern [addressable] [signed] [toplevel] foo( ... )
 * check-error-end
 */
