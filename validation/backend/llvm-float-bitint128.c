/*
 * Verify 128-bit integer (_BitInt(128)) casts to floating-point types avoid
 * double-rounding and preserve full 113-bit IEEE 754 binary128 precision in
 * global initializers, function bodies, CSE, and folded comparisons.
 */
typedef unsigned _BitInt(128) u128;

_Float128 q_exact = ((u128)1uwb << 100) + 1uwb;
_Float128 q_neg = -(_Float128)(((u128)1uwb << 100) + 1uwb);

_Float128 ret_q1(void)
{
	return (_Float128)(((u128)1uwb << 100) + 1uwb);
}

int cse_distinct(void)
{
	volatile _Float128 a = (_Float128)((u128)1uwb << 100);
	volatile _Float128 b = (_Float128)(((u128)1uwb << 100) + 1uwb);
	return a != b;
}

int cmp_q_ne(void)
{
	return (_Float128)(((u128)1uwb << 100) + 1uwb) !=
	       (_Float128)((u128)1uwb << 100);
}

int cmp_d_dr(void)
{
	return (double)(((u128)1uwb << 93) + ((u128)1uwb << 40) + 1uwb) >
	       (double)(((u128)1uwb << 93) + ((u128)1uwb << 40));
}

int cmp_f_dr(void)
{
	return (float)(((u128)1uwb << 93) + ((u128)1uwb << 69) + 1uwb) >
	       (float)(((u128)1uwb << 93) + ((u128)1uwb << 69));
}

int cmp_d_chain(void)
{
	return (double)(_Float128)(((u128)1uwb << 93) +
				   ((u128)1uwb << 40) + 1uwb) >
	       (double)(((u128)1uwb << 93) + ((u128)1uwb << 40));
}

/*
 * check-name: llvm-float-bitint128
 * check-command: sparse-llvm-dis -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @q_exact = global fp128 .*4063000000000000
 * check-output-contains: @q_exact = global fp128 .*0000000000001000
 * check-output-contains: @q_neg = global fp128 .*C063000000000000
 * check-output-contains: @q_neg = global fp128 .*0000000000001000
 * check-output-contains: ret fp128 .*4063000000000000
 * check-output-contains: ret fp128 .*0000000000001000
 * check-output-contains: store fp128 .*4063000000000000.*\\(fp128\\*\\|ptr\\) @a
 * check-output-contains: store fp128 .*0000000000001000.*\\(fp128\\*\\|ptr\\) @b
 * check-output-pattern(4): ^[[:space:]]*ret i32 1$
 */
