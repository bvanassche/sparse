/*
 * 64-bit increment/decrement and return on i386 must emit 32-bit carry/borrow
 * pairs (addl/adcl, subl/sbbl) and EDX:EAX returns instead of 64-bit-only
 * incq/decq/movq instructions.
 */
long long postinc_ll(void)
{
	long long x = 0xffffffffLL;

	return x++;
}

long long preinc_ll(void)
{
	long long x = 0xffffffffLL;

	return ++x;
}

long long predec_ll(void)
{
	long long x = 0x100000000LL;

	return --x;
}

long long ret_ll_imm(void)
{
	return 0x123456789abcdef0LL;
}

extern long long ext_ll(void);

long long ret_call_ll(void)
{
	return ext_ll();
}

long long ret_deref_ll(long long *p)
{
	return *p;
}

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

void inc_i128(__int128 *p)
{
	__int128 x = *p;

	x++;
}

signed _BitInt(48) ret_s48_neg(void)
{
	return -1LL;
}

signed _BitInt(33) ret_s33_neg(void)
{
	return -1LL;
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
 * check-output-contains: ^postinc_ll:
 * check-output-contains: ^preinc_ll:
 * check-output-contains: ^predec_ll:
 * check-output-contains: ^ret_ll_imm:
 * check-output-contains: ^ret_call_ll:
 * check-output-contains: ^ret_deref_ll:
 * check-output-contains: ^inc_stale_reg:
 * check-output-contains: movl[[:space:]]*8(%esp), %eax[[:space:]]*# return
 * check-output-excludes: mov[[:space:]]*%edx, %eax
 * check-output-contains: ^inc_corrupt_4b:
 * check-output-contains: ^inc_i128:
 * check-output-contains: ^ret_s48_neg:
 * check-output-contains: ^ret_s33_neg:
 * check-output-contains: ^mul64_fn:
 * check-output-contains: mull[[:space:]]*%ecx
 * check-output-contains: end 64-bit mul
 * check-output-contains: ^div64_fn:
 * check-output-excludes: sarl[[:space:]]*\\$31, %edx
 * check-output-contains: movl[[:space:]]*\\$0, 4(%esp)
 * check-output-contains: ^inc_u48_wrap:
 * check-output-contains: andl[[:space:]]*\\$65535, %eax
 * check-output-contains: ^inc_u65_wrap:
 * check-output-contains: andl[[:space:]]*\\$1, %eax
 * check-output-contains: movl[[:space:]]*\\$0, gu65_inc+12
 * check-output-contains: ^dec_s96_wrap:
 * check-output-contains: sarl[[:space:]]*\\$31, %eax
 * check-output-contains: movl[[:space:]]*12(%eax), %ecx
 * check-output-contains: end function call high
 * check-output-contains: end deref high
 * check-output-pattern(6): addl[[:space:]]*\\$1,
 * check-output-pattern(10): adcl[[:space:]]*\\$0,
 * check-output-pattern(2): subl[[:space:]]*\\$1,
 * check-output-pattern(4): sbbl[[:space:]]*\\$0,
 * check-output-pattern(1): incl[[:space:]]
 * check-output-contains: movl[[:space:]]*\\$2596069104, %eax
 * check-output-contains: movl[[:space:]]*\\$305419896, %edx
 * check-output-pattern(2): movl[[:space:]]*\\$4294967295, %edx[[:space:]]*# return high
 * check-output-excludes: movl[[:space:]]*\\$65535, %edx
 * check-output-pattern(8): %eax[[:space:]]*# return low
 * check-output-pattern(10): %edx[[:space:]]*# return high
 * check-output-excludes: cltd
 * check-output-excludes: incq
 * check-output-excludes: decq
 * check-output-excludes: movq
 */
