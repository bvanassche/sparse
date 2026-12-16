/*
 * CSE must not merge shift instructions that carry incompatible shift-count
 * signedness or width metadata.
 */
unsigned long long f_cse(unsigned long long a, int s)
{
	return (a << s) | (a << (unsigned int)s);
}

unsigned int f_cse_u128(unsigned int a)
{
	return (a << (__int128)-1) | (a << (unsigned __int128)~0ULL);
}

/*
 * check-name: cse-shift-sign
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): shl\\.64.*%arg2
 * check-output-pattern(2): shl\\.32
 *
 * check-error-start
linear/cse-shift-sign.c:12:23: warning: shift count is negative (-1)
linear/cse-shift-sign.c:12:45: warning: shift too big (32) for type unsigned int
 * check-error-end
 */
