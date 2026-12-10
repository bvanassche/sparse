/*
 * Static functions defined in an -include preamble, including address-taken
 * static inline functions, must be emitted once per translation unit such
 * that each copy accesses the static objects and calls the static functions
 * of its own translation unit.
 */
static int helper(int x)
{
	return x + 100;
}
int (*fp2)(void) = get_si;
int f2(int x)
{
	s = 55;
	return get_s() + fp2() + mid(x);
}

/*
 * check-name: llvm-multi-tu-preamble-static-fn-data
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-static-fn-data.inc backend/llvm-multi-tu-preamble-static-fn-data-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: @fp1 = global \\(.*\\*\\|ptr\\) @get_si,
 * check-output-contains: @fp2 = global \\(.*\\*\\|ptr\\) @get_si\\.[0-9][0-9]*,
 * check-output-contains: define internal i32 @get_s()
 * check-output-contains: define internal i32 @get_s\\.[0-9][0-9]*()
 * check-output-contains: define internal i32 @mid(i32
 * check-output-contains: define internal i32 @mid\\.[0-9][0-9]*(i32
 * check-output-contains: call i32 @get_s\\.[0-9][0-9]*()
 * check-output-contains: call i32 @mid\\.[0-9][0-9]*(i32
 * check-output-pattern(2): load i32, \\(i32\\*\\|ptr\\) @s,
 * check-output-pattern(2): load i32, \\(i32\\*\\|ptr\\) @s\\.[0-9][0-9]*,
 * check-output-pattern(1): call i32 @helper(i32
 * check-output-pattern(1): call i32 @helper\\.[0-9][0-9]*(i32
 * check-output-excludes: ^declare
 */
