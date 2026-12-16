struct W {
	signed _BitInt(7) b;
};

struct Outer {
	struct W w;
};

int pun_union_struct_bitint(unsigned char v)
{
	union {
		unsigned char c;
		struct W w;
	} u;
	struct W x;

	u.c = v;
	x = u.w;
	return (int)x.b;
}

int pun_union_nested_struct(unsigned char v)
{
	union {
		unsigned char c;
		struct Outer o;
	} u;
	struct Outer x;

	u.c = v;
	x = u.o;
	return (int)x.w.b;
}

/*
 * check-name: llvm-ssa-struct-bitint-pun
 * check-command: sparse-llvm-dis -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): trunc i8 .* to i7
 * check-output-pattern(2): sext i7 .* to i8
 */
