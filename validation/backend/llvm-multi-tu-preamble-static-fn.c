/*
 * A static function forward-declared in an -include preamble and defined
 * differently in separate translation units must emit distinct internal
 * LLVM functions instead of dropping TU2's body.
 */
static int helper(int x)
{
	return x + 100;
}

int f2(int x)
{
	return helper(x);
}

/*
 * check-name: llvm-multi-tu-preamble-static-fn
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-static-fn.inc backend/llvm-multi-tu-preamble-static-fn-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): define internal i32 @helper
 * check-output-contains: add i32 .*, 1$
 * check-output-contains: add i32 .*, 100$
 * check-output-contains: call i32 @helper
 */
