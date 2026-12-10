/*
 * Verify compile-i386 handles unary bitwise NOT (~) and negation (-) on
 * >64-bit _BitInt(N) values across all four 32-bit words with _BitInt
 * width normalization.
 */

unsigned _BitInt(128) g_u128;
_BitInt(128) g_s128;
unsigned _BitInt(70) g_u70;
_BitInt(70) g_s70;

void do_not_u128(unsigned _BitInt(128) x)
{
	g_u128 = ~x;
}

void do_neg_s128(_BitInt(128) x)
{
	g_s128 = -x;
}

void do_not_u70(unsigned _BitInt(70) x)
{
	g_u70 = ~x;
}

void do_neg_u70(unsigned _BitInt(70) x)
{
	g_u70 = -x;
}

void do_neg_s70(_BitInt(70) x)
{
	g_s70 = -x;
}

/*
 * check-name: compile-i386-i128-preop
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^do_not_u128:
 * check-output-contains: ^do_neg_s128:
 * check-output-contains: ^do_not_u70:
 * check-output-contains: ^do_neg_u70:
 * check-output-contains: ^do_neg_s70:
 * check-output-pattern(7): notl[[:space:]]*%eax
 * check-output-pattern(7): sbbl[[:space:]]
 */
