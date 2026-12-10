int f(int n)
{
	int vla[n];

	return _Generic(vla, int *: 1, default: 0);
}

/*
 * check-name: c11-generic-vla-array
 * check-command: test-linearize -std=c11 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$1
 *
 * check-error-start
c11-generic-vla-array.c:3:17: warning: Variable length array is used.
 * check-error-end
 */
