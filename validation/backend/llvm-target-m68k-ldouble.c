long double ld = 1.0L;

long double add_ld(long double a)
{
	return a + 1.0L;
}

/*
 * check-name: llvm-target-m68k-ldouble
 * check-command: sparse-llvm-dis --keep-target --arch=m68k -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "E-m:e-p:32:32-i64:32:64-i128:32-f64:32:64-f80:32:32-f128:128"
 * check-output-contains: @ld = global x86_fp80
 * check-output-contains: define x86_fp80 @add_ld(x86_fp80
 */
