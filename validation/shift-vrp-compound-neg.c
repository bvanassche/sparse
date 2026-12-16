unsigned long long f_shl(int s)
{
	unsigned long long x = 1;

	if (s == -1)
		x <<= s;
	return x;
}

unsigned long long f_shr(short s)
{
	unsigned long long x = 16;

	if (s == -2)
		x >>= s;
	return x;
}

unsigned long long f_binop(int s)
{
	unsigned long long x = 1;

	if (s == -1)
		return x << s;
	return x;
}

/*
 * check-name: shift-vrp-compound-neg
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
shift-vrp-compound-neg.c:6:23: warning: shift count is negative (-1)
shift-vrp-compound-neg.c:15:23: warning: shift count is negative (-2)
shift-vrp-compound-neg.c:24:29: warning: shift count is negative (-1)
 * check-error-end
 */
