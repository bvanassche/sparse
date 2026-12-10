/*
 * Floating-point conditions in conditional expressions and branches must use
 * fcmp une against 0.0 (so NaN tests true and +/-0.0 test false) instead of
 * LLVMBuildIsNotNull(), which emits an invalid integer icmp on float values.
 */

int sel_f(float x)
{
	return x ? 1 : 2;
}

int sel_d(double x)
{
	return x ? 1 : 2;
}

int sel_q(_Float128 x)
{
	return x ? 1 : 2;
}

int br_d(double x, int *p)
{
	if (x)
		return *p;
	return 0;
}

int br_q(_Float128 x, int *p)
{
	if (x)
		return *p;
	return 0;
}

/*
 * check-name: llvm-float-cond
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: fcmp une float .*, 0\\.000000e+00
 * check-output-contains: fcmp une double .*, 0\\.000000e+00
 * check-output-contains: fcmp une fp128 .*, \\(0\\.000000e+00\\|0xL0*$\\)
 * check-output-excludes: icmp ne float
 * check-output-excludes: icmp ne double
 * check-output-excludes: icmp ne fp128
 */
