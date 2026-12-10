static int g;

static int f(int *p)
{
	int x = g;

	g = *p;
	return x + (&g != p);
}

/*
 * check-name: dissect-mode-nul
 * check-command: test-dissect $file
 *
 * check-output-ignore
 * check-output-contains: f  *-r-   v g
 * check-output-contains: f  *-w-   v g
 * check-output-contains: f  *--r . v p
 * check-output-contains: f  *r--   v g
 */
