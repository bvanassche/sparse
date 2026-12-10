static int f(void)
{
	return 1.0foo ? 11 : 22;
}

/*
 * check-name: expr-value-hi-clear-number
 * check-command: test-linearize $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$22
 * check-output-excludes: \\$11
 * check-error-start
expr-value-hi-clear-number.c:3:16: error: constant 1.0foo is not a valid number
 * check-error-end
 */
