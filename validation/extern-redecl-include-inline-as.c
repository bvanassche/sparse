/*
 * Deferred duplicate checks in a -include preamble must check redeclared
 * inline function types without prematurely evaluating their bodies before
 * the translation unit completes forward-declared tags.
 */
struct sf {
	int x;
} __as1;

void test_warns(void)
{
	assign_sv();
	assign_gp();
	(void)cast_sv();
}

int test_errors(int c)
{
	(void)cond_gp(c);
	return cmp_gp();
}

void (*take_ool(void))(void)
{
	return assign_ool;
}

/*
 * check-name: extern-redecl-include-inline-as
 * check-command: sparse -std=gnu11 -Wno-decl -Wcast-from-as -include ./extern-redecl-include-inline-as.inc $file
 *
 * check-error-start
command-line: note: in included file (through builtin):
./extern-redecl-include-inline-as.inc:48:20: error: symbol 'conflict_fn' redeclared with different type (different base types):
./extern-redecl-include-inline-as.inc:48:20:    void *static inline [toplevel] conflict_fn( ... )
./extern-redecl-include-inline-as.inc:44:19: note: previously declared as:
./extern-redecl-include-inline-as.inc:44:19:    int *static inline [toplevel] conflict_fn( ... )
extern-redecl-include-inline-as.c: note: in included file (through builtin):
./extern-redecl-include-inline-as.inc:40:12: warning: incorrect type in assignment (different address spaces)
./extern-redecl-include-inline-as.inc:40:12:    expected void *extern [addressable] [toplevel] vp
./extern-redecl-include-inline-as.inc:40:12:    got struct sf <asn:1> *
./extern-redecl-include-inline-as.inc:10:12: warning: incorrect type in assignment (different address spaces)
./extern-redecl-include-inline-as.inc:10:12:    expected void *extern [addressable] [toplevel] vp
./extern-redecl-include-inline-as.inc:10:12:    got struct sf <asn:1> *
./extern-redecl-include-inline-as.inc:16:12: warning: incorrect type in assignment (different address spaces)
./extern-redecl-include-inline-as.inc:16:12:    expected void *extern [addressable] [toplevel] vp
./extern-redecl-include-inline-as.inc:16:12:    got struct sf <asn:1> *extern [addressable] [toplevel] gp
./extern-redecl-include-inline-as.inc:34:17: warning: cast removes address space '<asn:1>' of expression
./extern-redecl-include-inline-as.inc:28:18: error: incompatible types in conditional expression (different address spaces):
./extern-redecl-include-inline-as.inc:28:18:    struct sf <asn:1> *
./extern-redecl-include-inline-as.inc:28:18:    void *
./extern-redecl-include-inline-as.inc:22:19: error: incompatible types in comparison expression (different base types):
./extern-redecl-include-inline-as.inc:22:19:    struct sf <asn:1> *
./extern-redecl-include-inline-as.inc:22:19:    void *
 * check-error-end
 */
