int f(void)
{
	return 0;
}

/*
 * check-name: sparsec-o-missing-arg
 * check-command: sparsec -o
 * check-exit-value: 1
 *
 * check-error-start
sparsec: missing filename after '-o'
 * check-error-end
 */
