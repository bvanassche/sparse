/*
 * An expand error in one -include preamble object must not suppress
 * warnings in subsequent preamble objects when compiling a translation
 * unit.
 */
int poe_ok(void)
{
	return 0;
}

/*
 * check-name: compile-i386-preamble-obj-error-reset
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-preamble-obj-error-reset.inc $file
 *
 * check-output-ignore
 * check-error-start
backend/compile-i386-preamble-obj-error-reset.c: note: in included file (through builtin):
backend/compile-i386-preamble-obj-error-reset.inc:2:40: error: Expected constant expression in case statement
backend/compile-i386-preamble-obj-error-reset.inc:3:18: warning: division by zero
 * check-error-end
 */
