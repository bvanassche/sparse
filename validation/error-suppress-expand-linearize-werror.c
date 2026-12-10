/*
 * An error reported while expanding or linearizing a function must only
 * suppress the subsequent warnings for that function and not those for the
 * functions that are expanded and linearized after it. -Wsparse-error
 * turns these warnings into errors and makes sparse exit with status 1.
 */
static void cleanup_int(int *p)
{
	(void)p;
}

void bad(int c)
{
	if (c)
		__context__(1);
	goto out;
	{
		int x __attribute__((cleanup(cleanup_int))) = 0;
out:
		(void)x;
	}
}

void imbalance(int c)
{
	if (c)
		__context__(1);
}

int div0(void)
{
	return 1 / 0;
}

/*
 * check-name: error-suppress-expand-linearize-werror
 * check-command: sparse -Wno-decl -Wsparse-error $file
 * check-exit-value: 1
 *
 * check-error-start
error-suppress-expand-linearize-werror.c:16:9: error: jump bypasses initialization of variable 'x' with cleanup attribute
error-suppress-expand-linearize-werror.c:16:9: error: context imbalance in 'bad' - different lock contexts for basic block
error-suppress-expand-linearize-werror.c:26:9: error: context imbalance in 'imbalance' - wrong count at exit
error-suppress-expand-linearize-werror.c:32:18: error: division by zero
 * check-error-end
 */
