/*
 * When a preamble header declares a static inline function with a prototype
 * and defines it with an unprototyped parameter or return type, redeclaring
 * and calling it from a TU must form the composite prototype before inlining.
 */
static inline void pre_fn_param(double (*cb)(double));
static inline double (*pre_fn_ret(void))(double);

static double tu_ok_cb(double x)
{
	return x + 1.0;
}

int call_pre_inlines(void)
{
	pre_fn_param(tu_ok_cb);
	return pre_fn_ret() != (void *)0;
}

/*
 * check-name: extern-redecl-include-inline-composite
 * check-command: sparse -std=gnu11 -Wno-decl -include ./extern-redecl-include-inline-composite.inc $file
 *
 * check-error-start
extern-redecl-include-inline-composite.c: note: in included file (through builtin):
./extern-redecl-include-inline-composite.inc:15:16: warning: incorrect type in return expression (incompatible argument 1 (different base types))
./extern-redecl-include-inline-composite.inc:15:16:    expected double ( * )( ... )
./extern-redecl-include-inline-composite.inc:15:16:    got double ( * )( ... )
 * check-error-end
 */
