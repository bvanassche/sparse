int f(void)
{
	return 0;
}

/*
 * check-name: sparsec-link-error-exit
 * check-command: sparsec -Wno-decl $file -o /dev/null
 * check-exit-value: 1
 * check-error-ignore
 */
