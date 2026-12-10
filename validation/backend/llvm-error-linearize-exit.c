/*
 * An error reported while linearizing a function must make sparse-llvm
 * exit with a non-zero status without writing any bitcode.
 */
static void cleanup_int(int *p)
{
	(void)p;
}

void bad(void)
{
	goto out;
	{
		int x __attribute__((cleanup(cleanup_int))) = 0;
out:
		(void)x;
	}
}

/*
 * check-name: llvm-error-linearize-exit
 * check-command: sparse-llvm -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
backend/llvm-error-linearize-exit.c:12:9: error: jump bypasses initialization of variable 'x' with cleanup attribute
 * check-error-end
 */
