/*
 * Verify float and double literals are narrowed to their own precision during
 * parsing so subnormal underflow and overflow match IEEE 754 float/double
 * semantics instead of retaining long double precision.
 */

char *ptr_fn(void);

int eq_float_underflow(void)
{
	return 1e-50f == 0.0f;
}

int eq_double_underflow(void)
{
	return 1e-350 == 0.0;
}

int gt_float_underflow(void)
{
	return 1e-50f > 0.0f;
}

int ne_double_normal(void)
{
	return 1e-50 != 0.0;
}

int if_float_underflow(void)
{
	if (1e-50f)
		return 11;
	return 22;
}

int if_double_underflow(void)
{
	if (1e-350)
		return 33;
	return 44;
}

int eq_float_overflow(void)
{
	return 1e500f == 1e600f;
}

int eq_double_overflow(void)
{
	return 1e500 == 1e600;
}

__SIZE_TYPE__ bos_float_underflow(void)
{
	char buf[16];

	return __builtin_object_size((1e-50f == 0.0f) ? buf : ptr_fn(), 0);
}

/*
 * check-name: expand-float-subnormal
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(5): ret\\.32 *\\$1$
 * check-output-pattern(1): ret\\.32 *\\$0$
 * check-output-contains: ret\\.32 *\\$22$
 * check-output-contains: ret\\.32 *\\$44$
 * check-output-contains: ret\\.[36][24] *\\$16$
 * check-output-excludes: \\$11$
 * check-output-excludes: \\$33$
 * check-output-excludes: call
 */
