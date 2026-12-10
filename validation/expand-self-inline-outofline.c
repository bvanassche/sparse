/*
 * A recursive inline function is not inlined into its own out-of-line copy.
 * Hence, the division below is not known to be a division by zero.
 */
static inline int f(int n)
{
	if (n == 0)
		return 1 / n;
	return f(0);
}

static int (*fp)(int) = f;

/*
 * check-name: expand-self-inline-outofline
 * check-command: test-linearize $file
 *
 * check-output-ignore
 * check-output-contains: call\\.32 .*f, \\$0
 */
