/*
 * Verify floating-point literals that underflow to zero in float or double
 * precision fold to the false branch in ternary, logical, Elvis, and
 * __builtin_object_size expressions in sparse-llvm.
 */

char *ptr_fn(void);

int t_sub_f_tern(void)
{
	return 1e-50f ? 1 : 2;
}

int t_sub_d_tern(void)
{
	return 1e-350 ? 1 : 2;
}

int t_sub_f_and(void)
{
	return 1e-50f && 1;
}

float t_sub_f_elvis(void)
{
	return 1e-50f ?: 2.5f;
}

double t_sub_d_elvis(void)
{
	return 1e-350 ?: 2.5;
}

__SIZE_TYPE__ t_sub_bos(void)
{
	char buf[16];

	return __builtin_object_size(1e-50f ? ptr_fn() : buf, 0);
}

/*
 * check-name: llvm-expand-float-subnormal
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret i32 2$
 * check-output-contains: ret i32 0$
 * check-output-contains: ret float 2\\.500000e+00$
 * check-output-contains: ret double 2\\.500000e+00$
 * check-output-contains: ret i[36][24] 16$
 * check-output-excludes: call
 * check-output-excludes: br i1
 */
