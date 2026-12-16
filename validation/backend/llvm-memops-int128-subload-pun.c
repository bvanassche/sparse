/*
 * Forwarding a negative 128-bit constant through aggregate copies into a
 * 128-bit struct or unsigned __int128 comparison must preserve all 128 bits.
 */
struct I4 {
	unsigned int a, b, c, d;
};

union UI4 {
	struct I4 s;
	__int128 raw;
};

struct OuterI4 {
	int pad;
	struct I4 s;
};

union US128 {
	__int128 s;
	unsigned __int128 u;
};

struct OuterU128 {
	int pad;
	unsigned __int128 u;
};

struct I4 test_i4_sub(void)
{
	union UI4 src = { .raw = -1 };
	struct OuterI4 o1, o2;

	o1.s = src.s;
	o2 = o1;
	return o2.s;
}

int test_u128_eq_sub(unsigned __int128 y)
{
	union US128 src;
	struct OuterU128 o1, o2;

	src.s = -1;
	o1.u = src.u;
	o2 = o1;
	return y == o2.u;
}

/*
 * check-name: llvm-memops-int128-subload-pun
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: store i128 -1,
 * check-output-contains: icmp eq i128 %ARG1\., -1
 * check-output-excludes: 18446744073709551615
 */
