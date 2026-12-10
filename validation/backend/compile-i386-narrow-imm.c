/*
 * Narrowing a 64-bit or 128-bit immediate STOR_VALUE to 32-bit (e.g. from a
 * volatile long long initializer) must truncate the immediate to 32 bits in
 * emit_cast_expr(), emit_move(), and emit_compare() rather than emitting
 * out-of-range 64-bit immediates like 'movl $4294967301, %eax' that fail
 * 'as --32 --fatal-warnings'.
 */
int narrow_i32(void)
{
	volatile long long x = 0x100000005LL;
	return (int)x;
}

unsigned int narrow_u32_zero(void)
{
	volatile unsigned long long x = 0x100000000ULL;
	return (unsigned int)x;
}

int narrow_i32_min(void)
{
	volatile long long x = 0x180000000LL;
	return (int)x;
}

unsigned int narrow_u32_max(void)
{
	volatile unsigned long long x = 0x1ffffffffULL;
	return (unsigned int)x;
}

int narrow_i32_add(int a)
{
	volatile long long x = 0x100000005LL;
	return a + (int)x;
}

int narrow_i32_cmp(int a)
{
	volatile long long x = 0x100000005LL;
	return a == (int)x;
}

int narrow_i32_if(void)
{
	volatile long long x = 0x100000000LL;
	if ((int)x)
		return 1;
	return 0;
}

long long narrow_then_widen(void)
{
	volatile long long x = 0x180000000LL;
	return (long long)(int)x;
}

/*
 * check-name: compile-i386-narrow-imm
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: 4294967301
 * check-output-excludes: 4294967296
 * check-output-excludes: 6442450944
 * check-output-excludes: 8589934591
 * check-output-contains: movl[[:space:]]*\\$5, %eax
 * check-output-contains: movl[[:space:]]*\\$0, %eax
 * check-output-contains: movl[[:space:]]*\\$-2147483648, %eax
 * check-output-contains: movl[[:space:]]*\\$4294967295, %eax
 * check-output-contains: cmpl[[:space:]]*\\$5, %edx
 */
