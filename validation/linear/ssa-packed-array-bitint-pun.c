struct __attribute__((packed)) Wp {
	signed _BitInt(7) b;
};

struct Wa {
	signed _BitInt(7) a[1];
};

struct Wa2d {
	signed _BitInt(7) a[1][1];
};

struct __attribute__((packed)) Fp {
	float f;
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

int test_struct_arr2d_union(struct Wa2d w)
{
	union {
		struct Wa2d s;
		unsigned char c;
	} u;

	u.s = w;
	return u.c;
}

unsigned int test_packed_float_union(struct Fp x)
{
	union {
		struct Fp f;
		unsigned int u;
	} v;

	v.f = x;
	return v.u;
}

/*
 * check-name: ssa-packed-array-bitint-pun
 * check-command: test-linearize -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(3): store\.8
 * check-output-pattern(3): load\.8
 * check-output-pattern(1): store\.32
 * check-output-pattern(1): load\.32
 */
