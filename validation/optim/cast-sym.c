extern int a, b, c, d, e, aa, bb;

unsigned short trunc_sym_u16(void)
{
	return (unsigned short)(unsigned long)&a +
	       (unsigned short)(unsigned long)&b +
	       (unsigned short)(unsigned long)&c +
	       (unsigned short)(unsigned long)&d +
	       (unsigned short)(unsigned long)&e +
	       (unsigned short)(unsigned long)&aa +
	       (unsigned short)(unsigned long)&bb;
}

unsigned _BitInt(12) trunc_sym_u12(void)
{
	return (unsigned _BitInt(12))(unsigned long)&a +
	       (unsigned _BitInt(12))(unsigned long)&b;
}

unsigned _BitInt(70) zext_sym_u70(void)
{
	return (unsigned _BitInt(70))(unsigned long)&a +
	       (unsigned _BitInt(70))(unsigned long)&b;
}

signed _BitInt(70) sext_sym_s70(void)
{
	return (signed _BitInt(70))(long)&a +
	       (signed _BitInt(70))(long)&b;
}

/*
 * check-name: cast-sym
 * check-command: test-linearize -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(9): trunc\\.16 .*<- (64)
 * check-output-pattern(2): zext\\.128 .*<- (64)
 * check-output-pattern(2): sext\\.128 .*<- (64)
 */
