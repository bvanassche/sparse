long double ld1 = 1.5L;
long double ld2 = 0.1L;

long double add_ld(long double a, long double b)
{
	return a + b;
}

/*
 * check-name: llvm-ldouble-i386
 * check-command: sparse-llvm-dis -Wno-decl --arch=i386 $file
 *
 * check-output-ignore
 * check-output-contains: @ld1 = global x86_fp80 \\(1\\.500000e+00\\|0xK3FFFC000000000000000\\), align 4
 * check-output-contains: @ld2 = global x86_fp80 \\(1\\.000000e-01\\|0xK3FFBCCCCCCCCCCCCCCCD\\), align 4
 * check-output-contains: fadd x86_fp80 %ARG1\\., %ARG2\\.
 */
