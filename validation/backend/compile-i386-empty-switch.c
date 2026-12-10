/*
 * An empty switch expression must not cause a NULL pointer dereference in
 * emit_switch_statement().
 */
int empty_switch(void)
{
	switch () {
	case 0:
		return 0;
	default:
		return 1;
	}
}

/*
 * check-name: compile-i386-empty-switch
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-error-start
backend/compile-i386-empty-switch.c:7:17: error: an expression is expected before ')'
 * check-error-end
 */
