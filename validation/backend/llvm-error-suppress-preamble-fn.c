/*
 * An expand error in the last symbol of a translation unit must not suppress
 * warnings in preamble static functions emitted afterwards by sparse-llvm.
 */
int (*get2(void))(void)
{
	return pre_div0;
}

int u2(int x)
{
	return pre_shift(x);
}

int bad_last(int x, int y)
{
	switch (x) {
	case y:
		return 1;
	}
	return 0;
}

/*
 * check-name: llvm-error-suppress-preamble-fn
 * check-command: sparse-llvm -Wno-decl -include backend/llvm-error-suppress-preamble-fn.inc backend/llvm-error-suppress-preamble-fn-tu1.inc $file backend/llvm-error-suppress-preamble-fn-tu3.inc
 * check-exit-value: 1
 *
 * check-error-start
command-line: note: in included file (through builtin):
backend/llvm-error-suppress-preamble-fn.inc:3:21: warning: shift too big (40) for type int
backend/llvm-error-suppress-preamble-fn-tu1.inc: note: in included file (through builtin):
backend/llvm-error-suppress-preamble-fn.inc:8:18: warning: division by zero
backend/llvm-error-suppress-preamble-fn.c:18:14: error: Expected constant expression in case statement
backend/llvm-error-suppress-preamble-fn.c: note: in included file (through builtin):
backend/llvm-error-suppress-preamble-fn.inc:3:21: warning: shift too big (40) for type int
backend/llvm-error-suppress-preamble-fn.inc:8:18: warning: division by zero
 * check-error-end
 */
