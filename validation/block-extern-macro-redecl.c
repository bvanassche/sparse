/*
 * Macro-expanded block-scope extern declarations share the macro invocation's
 * source position and must not collide in NS_BLOCK_EXTERN or duplicate checks.
 */
#define TWO_PROTO() \
	void f1(void) { extern void g(); (void)g; } \
	void f2(void) { extern void g(int); (void)g; }

TWO_PROTO()
extern void g(double);

#define INL_AND_FILE() \
	static inline int helper(int n) { \
		extern int h(int (*)[n]); \
		(void)h; \
		return 0; \
	} \
	extern double h(int);

INL_AND_FILE()

int use(void)
{
	return helper(4);
}

/*
 * check-name: block-extern-macro-redecl
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-vla $file
 *
 * check-error-start
block-extern-macro-redecl.c:10:13: error: symbol 'g' redeclared with different type (incompatible argument 1 (different base types)):
block-extern-macro-redecl.c:10:13:    void extern [addressable] [toplevel] g( ... )
block-extern-macro-redecl.c:9:1: note: previously declared as:
block-extern-macro-redecl.c:9:1:    void extern [addressable] g( ... )
block-extern-macro-redecl.c:20:1: error: symbol 'h' redeclared with different type (incompatible argument 1 (different base types)):
block-extern-macro-redecl.c:20:1:    double extern [addressable] [toplevel] h( ... )
block-extern-macro-redecl.c:20:1: note: previously declared as:
block-extern-macro-redecl.c:20:1:    int extern [signed] h( ... )
 * check-error-end
 */
