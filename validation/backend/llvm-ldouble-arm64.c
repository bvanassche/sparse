long double ld1 = 1.5L;
long double ld_hex = 0x1.23456789abcdef123456p+3L;

long double add_ld(long double a, long double b)
{
	return a + b;
}

/*
 * check-name: llvm-ldouble-arm64
 * check-command: sparse-llvm-dis -Wno-decl --arch=arm64 $file
 *
 * check-output-ignore
 * check-output-contains: @ld1 = global fp128 \\(1\\.500000e+00\\|1\\.5\\|0xL00000000000000003FFF800000000000\\), align 16
 * check-output-contains: @ld_hex = global fp128 \\(f0x400223456789ABCDEF12000000000000\\|0xLEF12000000000000400223456789ABCD\\), align 16
 * check-output-contains: fadd fp128 %ARG1\\., %ARG2\\.
 */
