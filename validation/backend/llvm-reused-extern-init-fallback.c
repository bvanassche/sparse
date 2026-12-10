/*
 * If a global declaration is created first as external and its non-extern
 * definition has a non-constant initializer that fails conversion,
 * sparse-llvm must fall back to a zeroinitializer on the reused global so
 * the LLVM module remains consistent.
 */
extern int g_reused[2];

int *use_reused(void)
{
	return g_reused;
}

extern int nv;
int g_reused[2] = { nv, 2 };

/*
 * check-name: llvm-reused-extern-init-fallback
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^@g_reused = global \\[2 x i32\\] zeroinitializer
 *
 * check-error-start
backend/llvm-reused-extern-init-fallback.c:15:21: warning: can't initialize type: int
backend/llvm-reused-extern-init-fallback.c:15:19: warning: can't initialize type: int [addressable] [toplevel] g_reused[2]
 * check-error-end
 */
