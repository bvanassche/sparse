/*
 * An error reported while expanding a function of the last translation
 * unit must make sparse-llvm exit with a non-zero status without writing
 * any bitcode.
 */
int f(int x, int y)
{
	switch (x) {
	case y:
		return 1;
	}
	return 0;
}

/*
 * check-name: llvm-error-expand-exit
 * check-command: sparse-llvm -Wno-decl backend/llvm-error-expand-exit-tu1.inc $file
 * check-exit-value: 1
 *
 * check-error-start
backend/llvm-error-expand-exit.c:9:14: error: Expected constant expression in case statement
 * check-error-end
 */
