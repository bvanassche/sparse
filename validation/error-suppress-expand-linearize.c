/*
 * An error reported while expanding or linearizing a function must only
 * suppress the subsequent warnings for that function and not those for the
 * functions that are expanded and linearized after it.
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
 * check-name: error-suppress-expand-linearize
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
error-suppress-expand-linearize.c:15:9: error: jump bypasses initialization of variable 'x' with cleanup attribute
error-suppress-expand-linearize.c:25:9: warning: context imbalance in 'imbalance' - wrong count at exit
error-suppress-expand-linearize.c:31:18: warning: division by zero
 * check-error-end
 */
