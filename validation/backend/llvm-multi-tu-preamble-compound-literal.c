/*
 * Anonymous static-storage compound literals defined in an -include preamble
 * (both file-scope compound literals referenced by static initializers and
 * C23 static compound literals inside preamble functions) must be isolated
 * per translation unit instead of sharing a single LLVM global across TUs.
 */
int f2(void)
{
	return p[0] + pp[0][0] + ++(*get_cl()) + ++(*get_cl_inline()) +
	       ++(*get_cl_ptr());
}

/*
 * check-name: llvm-multi-tu-preamble-compound-literal
 * check-command: sparse-llvm-dis -std=c23 -Wno-decl -include backend/llvm-multi-tu-preamble-compound-literal.inc backend/llvm-multi-tu-preamble-compound-literal-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): global \\[2 x i32\\] \\[i32 10, i32 20\\],
 * check-output-pattern(2): global \\[2 x i32\\] \\[i32 30, i32 40\\],
 * check-output-pattern(2): private global i32 20,
 * check-output-pattern(2): private global i32 25,
 * check-output-pattern(2): private global i32 35,
 * check-output-contains: @p = private global \\(i32\\* .*@\\.anon[^.0-9]\\|ptr @\\.anon,\\)
 * check-output-contains: @p\\.[0-9][0-9]* = private global \\(i32\\* .*@\\.anon\\.[1-9][0-9]*[^0-9]\\|ptr @\\.anon\\.[1-9][0-9]*,\\)
 * check-output-excludes: @p\\.[0-9][0-9]* = private global \\(i32\\* .*@\\.anon[^.0-9]\\|ptr @\\.anon,\\)
 * check-output-contains: @q = private global \\(i32\\*\\|ptr\\) @\\.anon\\(\\.[0-9][0-9]*\\)\\?,
 * check-output-contains: @q\\.[0-9][0-9]* = private global \\(i32\\*\\|ptr\\) @\\.anon\\.[1-9][0-9]*,
 */
