/*
 * Negative >64-bit PSEUDO_VAL constants (such as -1 stored into a 128-bit
 * union member) must be sign-extended when lowered into aggregate values,
 * PHI nodes, and unsigned 128-bit comparisons.
 */
struct I4 {
	unsigned int a, b, c, d;
};

union UI4 {
	struct I4 s;
	__int128 raw;
};

union US128 {
	__int128 s;
	unsigned __int128 u;
};

extern void side_effect(void);

struct I4 test_direct(void)
{
	union UI4 u = { .raw = -1 };
	return u.s;
}

struct I4 test_phi(int c, struct I4 y, struct I4 z)
{
	union UI4 x;

	if (c == 0) {
		side_effect();
		x.raw = -1;
	} else if (c == 1) {
		side_effect();
		x.s = y;
	} else {
		side_effect();
		x.s = z;
	}
	return x.s;
}

int test_u128_eq(unsigned __int128 y)
{
	union US128 x;

	x.s = -1;
	return y == x.u;
}

/*
 * check-name: llvm-int128-const-pun
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: store i128 -1,
 * check-output-contains: icmp eq i128 %ARG1\., -1
 * check-output-excludes: 18446744073709551615
 */
