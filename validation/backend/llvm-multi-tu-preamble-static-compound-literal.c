/*
 * A static compound literal in a preamble static inline function is a single
 * object per translation unit. Each translation unit must use one global for
 * it, both from the copy of the preamble function that calls the inline
 * function and from the copies inlined in that translation unit.
 */
int t2(void)
{
	return (pre_caller() == pre_get_static()) + *tu_get_static();
}

/*
 * check-name: llvm-multi-tu-preamble-static-compound-literal
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-static-compound-literal.inc backend/llvm-multi-tu-preamble-static-compound-literal-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): = private global i32 10,
 * check-output-pattern(2): = private global i32 20,
 */
