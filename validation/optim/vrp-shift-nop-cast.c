/*
 * VRP constant shift-count replacement must honor shift_count_signed and
 * shift_count_width on PHI/cast operands and avoid sign-extending >64-bit
 * unsigned ~0ULL shift counts as negative.
 */
unsigned int f_phi(unsigned int a, int c)
{
	int s = c ? -1 : -1;

	return a << s;
}

unsigned int f_u128_vrp(unsigned int a, unsigned __int128 s)
{
	if (s != ~(unsigned long long)0)
		return 0;
	return a << s;
}

unsigned int f_u128_const(unsigned int a)
{
	return a << (unsigned __int128)~0ULL;
}

unsigned __int128 f_u128_lhs_const(unsigned __int128 a)
{
	return a << (unsigned __int128)~0ULL;
}

/*
 * check-name: vrp-shift-nop-cast
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
optim/vrp-shift-nop-cast.c:10:21: warning: shift count is negative (-1)
optim/vrp-shift-nop-cast.c:17:21: warning: shift too big (32) for type unsigned int
optim/vrp-shift-nop-cast.c:22:22: warning: shift too big (32) for type unsigned int
optim/vrp-shift-nop-cast.c:27:22: warning: shift too big (9223372036854775807) for type unsigned __int128
 * check-error-end
 */
