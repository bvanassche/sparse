int cmp_cast24(signed _BitInt(24) a, signed _BitInt(24) b)
{
	return a < b;
}

int cmp_same12(signed _BitInt(12) a, signed _BitInt(12) b)
{
	return a == b;
}

long f_neg_s65_cast(signed _BitInt(65) x)
{
	return (long)(-x);
}

int cmp_load7(signed _BitInt(7) *p)
{
	return *p < 0;
}

int cmp_u65_const(unsigned _BitInt(65) x)
{
	return x == 0x8000000000000000uwb;
}

int cbr_u7(unsigned _BitInt(7) x)
{
	if (x)
		return 1;
	return 0;
}

extern signed _BitInt(7) ret_s7(void);

int call_ret_s7(void)
{
	return ret_s7();
}

/*
 * check-name: llvm-bitint-normalize
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): trunc i32 %ARG[12]\\. to i24
 * check-output-pattern(2): sext i24 .* to i32
 * check-output-pattern(2): trunc i16 %ARG[12]\\. to i12
 * check-output-pattern(2): sext i12 .* to i16
 * check-output-contains: trunc i128 %ARG1\\. to i65
 * check-output-pattern(2): sext i65 .* to i128
 * check-output-contains: load i8, \\(i8\\*\\|ptr\\) %0, align 1
 * check-output-pattern(3): trunc i8 .* to i7
 * check-output-contains: icmp eq i128 9223372036854775808, %1
 * check-output-contains: trunc i8 %ARG1\\. to i7
 * check-output-contains: zext i7 .* to i8
 * check-output-contains: %R[0-9]*\\. = call i8 @ret_s7()
 */
