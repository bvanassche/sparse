int cmp_s7(signed _BitInt(7) a, signed _BitInt(7) b)
{
	return a < b;
}

int cmp_u12(unsigned _BitInt(12) a, unsigned _BitInt(12) b)
{
	return a == b;
}

int load_s24(signed _BitInt(24) *p)
{
	return *p < 0;
}

signed _BitInt(7) ret_s7(signed _BitInt(7) x)
{
	return x;
}

extern void take7(signed _BitInt(7) x);
extern void take24(signed _BitInt(24) x);

void pass_sub(signed _BitInt(7) a, signed _BitInt(24) b)
{
	take7(a);
	take24(b);
}

/*
 * check-name: compile-i386-sub32-bitint-norm
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^cmp_s7:
 * check-output-contains: ^cmp_u12:
 * check-output-contains: ^load_s24:
 * check-output-contains: ^ret_s7:
 * check-output-contains: ^pass_sub:
 * check-output-pattern(4): shll[[:space:]]*\\$25,
 * check-output-pattern(4): sarl[[:space:]]*\\$25,
 * check-output-pattern(2): andl[[:space:]]*\\$4095,
 * check-output-pattern(3): shll[[:space:]]*\\$8,
 * check-output-pattern(3): sarl[[:space:]]*\\$8,
 */
