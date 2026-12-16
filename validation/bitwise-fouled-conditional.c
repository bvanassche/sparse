/*
 * Using a fouled narrow bitwise expression as a conditional truth test
 * (if, while, &&, ||, ?:, GNU ?:) must emit a -Wbitwise warning consistent
 * with ! and _Bool conversions, without emitting a spurious return-type
 * mismatch on GNU ?:.
 */
#define __bitwise __attribute__((bitwise))
typedef unsigned short __bitwise be16;

int t_if_not(be16 a16)
{
	if (~a16)
		return 1;
	return 0;
}

int t_if_xor(be16 a16)
{
	if (a16 ^ ~0)
		return 1;
	return 0;
}

int t_and(be16 a16)
{
	return (~a16) && 1;
}

int t_or(be16 a16)
{
	return (~a16) || 0;
}

int t_tern(be16 a16)
{
	return (~a16) ? 1 : 0;
}

be16 t_elvis(be16 a16)
{
	return (~a16) ?: 0;
}

int t_while(be16 a16)
{
	while (~a16)
		return 1;
	return 0;
}

/*
 * check-name: bitwise-fouled-conditional
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-fouled-conditional.c:12:13: warning: restricted be16 degrades to integer
bitwise-fouled-conditional.c:19:17: warning: restricted be16 degrades to integer
bitwise-fouled-conditional.c:26:17: warning: restricted be16 degrades to integer
bitwise-fouled-conditional.c:31:17: warning: restricted be16 degrades to integer
bitwise-fouled-conditional.c:36:17: warning: restricted be16 degrades to integer
bitwise-fouled-conditional.c:41:17: warning: restricted be16 degrades to integer
bitwise-fouled-conditional.c:46:16: warning: restricted be16 degrades to integer
 * check-error-end
 */
