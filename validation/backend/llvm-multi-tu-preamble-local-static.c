/*
 * A function-local static object of a static inline function defined in an
 * -include preamble must be instantiated once per translation unit.
 */
int f2(void)
{
	return counter() + counter();
}

/*
 * check-name: llvm-multi-tu-preamble-local-static
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-local-static.inc backend/llvm-multi-tu-preamble-local-static-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: @c = private global i32 5,
 * check-output-contains: @c\\.[0-9][0-9]* = private global i32 5,
 * check-output-pattern(2): \\(i32\\*\\|ptr\\) @c,
 * check-output-pattern(2): \\(i32\\*\\|ptr\\) @c\\.[0-9][0-9]*,
 */
