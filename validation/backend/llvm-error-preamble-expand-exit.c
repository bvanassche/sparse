/*
 * An expand error while compiling an -include preamble must make sparse-llvm
 * stop immediately and exit with a non-zero status without compiling any
 * translation unit or writing any bitcode.
 */
int bad_tu(void)
{
	return undef_tu;
}

/*
 * check-name: llvm-error-preamble-expand-exit
 * check-command: sparse-llvm -Wno-decl -include backend/llvm-error-preamble-expand-exit.inc $file
 * check-exit-value: 1
 *
 * check-error-start
command-line: note: in included file (through builtin):
backend/llvm-error-preamble-expand-exit.inc:4:14: error: Expected constant expression in case statement
 * check-error-end
 */
