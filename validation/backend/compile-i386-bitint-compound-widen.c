int s24_div_u32(signed _BitInt(24) x)
{
	x /= 7u;
	return x;
}

int u24_div_s32(unsigned _BitInt(24) x)
{
	x /= 7;
	return x;
}

int u12_div_s16(unsigned _BitInt(12) x)
{
	x /= (signed _BitInt(16))7;
	return x;
}

long long u48_div_u64(unsigned _BitInt(48) x)
{
	x /= 7ULL;
	return x;
}

long long s48_div_u64(signed _BitInt(48) x)
{
	x /= 7ULL;
	return x;
}

long long s48_div_s64(signed _BitInt(48) x)
{
	x /= 7LL;
	return x;
}

long long s48_div_u60(signed _BitInt(48) x)
{
	x /= (unsigned _BitInt(60))7;
	return x;
}

__int128 s48_div_s128(signed _BitInt(48) x)
{
	x /= (signed _BitInt(128))7;
	return x;
}

unsigned __int128 s48_div_u128(signed _BitInt(48) x)
{
	x /= (unsigned _BitInt(128))7;
	return x;
}

unsigned __int128 u48_div_u128(unsigned _BitInt(48) x)
{
	x /= (unsigned _BitInt(128))7;
	return x;
}

unsigned __int128 s70_div_u128(signed _BitInt(70) x)
{
	x /= (unsigned _BitInt(128))7;
	return x;
}

__int128 s70_div_s128(signed _BitInt(70) x)
{
	x /= (signed _BitInt(128))7;
	return x;
}

int s70_div_u96(signed _BitInt(70) x)
{
	x /= (unsigned _BitInt(96))7;
	return (int)x;
}

int u70_div_u96(unsigned _BitInt(70) x)
{
	x /= (unsigned _BitInt(96))7;
	return (int)x;
}

int s70_mod_u80(signed _BitInt(70) x)
{
	x %= (unsigned _BitInt(80))7;
	return (int)x;
}

/*
 * check-name: compile-i386-bitint-compound-widen
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^s24_div_u32:
 * check-output-contains: ^u24_div_s32:
 * check-output-contains: ^u12_div_s16:
 * check-output-contains: ^u48_div_u64:
 * check-output-contains: ^s48_div_u64:
 * check-output-contains: ^s48_div_s64:
 * check-output-contains: ^s48_div_u60:
 * check-output-contains: ^s48_div_s128:
 * check-output-contains: ^s48_div_u128:
 * check-output-contains: ^u48_div_u128:
 * check-output-contains: ^s70_div_u128:
 * check-output-contains: ^s70_div_s128:
 * check-output-contains: ^s70_div_u96:
 * check-output-contains: ^u70_div_u96:
 * check-output-contains: ^s70_mod_u80:
 * check-output-contains: # begin DIVIDE64
 * check-output-contains: # begin DIVIDE128
 * check-output-contains: shll[[:space:]]*\\$8,
 * check-output-contains: sarl[[:space:]]*\\$8,
 * check-output-contains: andl[[:space:]]*\\$16777215,
 * check-output-contains: andl[[:space:]]*\\$4095,
 * check-output-contains: andl[[:space:]]*\\$65535,
 * check-output-contains: shll[[:space:]]*\\$16,
 * check-output-contains: sarl[[:space:]]*\\$16,
 * check-output-contains: andl[[:space:]]*\\$63,
 * check-output-contains: shll[[:space:]]*\\$26,
 * check-output-contains: sarl[[:space:]]*\\$26,
 * check-output-excludes: unsupported
 */
