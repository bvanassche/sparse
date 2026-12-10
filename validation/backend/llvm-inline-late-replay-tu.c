/*
 * Preamble static inline functions accessed only during expansion must be
 * emitted as distinct internal LLVM definitions in each translation unit with
 * that translation unit's own inline callee definitions.
 */
static inline int tu_hook(int x)
{
	return x + 1000;
}

int f3(int x)
{
	return caller(x) + rec(1) + pure_caller(x);
}

/*
 * check-name: llvm-inline-late-replay-tu
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-inline-late-replay-tu.inc backend/llvm-inline-late-replay-tu-tu1.inc backend/llvm-inline-late-replay-tu-tu2.inc $file
 *
 * check-output-ignore
 * check-output-pattern(3): define internal i32 @leaf
 * check-output-pattern(3): define internal i32 @rec
 * check-output-pattern(3): define internal i32 @pure_leaf
 * check-output-contains: add i32 .*, 11$
 * check-output-contains: add i32 .*, 101$
 * check-output-contains: add i32 .*, 1001$
 * check-output-contains: add i32 .*, 10$
 * check-output-contains: add i32 .*, 100$
 * check-output-contains: add i32 .*, 1000$
 * check-output-excludes: ^declare
 */
