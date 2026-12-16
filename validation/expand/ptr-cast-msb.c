extern char ext_buf[16];

int ptr_to_s128_lt(void)
{
	return ((__int128)(void *)0x8000000000000000ULL) < 0;
}

unsigned long long ptr_to_ub70_hi(void)
{
	return (unsigned long long)(((unsigned _BitInt(70))(void *)0x8000000000000000ULL) >> 64);
}

int ptr_to_ub70_hi_bos(const void *p)
{
	return __builtin_object_size(p,
		((((unsigned _BitInt(70))(void *)0x8000000000000000ULL) >> 64) == 0) ? 2 : 0);
}

int ptr_to_s70_gt0(void)
{
	return ((signed _BitInt(70))(void *)0x8000000000000000ULL) > 0wb;
}

/*
 * check-name: ptr-cast-msb
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\.32 *\$0$
 * check-output-contains: ret\.64 *\$0$
 * check-output-contains: ret\.32 *\$1$
 * check-output-excludes: ret\.32 *\$4294967295$
 * check-output-excludes: ret\.32 *\$-1$
 */
