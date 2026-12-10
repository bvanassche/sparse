/*
 * Tentative unsized arrays completed via an extern declaration (whether before
 * or after the tentative definition) must upgrade from [0 x T] to the known
 * array length, and stricter alignment on later tentative or extern
 * redeclarations must be applied to the emitted LLVM global.
 */
int c[];
extern int c[4];
int c[];

int a[];
extern int a[4];

int sz_a(void)
{
	return sizeof(a);
}

int x;
_Alignas(32) int x;

int al_x(void)
{
	return _Alignof(x);
}

int y;
extern _Alignas(64) int y;

int al_y(void)
{
	return _Alignof(y);
}

/*
 * check-name: llvm-tentative-upgrade-align
 * check-command: sparse-llvm-dis -std=c11 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @c = global \\[4 x i32\\] zeroinitializer
 * check-output-contains: @a = global \\[4 x i32\\] zeroinitializer
 * check-output-contains: @x = global i32 0, align 32
 * check-output-contains: @y = global i32 0, align 64
 */
