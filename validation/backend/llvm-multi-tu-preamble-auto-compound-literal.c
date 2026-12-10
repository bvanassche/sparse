/*
 * Automatic compound literals inside a static function defined in an -include
 * preamble must have their initialized flag cleared before re-linearizing the
 * function for subsequent translation units, even after optimize() has
 * cleared symbol pseudos.
 */
int o3(void)
{
	return get_only();
}

int b3(int i)
{
	return get_both(i);
}

/*
 * check-name: llvm-multi-tu-preamble-auto-compound-literal
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-auto-compound-literal.inc backend/llvm-multi-tu-preamble-auto-compound-literal-tu1.inc backend/llvm-multi-tu-preamble-auto-compound-literal-tu2.inc $file
 *
 * check-output-ignore
 * check-output-pattern(3): ret i32 6$
 * check-output-pattern(3): store i32 100,
 * check-output-pattern(3): store i32 200,
 * check-output-pattern(3): add i32 .*, 6$
 * check-output-excludes: ret i32 0$
 */
