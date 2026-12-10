int fn(void);
char *ptr_fn(void);

int t_zero_tern(void)
{
	return 0.0 ? fn() : 11;
}

int t_negzero_tern(void)
{
	return -0.0 ? fn() : 22;
}

int t_pos_tern(void)
{
	return 1.5 ? 33 : fn();
}

int t_nan_tern(void)
{
	return (1e5000L - 1e5000L) ? 44 : fn();
}

double t_elvis_t(void)
{
	return 1.5 ?: 2.0;
}

double t_elvis_f(void)
{
	return 0.0 ?: 2.5;
}

int t_logical_and_not(void)
{
	return ((0.0 && fn()) << 0) |
	       ((-0.0 && fn()) << 1) |
	       ((1.0 || fn()) << 2) |
	       ((1.0 && 2.0) << 3) |
	       ((1.0 && 0.0) << 4) |
	       ((0.0 || 2.0) << 5) |
	       ((0.0 || -0.0) << 6) |
	       ((1 && 2.0) << 7) |
	       ((1.0 && 0) << 8) |
	       ((0 || 2.0) << 9) |
	       ((!0.0) << 10) |
	       ((!(-0.0)) << 11) |
	       ((!1.5) << 12) |
	       (((1e5000L - 1e5000L) || fn()) << 13) |
	       ((!(1e5000L - 1e5000L)) << 14);
}

__SIZE_TYPE__ t_bos(void)
{
	char buf[16];

	return __builtin_object_size(0.0 ? ptr_fn() : buf, 0);
}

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

/*
 * Floating-point conditionals are arithmetic constant expressions (valid in
 * static initializers), not integer constant expressions.
 */
static int ok_init = (0.0 ? 1 : 2);
static int bad_idx[] = {
	[0.0 ? 1 : 2] = 0,
};
_Static_assert((0.0 ? 1 : 2) == 2, "float cond is not ICE");

/*
 * check-name: expand-float-cond-logical
 * check-command: test-linearize -Wno-decl -Wconstexpr-not-const $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$11$
 * check-output-contains: ret\\.32 *\\$22$
 * check-output-contains: ret\\.32 *\\$33$
 * check-output-contains: ret\\.32 *\\$44$
 * check-output-contains: setfval\\.64.*1\\.500000e+00
 * check-output-contains: setfval\\.32.*2\\.500000e+00
 * check-output-pattern(2): setfval\\.64.*2\\.500000e+00
 * check-output-pattern(2): ret\\.32 *\\$2$
 * check-output-contains: ret\\.32 *\\$0$
 * check-output-contains: ret\\.32 *\\$0x2eac$
 * check-output-contains: ret\\.[36][24] *\\$16$
 * check-output-excludes: call
 * check-output-excludes: cbr
 * check-output-excludes: sel\\.
 *
 * check-error-start
expand-float-cond-logical.c:91:20: error: bad integer constant expression
expand-float-cond-logical.c:93:30: error: bad integer constant expression
expand-float-cond-logical.c:93:30: error: static assertion failed: "float cond is not ICE"
 * check-error-end
 */
