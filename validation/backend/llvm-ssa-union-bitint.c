int ssa_union_bitint_char(unsigned char v)
{
	union {
		unsigned char c;
		signed _BitInt(7) b;
	} u;
	u.c = v;
	if ((int)u.b)
		return 1;
	return 0;
}

int ssa_union_bitint_multibb(int cond, unsigned char v)
{
	union {
		unsigned char c;
		signed _BitInt(7) b;
	} u;
	if (cond)
		u.c = v;
	else
		u.c = 0;
	if ((int)u.b)
		return 1;
	return 0;
}

int ssa_union_bitint_sign_diff(signed _BitInt(7) v)
{
	union {
		signed _BitInt(7) a;
		unsigned _BitInt(7) b;
	} u;
	u.a = v;
	return u.b > 100uwb;
}

int ssa_union_no_cast(unsigned char v)
{
	union {
		unsigned char c;
		signed _BitInt(7) b;
	} u;
	u.c = v;
	if (u.b)
		return 1;
	return 0;
}

/*
 * check-name: llvm-ssa-union-bitint
 * check-command: sparse-llvm-dis -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(5): trunc i8 .* to i7
 * check-output-excludes: icmp ne i8 %ARG1\., 0
 */
