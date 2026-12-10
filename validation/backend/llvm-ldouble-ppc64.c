long double ld1 = 1.5L;
long double ld2 = 0.1L;

long double add_ld(long double a, long double b)
{
	return a + b;
}

/*
 * check-name: llvm-ldouble-ppc64
 * check-command: sparse-llvm-dis -Wno-decl --arch=ppc64 $file
 *
 * check-output-ignore
 * check-output-contains: @ld1 = global ppc_fp128 \\(1\\.500000e+00\\|0xM3FF80000000000000000000000000000\\), align 16
 * check-output-contains: @ld2 = global ppc_fp128 \\(f0x00000000000000003FB999999999999A\\|0xM3FB999999999999A0000000000000000\\), align 16
 * check-output-contains: fadd ppc_fp128 %ARG1\\., %ARG2\\.
 */
