unsigned int f_ll(unsigned int a)
{
	return a << 2147483648LL;
}

unsigned int f_ll_max(unsigned int a)
{
	return a << 4294967295LL;
}

unsigned int f_bi33(unsigned int a)
{
	return a << (signed _BitInt(33))2147483648LL;
}

/*
 * check-name: shift-wide-signed-count
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
shift-wide-signed-count.c:3:21: warning: shift too big (2147483648) for type unsigned int
shift-wide-signed-count.c:8:21: warning: shift too big (4294967295) for type unsigned int
shift-wide-signed-count.c:13:22: warning: shift too big (2147483648) for type unsigned int
 * check-error-end
 */
