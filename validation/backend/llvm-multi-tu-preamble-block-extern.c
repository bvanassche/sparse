/*
 * A block-scope extern declaration referencing a file-scope static object
 * declared in an -include preamble has internal linkage and must bind to
 * the current translation unit's single instance (preserving any preamble
 * initializer) instead of creating a split zero-initialized global.
 */
int f2(void)
{
	extern int a;

	return ++a;
}

int g2(void)
{
	return a;
}

int tf2(void)
{
	extern int t;

	return ++t;
}

int tg2(void)
{
	return t;
}

/*
 * check-name: llvm-multi-tu-preamble-block-extern
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-block-extern.inc backend/llvm-multi-tu-preamble-block-extern-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): @a[.0-9]* = private global i32 10,
 * check-output-excludes: @a[.0-9]* = private global i32 0,
 * check-output-pattern(2): @t[.0-9]* = private global i32 0,
 * check-output-pattern(3): \\(i32\\*\\|ptr\\) @a\\.[0-9][0-9]*,
 * check-output-pattern(3): \\(i32\\*\\|ptr\\) @t\\.[0-9][0-9]*,
 */
