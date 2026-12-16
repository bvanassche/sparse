unsigned _BitInt(37) ptr_to_u37(int *p)
{
	return (unsigned _BitInt(37))p;
}

int zext_u5_lt_200(unsigned _BitInt(5) x)
{
	return ((unsigned int)x) < 200U;
}

int zext_u5_eq_40(unsigned _BitInt(5) x)
{
	return ((unsigned int)x) == 40U;
}

unsigned int zext_u5_and_ff(unsigned _BitInt(5) x)
{
	return ((unsigned int)x) & 0xffU;
}

unsigned int zext_u5_and_20(unsigned _BitInt(5) x)
{
	return ((unsigned int)x) & 0x20U;
}

unsigned _BitInt(5) u5_const_add(void)
{
	unsigned _BitInt(5) a = 31;

	return a + (unsigned _BitInt(5))1;
}

unsigned _BitInt(5) u5_assoc_add(unsigned _BitInt(5) x)
{
	return (x + (unsigned _BitInt(5))30) + (unsigned _BitInt(5))5;
}

unsigned _BitInt(5) u5_sub_one(unsigned _BitInt(5) x)
{
	return x - (unsigned _BitInt(5))1;
}

unsigned _BitInt(5) u5_or_not(unsigned _BitInt(5) x)
{
	return x | ~x;
}

unsigned _BitInt(5) u5_xor_not(unsigned _BitInt(5) x)
{
	return x ^ ~x;
}

unsigned _BitInt(5) u5_shl_lsr(unsigned _BitInt(5) x)
{
	return (x << (unsigned _BitInt(5))2) >> (unsigned _BitInt(5))2;
}

int s5_and_cmp_neg1(signed _BitInt(5) x)
{
	return (x & (signed _BitInt(5))15) < (signed _BitInt(5))-1;
}

signed _BitInt(5) s5_mul_neg1(signed _BitInt(5) x)
{
	return x * (signed _BitInt(5))-1;
}

unsigned _BitInt(5) sel_u5_bool(int cond)
{
	return cond ? (unsigned _BitInt(5))1 : (unsigned _BitInt(5))0;
}

/*
 * check-name: bitint-simplify-subcontainer
 * check-command: test-linearize -m64 -std=c23 -Wno-decl -Wno-pointer-to-int-cast $file
 *
 * check-output-ignore
 * check-output-pattern(1): ptrtu\\.64 .*<- (64) %arg1
 * check-output-pattern(1): ret\\.32 .*\\$1$
 * check-output-pattern(3): ret\\.32 .*\\$0$
 * check-output-pattern(1): ret\\.8 .*\\$0$
 * check-output-pattern(2): ret\\.8 .*\\$31$
 * check-output-pattern(1): add\\.8 .*\\$3$
 * check-output-pattern(1): add\\.8 .*\\$31$
 * check-output-pattern(1): and\\.8 .*\\$7$
 * check-output-pattern(1): neg\\.8
 * check-output-pattern(1): select\\.8
 * check-output-excludes: setne\\.8
 * check-output-excludes: setb\\.32
 * check-output-excludes: seteq\\.32
 * check-output-excludes: setlt\\.32
 * check-output-excludes: and\\.32
 * check-output-excludes: mul\\.8
 * check-output-excludes: \\$255
 * check-output-excludes: \\$35
 * check-output-excludes: \\$63
 * check-output-excludes: \\$32
 */
