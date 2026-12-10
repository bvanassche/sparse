/*
 * 64-bit mul, unsigned div, and 64/128-bit increment/decrement on i386 must
 * emit 32-bit carry/borrow and cross-product sequences instead of incq/decq.
 */
int inc_stale_reg(int x)
{
	int y = x + 1;

	(void)y;
	++x;
	return x;
}

long long g_zero_inc = 0;

int inc_corrupt_4b(int a)
{
	long long x = ~g_zero_inc;
	int guard = a;

	x++;
	return guard;
}

long long mul64_fn(long long a, long long b)
{
	return a * b;
}

long long div64_fn(long long a)
{
	return a / 7;
}

unsigned _BitInt(48) gu48_inc = 0xffffffffffffuwb;

void inc_u48_wrap(void)
{
	++gu48_inc;
}

unsigned _BitInt(65) gu65_inc = 0;

void inc_u65_wrap(void)
{
	++gu65_inc;
}

signed _BitInt(96) gs96_dec = 0;

void dec_s96_wrap(void)
{
	--gs96_dec;
}

/*
 * check-name: compile-i386-i64-ops
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^inc_stale_reg:
 * check-output-contains: movl[[:space:]]*8(%esp), %eax[[:space:]]*# return
 * check-output-excludes: mov[[:space:]]*%edx, %eax
 * check-output-contains: ^inc_corrupt_4b:
 * check-output-contains: ^mul64_fn:
 * check-output-contains: mull[[:space:]]*%ecx
 * check-output-contains: end 64-bit mul
 * check-output-contains: ^div64_fn:
 * check-output-excludes: sarl[[:space:]]*\$31, %edx
 * check-output-contains: movl[[:space:]]*\$0, 4(%esp)
 * check-output-contains: ^inc_u48_wrap:
 * check-output-contains: andl[[:space:]]*\$65535, %eax
 * check-output-contains: ^inc_u65_wrap:
 * check-output-contains: andl[[:space:]]*\$1, %eax
 * check-output-contains: movl[[:space:]]*\$0, gu65_inc+12
 * check-output-contains: ^dec_s96_wrap:
 * check-output-contains: sarl[[:space:]]*\$31, %eax
 * check-output-excludes: incq
 * check-output-excludes: decq
 * check-output-excludes: movq
 */
