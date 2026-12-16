double test_ld_pun(double x)
{
	union {
		double d;
		long double ld;
	} u;

	u.d = x;
	return (double)u.ld;
}

/*
 * check-name: memops union float format compatibility
 * check-command: test-linearize --arch=x86_64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: load\\.128
 */
