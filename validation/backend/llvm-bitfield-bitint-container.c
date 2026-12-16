struct S24 {
	signed _BitInt(24) a : 12;
	signed _BitInt(24) b : 12;
	signed _BitInt(24) c : 8;
};

struct S7 {
	unsigned _BitInt(7) a : 3;
	unsigned _BitInt(7) b : 5;
};

struct S48 {
	signed _BitInt(48) a : 20;
	signed _BitInt(48) b : 28;
};

struct __attribute__((packed)) SP96 {
	signed _BitInt(128) a : 90;
};

signed _BitInt(24) write_c(struct S24 *p, signed _BitInt(24) v)
{
	p->c = v;
	return p->c;
}

int read_b(struct S24 *p)
{
	return p->b;
}

unsigned _BitInt(7) read_s7(struct S7 *p)
{
	return p->b;
}

long long read_s48(struct S48 *p)
{
	return p->b;
}

void write_p96(struct SP96 *p, signed _BitInt(128) v)
{
	p->a = v;
}

/*
 * check-name: llvm-bitfield-bitint-container
 * check-command: sparse-llvm-dis -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: and i32 %R4\., 16777215
 * check-output-contains: store i32 %R8\.
 * check-output-contains: load i96,
 * check-output-contains: store i96 %R41\.
 * check-output-excludes: trunc i32 %R4\.
 * check-output-excludes: and i24
 * check-output-excludes: and i7
 * check-output-excludes: store i128
 */
