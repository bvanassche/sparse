/*
 * unsigned _BitInt(32) shift counts with bit 31 set must diagnose as positive
 * shift overflow rather than negative shift counts.
 */
unsigned int f_shl(unsigned int x)
{
	return x << (unsigned _BitInt(32))0x80000000uwb;
}

unsigned int f_shl_assign(unsigned int x)
{
	x <<= (unsigned _BitInt(32))0x80000000uwb;
	return x;
}

/*
 * check-name: shift-bitint32-high-bit
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
shift-bitint32-high-bit.c:7:22: warning: shift too big (2147483648) for type unsigned int
shift-bitint32-high-bit.c:12:16: warning: shift too big (2147483648) for type unsigned int
 * check-error-end
 */
