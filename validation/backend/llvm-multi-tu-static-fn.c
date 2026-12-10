/*
 * Multi-TU sparse-llvm compilation must keep static functions (both defined
 * and declared) isolated from external functions of the same name in later
 * translation units.
 */
int helper_fn(int x, int y)
{
	return x + y;
}

int call_tu2(void)
{
	return helper_fn(10, 20);
}

int decl_only_fn(int x, int y)
{
	return x * y;
}

/*
 * check-name: llvm-multi-tu-static-fn
 * check-command: sparse-llvm-dis -Wno-decl ./backend/llvm-multi-tu-static-fn-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: define internal i32 @helper_fn\\.static(i32 %ARG1\\.)
 * check-output-contains: call i32 @helper_fn\\.static(i32 10)
 * check-output-contains: define i32 @helper_fn(i32 %ARG1\\., i32 %ARG2\\.)
 * check-output-contains: call i32 @helper_fn(i32 10, i32 20)
 * check-output-contains: declare i32 @decl_only_fn\\.static(i32)
 * check-output-contains: call i32 @decl_only_fn\\.static(i32 1)
 * check-output-contains: define i32 @decl_only_fn(i32 %ARG1\\., i32 %ARG2\\.)
 */
