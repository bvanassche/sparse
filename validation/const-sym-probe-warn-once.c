int * __attribute__((noderef)) gp;

void f(void)
{
	const int k = *gp;
	int arr[1 + k];

	(void)arr;
}

/*
 * check-name: const-sym-probe-warn-once
 * check-command: sparse -Wno-decl -Wno-vla $file
 *
 * check-error-start
const-sym-probe-warn-once.c:5:24: warning: dereference of noderef expression
 * check-error-end
 */
