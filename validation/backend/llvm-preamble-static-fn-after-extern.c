/*
 * A static function definition in an -include preamble that follows a
 * referenced declaration with external linkage must not crash sparse-llvm.
 */
int main(void)
{
	return 0;
}

/*
 * check-name: llvm-preamble-static-fn-after-extern
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-preamble-static-fn-after-extern.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret \\(i8\\* bitcast (.*@f to i8\\*)\\|ptr @f\\)$
 * check-output-contains: define internal i32 @f(i32
 * check-output-excludes: ^declare
 */
