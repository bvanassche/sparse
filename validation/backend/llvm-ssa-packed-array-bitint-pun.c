struct __attribute__((packed)) Wp {
	signed _BitInt(7) b;
};

struct Wa {
	signed _BitInt(7) a[1];
};

int test_packed_union(struct Wp w)
{
	union {
		struct Wp s;
		unsigned char c;
	} u;

	u.s = w;
	return u.c;
}

int test_struct_arr1_union(struct Wa w)
{
	union {
		struct Wa s;
		unsigned char c;
	} u;

	u.s = w;
	return u.c;
}

/*
 * check-name: llvm-ssa-packed-array-bitint-pun
 * check-command: sparse-llvm-dis -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): store %struct\\.
 * check-output-pattern(2): load i8
 * check-output-excludes: trunc i8
 * check-output-excludes: sext i7
 */
