/*
 * Probing a VLA dimension that contains a sub-expression error must not emit
 * the error a second time when evaluate_sizeof() re-evaluates the live bound.
 */
int check_vla_single_error(int n)
{
	return (int)sizeof(int[(undeclared_var, n)]);
}

/*
 * check-name: reexam-probe-vla-error
 * check-command: sparse -Wno-decl -Wno-vla $file
 *
 * check-error-start
reexam-probe-vla-error.c:7:33: error: undefined identifier 'undeclared_var'
 * check-error-end
 */
