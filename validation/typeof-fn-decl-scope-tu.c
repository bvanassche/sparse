/*
 * Verify MOD_EXTERN, file_scope rebinding, and MOD_ADDRESSABLE handling for
 * typeof(f), typeof(*fp), inline typeof(*fp), and extern inline typeof(*fp).
 */
int f_base(int);
static int (*fp_base)(int);

typeof(f_base) g_fn;
typeof(*fp_base) g_fp;
double g_fn;
double g_fp;

/* Isolated from TU1's inline typeof(*tu1_fp) tu1_iso */
double tu1_iso(double x)
{
	return x;
}

/* Rebinds bare preamble inline declaration vs TU2 definition */
static double pre_ext_inl(int x);
double pre_bare_inl(double x)
{
	return x;
}

static void check_block_fn_attrs(void)
{
	_Alignas(16) extern typeof(f_base) b_align;
	_Thread_local extern typeof(f_base) b_tls;
	constexpr typeof(f_base) b_ce;
}

/*
 * check-name: typeof-fn-decl-scope-tu
 * check-command: sparse -std=gnu23 -Wno-decl -include ./typeof-fn-decl-scope-tu.inc ./typeof-fn-decl-scope-tu-tu1.inc $file
 *
 * check-error-start
typeof-fn-decl-scope-tu.c:21:8: warning: multiple definitions for function 'pre_bare_inl'
typeof-fn-decl-scope-tu.c: note: in included file (through builtin):
./typeof-fn-decl-scope-tu.inc:4:12:  the previous one is here
typeof-fn-decl-scope-tu.c:10:8: error: symbol 'g_fn' redeclared with different type (different base types):
typeof-fn-decl-scope-tu.c:10:8:    double [addressable] [toplevel] g_fn
typeof-fn-decl-scope-tu.c:8:16: note: previously declared as:
typeof-fn-decl-scope-tu.c:8:16:    int extern [addressable] [signed] [toplevel] g_fn( ... )
typeof-fn-decl-scope-tu.c:11:8: error: symbol 'g_fp' redeclared with different type (different base types):
typeof-fn-decl-scope-tu.c:11:8:    double [addressable] [toplevel] g_fp
typeof-fn-decl-scope-tu.c:9:18: note: previously declared as:
typeof-fn-decl-scope-tu.c:9:18:    int extern [addressable] [signed] [toplevel] g_fp( ... )
typeof-fn-decl-scope-tu.c:20:15: error: symbol 'pre_ext_inl' redeclared with different type (different base types):
typeof-fn-decl-scope-tu.c:20:15:    double static [toplevel] pre_ext_inl( ... )
./typeof-fn-decl-scope-tu.inc:2:31: note: previously declared as:
./typeof-fn-decl-scope-tu.inc:2:31:    int extern inline [signed] [toplevel] pre_ext_inl( ... )
typeof-fn-decl-scope-tu.c:21:8: error: symbol 'pre_bare_inl' redeclared with different type (incompatible argument 1 (different base types)):
typeof-fn-decl-scope-tu.c:21:8:    double extern [addressable] [toplevel] pre_bare_inl( ... )
./typeof-fn-decl-scope-tu.inc:4:12: note: previously declared as:
./typeof-fn-decl-scope-tu.inc:4:12:    int extern inline [addressable] [signed] [toplevel] pre_bare_inl( ... )
typeof-fn-decl-scope-tu.c:28:44: error: alignment specified for function 'b_align'
typeof-fn-decl-scope-tu.c:29:45: error: function 'b_tls' cannot be thread-local
typeof-fn-decl-scope-tu.c:30:34: error: function 'b_ce' cannot be declared constexpr
 * check-error-end
 */
