unsigned long long ptr32_to_u64(void)
{
	return (unsigned long long)(void *)0x80000000UL;
}

long long ptr32_to_s64(void)
{
	return (long long)(void *)0x80000000UL;
}

unsigned long long ptr32_to_u128_hi(void)
{
	return (unsigned long long)(((unsigned _BitInt(70))(void *)0x80000000UL) >> 32);
}

/*
 * check-name: ptr-cast-msb-m32
 * check-command: test-linearize -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\.64 *\$0x80000000$
 * check-output-contains: ret\.64 *\$0$
 * check-output-excludes: 0xffffffff80000000
 */
