/*
 * An expand error in one -include preamble function must not suppress
 * warnings in subsequent preamble functions when compiling a translation
 * unit.
 */
int pfe_ok(void)
{
	return 0;
}

/*
 * check-name: compile-i386-preamble-fn-error-reset
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-preamble-fn-error-reset.inc $file
 *
 * check-output-ignore
 * check-output-excludes: ^pfe_f2:
 * check-error-start
command-line: note: in included file (through builtin):
backend/compile-i386-preamble-fn-error-reset.inc:4:14: error: Expected constant expression in case statement
backend/compile-i386-preamble-fn-error-reset.inc:11:18: warning: division by zero
 * check-error-end
 */
