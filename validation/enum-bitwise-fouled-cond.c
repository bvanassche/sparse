/*
 * Fouled bitwise enums used in conditionals must unwrap SYM_ENUM before
 * SYM_FOULED so the diagnostic consistently prints "restricted <T> degrades
 * to integer" matching unary '!' and arithmetic unrestrict().
 */
typedef unsigned short __attribute__((bitwise)) be16;

enum E_foul2 {
	EF2_A = ~((__attribute__((force)) be16)1),
};

static int test_cond(enum E_foul2 e2)
{
	int r = 0;

	if (e2)
		r += 2;
	r += (!e2);
	r += (e2 && 1);
	r += (e2 ? 1 : 0);
	r += (e2 + 1);
	return r;
}

/*
 * check-name: enum-bitwise-fouled-cond
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
enum-bitwise-fouled-cond.c:16:13: warning: restricted be16 degrades to integer
enum-bitwise-fouled-cond.c:18:15: warning: restricted be16 degrades to integer
enum-bitwise-fouled-cond.c:19:15: warning: restricted be16 degrades to integer
enum-bitwise-fouled-cond.c:20:15: warning: restricted be16 degrades to integer
enum-bitwise-fouled-cond.c:21:15: warning: restricted be16 degrades to integer
 * check-error-end
 */
