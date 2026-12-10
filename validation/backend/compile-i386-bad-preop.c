/*
 * Taking the address of a non-lvalue leaves an EXPR_PREOP('&') in the AST
 * after reporting a semantic error; emit_regular_preop() must not abort.
 */
int bad_addrof(void)
{
	int *p = &1;
	return *p;
}

/*
 * check-name: compile-i386-bad-preop
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-error-start
backend/compile-i386-bad-preop.c:7:18: error: not addressable
 * check-error-end
 */
