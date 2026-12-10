/*
 * A preamble static inline function that is called but not inlined in one
 * translation unit, either through a later non-inline redeclaration or
 * through recursion, must be defined in that translation unit and must not
 * be shared with the copy that another translation unit defines.
 */
static int helper(int x)
{
	return x + 100;
}
int (*fp2)(int) = wrap;
int (*fp2b)(int) = wrap2;

/*
 * check-name: llvm-multi-tu-preamble-inline-redecl
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-inline-redecl.inc backend/llvm-multi-tu-preamble-inline-redecl-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: @fp2 = global \\(.*\\*\\|ptr\\) @wrap\\.[0-9][0-9]*,
 * check-output-contains: @fp2b = global \\(.*\\*\\|ptr\\) @wrap2\\.[0-9][0-9]*,
 * check-output-contains: define internal i32 @wrap2(i32
 * check-output-contains: define internal i32 @wrap\\.[0-9][0-9]*(i32
 * check-output-contains: define internal i32 @wrap2\\.[0-9][0-9]*(i32
 * check-output-pattern(1): call i32 @wrap2\\.[0-9][0-9]*(i32
 * check-output-pattern(3): call i32 @helper(i32
 * check-output-pattern(2): call i32 @helper\\.[0-9][0-9]*(i32
 * check-output-excludes: declare i32 @wrap2
 */
