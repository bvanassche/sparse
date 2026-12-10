/*
 * Bitfield compound assignments with unsigned sub-word _BitInt common types
 * must normalize the widened left operand to the effective width of the
 * operation type across all width tiers, and bitfield stores of sub-word
 * _BitInt constants and runtime values must extend from effective_int_width.
 */
struct BF {
	signed _BitInt(5) s5 : 5;
	signed _BitInt(10) s10 : 10;
	signed _BitInt(35) s35 : 35;
	signed _BitInt(70) s70 : 70;
	signed _BitInt(100) s100 : 100;
	unsigned _BitInt(40) u40 : 40;
	unsigned _BitInt(70) u70 : 70;
	unsigned _BitInt(100) u100 : 100;
	unsigned _BitInt(128) u128 : 128;
};

void div_s10_u10(struct BF *p)
{
	p->s10 /= (unsigned _BitInt(10))5uwb;
}

void mod_s5_u20(struct BF *p)
{
	p->s5 %= (unsigned _BitInt(20))11uwb;
}

void div_s35_u40(struct BF *p)
{
	p->s35 /= (unsigned _BitInt(40))7uwb;
}

void div_s70_u70(struct BF *p)
{
	p->s70 /= (unsigned _BitInt(70))9uwb;
}

void div_s100_u100(struct BF *p)
{
	p->s100 /= (unsigned _BitInt(100))11uwb;
}

void store_m1wb(struct BF *p)
{
	p->u70 = -1wb;
}

void store_s20_const(struct BF *p)
{
	p->u100 = (signed _BitInt(20))(-1);
}

void store_s20_rt(struct BF *p, signed _BitInt(20) v)
{
	p->u70 = v;
}

void store_s40_rt(struct BF *p, signed _BitInt(40) v)
{
	p->u100 = v;
}

void store_s70_rt(struct BF *p, signed _BitInt(70) v)
{
	p->u128 = v;
}

/*
 * check-name: compile-i386-bitfield-bitint
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^div_s10_u10:
 * check-output-contains: ^mod_s5_u20:
 * check-output-contains: ^div_s35_u40:
 * check-output-contains: ^div_s70_u70:
 * check-output-contains: ^div_s100_u100:
 * check-output-contains: ^store_m1wb:
 * check-output-contains: ^store_s20_const:
 * check-output-contains: ^store_s20_rt:
 * check-output-contains: ^store_s40_rt:
 * check-output-contains: ^store_s70_rt:
 * check-output-contains: andl[[:space:]]*\\$1023,
 * check-output-contains: andl[[:space:]]*\\$1048575,
 * check-output-contains: andl[[:space:]]*\\$255,
 * check-output-contains: andl[[:space:]]*\\$63,
 * check-output-contains: andl[[:space:]]*\\$15,
 * check-output-contains: shll[[:space:]]*\\$12,
 * check-output-contains: sarl[[:space:]]*\\$12,
 * check-output-contains: shll[[:space:]]*\\$24,
 * check-output-contains: sarl[[:space:]]*\\$24,
 * check-output-contains: shll[[:space:]]*\\$26,
 * check-output-contains: sarl[[:space:]]*\\$26,
 * check-output-pattern(7): movl[[:space:]]*\\$-1, %eax
 * check-output-excludes: movl[[:space:]]*\\$3,
 * check-output-excludes: movl[[:space:]]*\\$1048575,
 */
