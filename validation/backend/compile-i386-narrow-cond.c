/*
 * Narrowing casts in if and ternary conditions must reload with movsxb/movsxw
 * instead of testing the un-narrowed 32-bit value or reusing a stale register.
 */
extern int g_int;
extern _BitInt(16) g_bi16;
extern int side_a(void);
extern int side_b(void);

int if_narrow_not_bi16(void)
{
	if ((signed char)(~g_bi16))
		return 1;
	return 0;
}

int if_narrow_not_int(void)
{
	if ((signed char)(~g_int))
		return 1;
	return 0;
}

int ternary_narrow_not_int(void)
{
	return ((signed char)(~g_int)) ? side_a() : side_b();
}

extern int g_sym_addr;

int if_narrow_sym_addr(void)
{
	if ((short)(unsigned long)&g_sym_addr)
		return 1;
	return 0;
}

int if_narrow_uchar_addr(void)
{
	if ((unsigned char)(unsigned long)&g_sym_addr)
		return 1;
	return 0;
}

/*
 * check-name: compile-i386-narrow-cond
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^if_narrow_not_bi16:
 * check-output-contains: ^if_narrow_not_int:
 * check-output-contains: ^ternary_narrow_not_int:
 * check-output-contains: ^if_narrow_sym_addr:
 * check-output-contains: ^if_narrow_uchar_addr:
 * check-output-contains: andl[[:space:]]*\\$255, %e
 * check-output-contains: shll[[:space:]]*\\$16, %e
 * check-output-pattern(3): movsxb[[:space:]].*, %eax[[:space:]]*# reload register
 * check-output-excludes: mov[sz]x[bw][[:space:]]*\\$g_sym_addr
 */
