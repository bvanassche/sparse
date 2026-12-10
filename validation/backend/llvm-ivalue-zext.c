/*
 * An unsigned operand that is implicitly widened, e.g. the shift count of
 * a shift of a wider type, must be zero-extended.
 */
long shl_uint(long x, unsigned int c)
{
	return x << c;
}

long shl_int(long x, int c)
{
	return x << c;
}

unsigned int ext_u32(unsigned int);

long long phi_shl_uint(int c, unsigned int a, unsigned int b)
{
	unsigned int u;

	if (c)
		u = ext_u32(a);
	else
		u = ext_u32(b);
	return 1LL << u;
}

/*
 * check-name: llvm-ivalue-zext
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): zext i32 %ARG2\\. to i64
 * check-output-pattern(1): zext i32 %[0-9][0-9]* to i64
 * check-output-pattern(1): sext i32 %ARG2\\. to i64
 */
