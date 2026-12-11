int sel_double(double d)
{
	return d ? 1 : 0;
}

int sel_float(float f)
{
	return f ? 1 : 0;
}

int sel_long(long x)
{
	return x ? 1 : 0;
}

int cse_same_itype(long x)
{
	int c1 = x ? 1 : 0;
	int c2 = x != 0;

	return c1 + c2;
}

int cse_diff_itype(long x)
{
	int c1 = x ? 1 : 0;
	int c2 = (int)x != 0;

	return c1 + c2;
}

/*
 * check-name: llvm-sel-cmp-itype
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: fcmp une double %ARG1\\., 0\\.000000e
 * check-output-contains: fcmp une float %ARG1\\., 0\\.000000e
 * check-output-pattern(4): icmp ne i64
 * check-output-contains: add i32 %R15\\.1, %R15\\.1
 * check-output-contains: and i64 %ARG1\\., 4294967295
 */
