union U {
	double d;
	long b;
};

extern union U g_u_ext;
const void *ref_u(void)
{
	return &g_u_ext;
}
union U g_u_ext = { .d = 1.5 };
union U g_u_nonstatic = { .d = 1.5 };

int g_tgt;
extern unsigned _BitInt(70) g_bi_ext;
const void *ref_bi(void)
{
	return &g_bi_ext;
}
unsigned _BitInt(70) g_bi_ext =
	(unsigned _BitInt(70))(__UINTPTR_TYPE__)&g_tgt;
unsigned _BitInt(70) g_bi_nonstatic =
	(unsigned _BitInt(70))(__UINTPTR_TYPE__)&g_tgt;

/*
 * check-name: llvm-union-scalar-init-fallback
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g_u_ext = global %union\\.U zeroinitializer
 * check-output-contains: @g_u_nonstatic = global %union\\.U zeroinitializer
 * check-output-contains: @g_bi_ext = global i128 0
 * check-output-contains: @g_bi_nonstatic = global i128 0
 * check-output-excludes: @g_u_ext = external
 * check-output-excludes: @g_bi_ext = external
 * check-error-ignore
 */
