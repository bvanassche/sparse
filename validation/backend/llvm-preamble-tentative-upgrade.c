/*
 * Tentative unsized arrays and scalars emitted from an -include preamble must
 * be upgraded when completed or over-aligned by non-defining extern
 * declarations in the main translation unit (whether referenced or not).
 */
extern int a[4];
extern _Alignas(64) int x;
extern int b[6];
extern _Alignas(32) int y;

int *p = a;
int f(void)
{
	return a[3] + x;
}

/*
 * check-name: llvm-preamble-tentative-upgrade
 * check-command: sparse-llvm-dis -std=c11 -Wno-decl -include backend/llvm-preamble-tentative-upgrade.inc $file
 *
 * check-output-ignore
 * check-output-contains: @a = global \\[4 x i32\\] zeroinitializer, align 4
 * check-output-contains: @x = global i32 0, align 64
 * check-output-contains: @b = global \\[6 x i32\\] zeroinitializer, align 4
 * check-output-contains: @y = global i32 0, align 32
 */
