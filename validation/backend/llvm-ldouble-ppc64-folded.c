long double g_one = 1.0L + 0x1p-80L;
long double g_neg = -(1.0L + 0x1p-80L);
long double g_gap = 0x1p107L + 1.0L;
long double g_max = 0x1p1023L + 0x1p917L;

long double f_ret(void)
{
	return 1.0L + 0x1p-80L;
}

long double f_neg0(void)
{
	return -0.0L;
}

/*
 * check-name: llvm-ldouble-ppc64-folded
 * check-command: sparse-llvm-dis --arch=ppc64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g_one = global ppc_fp128 \\(f0x3AF00000000000003FF0000000000000\\|0xM3FF00000000000003AF0000000000000\\), align 16
 * check-output-contains: @g_neg = global ppc_fp128 \\(f0xBAF0000000000000BFF0000000000000\\|0xMBFF0000000000000BAF0000000000000\\), align 16
 * check-output-contains: @g_gap = global ppc_fp128 \\(f0x3FF000000000000046A0000000000000\\|0xM46A00000000000003FF0000000000000\\), align 16
 * check-output-contains: @g_max = global ppc_fp128 \\(f0x79400000000000007FE0000000000000\\|0xM7FE00000000000007940000000000000\\), align 16
 * check-output-contains: ret ppc_fp128 \\(f0x3AF00000000000003FF0000000000000\\|0xM3FF00000000000003AF0000000000000\\)
 * check-output-contains: ret ppc_fp128 \\(-0\\.000000e+00\\|0xM80000000000000000000000000000000\\)
 */
