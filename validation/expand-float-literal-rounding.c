/*
 * Verify float and double literals are rounded once, directly to their own
 * type, and not first to long double and then to float or double. Each
 * comparison below must fold to 0, as with GCC and Clang.
 */

int z_f_is_zero(void)
{
	return 0x1.00000000000000001p-150f == 0.0f;
}

int z_d_is_zero(void)
{
	return 0x1.00000000000000001p-1075 == 0.0;
}

int ovf_f_is_inf(void)
{
	return 0x1.fffffefffffffffffp127f == 1e500f;
}

int ovf_d_is_inf(void)
{
	return 0x1.fffffffffffff7fffp1023 == 1e500;
}

int hex_f_hi(void)
{
	return 0x1.000002ffffffffffffp0f == 0x1.000004p0f;
}

int hex_d_lo(void)
{
	return 0x1.000001fffffff7fffp0 == 0x1.000002p0;
}

int dec_f_hi(void)
{
	return 1.00000017881393432614476994568786238914981367997825145721435546875f ==
	       0x1.000004p0f;
}

int dec_d_hi(void)
{
	return 1.00000000000000033303980233323482451623931410722434520721435546875 ==
	       0x1.0000000000002p0;
}

/*
 * check-name: expand-float-literal-rounding
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(8): ret\\.32 *\\$0$
 * check-output-excludes: ret\\.32 *\\$1$
 * check-output-excludes: setfval
 */
