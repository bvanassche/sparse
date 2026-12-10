/*
 * Block-scope extern declarations inheriting internal linkage inside preamble
 * static and static inline functions must reset their cached LLVM global
 * between translation units so each translation unit binds to its own static
 * global instance (preserving preamble initializers and sharing a single
 * instance with file-scope references in the same translation unit).
 */
int f2_g(void)
{
	return bump_g();
}

int f2_ig(void)
{
	return ibump_g();
}

int f2_cig(void)
{
	return call_ibump_g();
}

int f2_get_g(void)
{
	return g;
}

int f2_t(void)
{
	return bump_t();
}

int f2_get_t(void)
{
	return t;
}

struct S *f2_pst(void)
{
	return iget_p_st();
}

struct S *f2_st(void)
{
	return &st;
}

/*
 * check-name: llvm-multi-tu-preamble-fn-block-extern
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-fn-block-extern.inc backend/llvm-multi-tu-preamble-fn-block-extern-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): @g[.0-9]* = private global i32 10,
 * check-output-excludes: @g[.0-9]* = private global i32 0,
 * check-output-pattern(7): \\(i32\\*\\|ptr\\) @g\\.[0-9][0-9]*,
 * check-output-pattern(2): @t[.0-9]* = private global i32 0,
 * check-output-pattern(3): \\(i32\\*\\|ptr\\) @t\\.[0-9][0-9]*,
 * check-output-pattern(2): @st[.0-9]* = private global %struct\\.S zeroinitializer,
 * check-output-pattern(2): \\(%struct\\.S\\*\\|ptr\\) @st\\.[0-9][0-9]*
 */
