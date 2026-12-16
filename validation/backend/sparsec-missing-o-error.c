int f(void)
{
	return 0;
}

/*
 * check-name: sparsec-missing-o-error
 * check-command: sparsec -Wno-decl -c $file
 * check-exit-value: 1
 *
 * check-output-start
sparsec: no output file
 * check-output-end
 */
