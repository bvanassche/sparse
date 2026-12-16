static void f(void)
{
	(void)_Generic(, int: 1);
	(void)_Generic(, default: 1);
	(void)_Generic();
}

/*
 * check-name: c11-generic-missing-control-error
 * check-command: sparse -std=c23 -Wsparse-error -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
c11-generic-missing-control-error.c:3:24: error: expected expression after '('
c11-generic-missing-control-error.c:4:24: error: expected expression after '('
c11-generic-missing-control-error.c:5:24: error: expected expression after '('
 * check-error-end
 */
