#ifndef TENTATIVE_PREAMBLE_ERR
#define TENTATIVE_PREAMBLE_ERR
struct pre_err;
struct pre_err pre_err_obj;
#else
int dummy_tu(void)
{
	return 0;
}
#endif

/*
 * check-name: tentative-incomplete-include-err
 * check-description: A tentative definition in the -include preamble whose
 *	type is never completed in the translation unit must be reported.
 * check-command: sparse -Wno-decl -include $file $file
 *
 * check-error-start
tentative-incomplete-include-err.c: note: in included file (through builtin):
tentative-incomplete-include-err.c:4:16: error: storage size of 'pre_err_obj' isn't known
 * check-error-end
 */
