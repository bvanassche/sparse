/*
 * A parse or evaluation error in an -include preamble must make sparse-llvm
 * exit with a non-zero status without crashing, compiling the preamble, or
 * writing any bitcode.
 */
int ok(void)
{
	return 0;
}

/*
 * check-name: llvm-error-preamble-init-exit
 * check-command: sparse-llvm -Wno-decl -include backend/llvm-error-preamble-init-exit.inc $file
 * check-exit-value: 1
 *
 * check-error-start
command-line: note: in included file (through builtin):
backend/llvm-error-preamble-init-exit.inc:1:9: error: undefined identifier 'bogus'
 * check-error-end
 */
