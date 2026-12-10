/*
 * 64-bit and 128-bit unary !, ~, - must operate across all 32-bit words on
 * i386 with _BitInt width normalization.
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
 * check-output-contains: adcl[[:space:]]*\$0, %edx
 * check-output-contains: negl[[:space:]]*%edx
 * check-output-contains: ^not128_hi:
 * check-output-contains: orl[[:space:]]*g128_hi+8, %eax
 * check-output-contains: orl[[:space:]]*g128_hi+12, %eax
 * check-output-contains: ^bnot_u48_zero:
 * check-output-contains: andl[[:space:]]*\$65535, %eax
 */
