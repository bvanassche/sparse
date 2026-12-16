/*
 * Positive unsigned _BitInt(33..64) shift counts with bit 31 (or bit 63) set
 * must report shift-too-big overflow rather than sign-extending into a
 * negative shift count.
 */
unsigned int sh_u40(unsigned int x)
{
	return x << (unsigned _BitInt(40))0x80000000uwb;
}

unsigned int sh_u64(unsigned int x)
{
	return x << (unsigned _BitInt(64))0x80000000uwb;
}

unsigned int sh_u64_hi(unsigned int x)
{
	return x << (unsigned _BitInt(64))0x8000000000000000uwb;
}

/*
 * check-name: shift-bitint-unsigned-count
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
shift-bitint-unsigned-count.c:8:22: warning: shift too big (2147483648) for type unsigned int
shift-bitint-unsigned-count.c:13:22: warning: shift too big (2147483648) for type unsigned int
shift-bitint-unsigned-count.c:18:22: warning: shift too big (9223372036854775808) for type unsigned int
 * check-error-end
 */
