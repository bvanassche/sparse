/*
 * link_deferred_block_fn() must scan strictly prior declarations after sym's
 * own NS_BLOCK_EXTERN entry so multi-declaration chains report redeclared vs
 * previously declared in chronological order without duplicate diagnostics.
 */
void f1(void) { typeof(int(int)) h; (void)h; }
void f2(void) { typeof(int(double)) h; (void)h; }
void f3(void) { typeof(int(long)) h; (void)h; }

/*
 * check-name: extern-redecl-block-typeof-order
 * check-command: sparse -std=gnu17 -Wno-decl $file
 *
 * check-error-start
extern-redecl-block-typeof-order.c:7:37: error: symbol 'h' redeclared with different type (incompatible argument 1 (different base types)):
extern-redecl-block-typeof-order.c:7:37:    int extern [addressable] [signed] h( ... )
extern-redecl-block-typeof-order.c:6:34: note: previously declared as:
extern-redecl-block-typeof-order.c:6:34:    int extern [addressable] [signed] h( ... )
extern-redecl-block-typeof-order.c:8:35: error: symbol 'h' redeclared with different type (incompatible argument 1 (different base types)):
extern-redecl-block-typeof-order.c:8:35:    int extern [addressable] [signed] h( ... )
extern-redecl-block-typeof-order.c:7:37: note: previously declared as:
extern-redecl-block-typeof-order.c:7:37:    int extern [addressable] [signed] h( ... )
 * check-error-end
 */
