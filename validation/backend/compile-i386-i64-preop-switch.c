/*
 * 64-bit unary !, ~, - and 64-bit switch statements must operate on both
 * 32-bit halves on i386 instead of truncating to the low 32 bits.
 */
long long g64 = 0x100000000LL;
unsigned long long ug64 = 0x100000000ULL;

int not64_g(void)
{
	return !g64;
}

int bnot64_not(void)
{
	long long r = ~g64;
	return !r;
}

int neg64_not(void)
{
	long long r = -g64;
	return !r;
}

int sw64_exact(void)
{
	switch (g64) {
	case 0:
		return 1;
	case 0x100000000LL:
		return 2;
	default:
		return 3;
	}
}

int sw64_range(void)
{
	switch (ug64) {
	case 0ULL ... 5ULL:
		return 1;
	case 0xffffffffULL ... 0x100000002ULL:
		return 2;
	default:
		return 3;
	}
}

int sw64_neg_cases(long long x)
{
	switch (x) {
	case -1:
		return 1;
	case (signed char)-2:
		return 2;
	case -5 ... 5:
		return 3;
	default:
		return 0;
	}
}

int sw64_u64_neg(unsigned long long x)
{
	switch (x) {
	case -1:
		return 1;
	default:
		return 0;
	}
}

int sw_s48_const(void)
{
	signed _BitInt(48) x = -1LL;
	switch (x) {
	case -1:
		return 1;
	default:
		return 0;
	}
}

int sw_u48_neg(unsigned _BitInt(48) x)
{
	switch (x) {
	case -1:
		return 1;
	case -10 ... -2:
		return 2;
	default:
		return 0;
	}
}

int sw_s48_u64case(signed _BitInt(48) x)
{
	switch (x) {
	case 0xffffffffffffULL:
		return 1;
	default:
		return 0;
	}
}

int sw_s7(signed _BitInt(7) x)
{
	switch (x) {
	case (signed _BitInt(7))-3:
		return 1;
	default:
		return 0;
	}
}

int sw_sc(signed char c)
{
	switch (c) {
	case (signed char)-5:
		return 2;
	default:
		return 0;
	}
}

unsigned long long cast_i32_to_u48(int x)
{
	unsigned _BitInt(48) u = (unsigned _BitInt(48))x;
	return (unsigned long long)u;
}

unsigned int cast_i32_to_u24(int x)
{
	unsigned _BitInt(24) u = (unsigned _BitInt(24))x;
	return (unsigned int)u;
}

unsigned int cast_sc_to_u12(signed char x)
{
	unsigned _BitInt(12) u = (unsigned _BitInt(12))x;
	return (unsigned int)u;
}

int sw_u16_promo(unsigned short x)
{
	switch (x) {
	case 65537:
		return 1;
	case 1:
		return 2;
	default:
		return 3;
	}
}

signed _BitInt(128) g128_hi = 0x10000000000000000wb;
signed _BitInt(128) g128_dst;

int not128_hi(void)
{
	return !g128_hi;
}

void cast_128_to_s96(void)
{
	signed _BitInt(96) m96 = (signed _BitInt(96))g128_hi;
	g128_dst = (signed _BitInt(128))m96;
}

unsigned _BitInt(48) gu48_max = 0xffffffffffffuwb;

int bnot_u48_zero(void)
{
	unsigned _BitInt(48) r = ~gu48_max;
	return !r;
}

unsigned _BitInt(128) g_sv_u96, g_sv_u65, g128_sw;

void cast_sv128_sub(void)
{
	unsigned _BitInt(96) m96 = (unsigned _BitInt(96))(signed _BitInt(128))-1wb;
	unsigned _BitInt(65) m65 = (unsigned _BitInt(65))(signed _BitInt(128))-1wb;
	g_sv_u96 = (unsigned _BitInt(128))m96;
	g_sv_u65 = (unsigned _BitInt(128))m65;
}

int sw128_exact(void)
{
	switch (g128_sw) {
	case 0uwb:
		return 1;
	case ((unsigned _BitInt(128))1uwb << 64):
		return 2;
	default:
		return 3;
	}
}

int sw128_binop(__int128 a, __int128 b)
{
	switch (a + b) {
	case 1:
		return 10;
	case (__int128)0x1000000000000000ULL:
		return 20;
	default:
		return 0;
	}
}

/*
 * check-name: compile-i386-i64-preop-switch
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^not64_g:
 * check-output-contains: orl[[:space:]]*g64+4, %eax
 * check-output-contains: ^bnot64_not:
 * check-output-pattern(4): notl[[:space:]]*%eax
 * check-output-contains: ^neg64_not:
 * check-output-contains: negl[[:space:]]*%eax
 * check-output-contains: adcl[[:space:]]*\\$0, %edx
 * check-output-contains: negl[[:space:]]*%edx
 * check-output-contains: ^sw64_exact:
 * check-output-contains: cmpl[[:space:]]*\\$1, %edx
 * check-output-contains: ^sw64_range:
 * check-output-contains: ja[[:space:]]*\\.L
 * check-output-contains: ^sw64_neg_cases:
 * check-output-contains: ^sw64_u64_neg:
 * check-output-contains: ^sw_s48_const:
 * check-output-contains: ^sw_u48_neg:
 * check-output-contains: ^sw_s48_u64case:
 * check-output-contains: ^sw_s7:
 * check-output-contains: ^sw_sc:
 * check-output-contains: ^cast_i32_to_u48:
 * check-output-contains: ^cast_i32_to_u24:
 * check-output-contains: ^cast_sc_to_u12:
 * check-output-contains: ^sw_u16_promo:
 * check-output-contains: cmpl[[:space:]]*\\$65537, %eax
 * check-output-contains: ^not128_hi:
 * check-output-contains: orl[[:space:]]*g128_hi+8, %eax
 * check-output-contains: orl[[:space:]]*g128_hi+12, %eax
 * check-output-contains: ^cast_128_to_s96:
 * check-output-contains: sarl[[:space:]]*\\$31, %edx
 * check-output-contains: ^bnot_u48_zero:
 * check-output-contains: andl[[:space:]]*\\$65535, %eax
 * check-output-contains: ^cast_sv128_sub:
 * check-output-contains: andl[[:space:]]*\\$1, %edx
 * check-output-contains: ^sw128_exact:
 * check-output-contains: ^sw128_binop:
 * check-output-contains: movl[[:space:]]*g128_sw+12, %eax
 * check-output-pattern(6): cmpl[[:space:]]*\\$4294967295, %edx
 * check-output-pattern(3): cmpl[[:space:]]*\\$65535, %edx
 * check-output-contains: cmpl[[:space:]]*\\$4294967294, %eax
 * check-output-contains: cmpl[[:space:]]*\\$4294967291, %eax
 * check-output-contains: cmpl[[:space:]]*\\$-3, %eax
 * check-output-contains: cmpl[[:space:]]*\\$-5, %eax
 * check-output-contains: andl[[:space:]]*\\$65535, %edx
 * check-output-contains: andl[[:space:]]*\\$16777215, %eax
 * check-output-contains: andl[[:space:]]*\\$4095, %eax
 * check-output-excludes: movl[[:space:]]*\\$65535, %edx
 */
