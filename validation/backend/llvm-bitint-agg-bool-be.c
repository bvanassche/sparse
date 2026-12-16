extern void bar(void);

struct S1 {
	_BitInt(70) x;
};

struct U1 {
	unsigned _BitInt(70) x;
};

struct __attribute__((packed)) S15p {
	_BitInt(15) x;
};

struct Sa {
	_BitInt(70) x[1];
};

int if_s1(struct S1 a)
{
	if (a.x)
		return 1;
	return 0;
}

int sel_s1(struct S1 a)
{
	return a.x ? 10 : 20;
}

int cbr_s1(struct S1 a)
{
	if (a.x)
		bar();
	return 0;
}

int sel_u1(struct U1 a)
{
	return a.x ? 10 : 20;
}

int if_s15p(struct S15p a)
{
	return a.x ? 1 : 0;
}

int if_sa(struct Sa a)
{
	return a.x[0] ? 1 : 0;
}

/*
 * check-name: llvm-bitint-agg-bool-be
 * check-command: sparse-llvm-dis --arch=ppc64 -mbig-endian -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(5): trunc i128 .* to i70
 * check-output-pattern(4): sext i70 .* to i128
 * check-output-pattern(1): zext i70 .* to i128
 * check-output-contains: trunc i16 .* to i15
 * check-output-contains: sext i15 .* to i16
 * check-output-pattern(5): icmp ne i128 .* 0
 * check-output-contains: icmp ne i16 .* 0
 */
