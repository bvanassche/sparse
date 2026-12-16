struct __attribute__((packed)) P125 {
	unsigned char c:4;
	unsigned __int128 x:125;
};

struct __attribute__((packed)) P128s {
	unsigned char c:7;
	__int128 x:128;
};

struct __attribute__((packed)) P125bi {
	unsigned char c:4;
	unsigned _BitInt(125) x:125;
};

struct __attribute__((packed)) P120bi {
	unsigned char c:4;
	unsigned _BitInt(120) x:120;
};

struct U20bi {
	unsigned _BitInt(20) a:4;
	unsigned _BitInt(20) x:20;
};

unsigned __int128 get_x(struct P125 *p)
{
	return p->x;
}

__int128 get_x_s(struct P128s *p)
{
	return p->x;
}

unsigned _BitInt(125) get_x_bi(struct P125bi *p)
{
	return p->x;
}

unsigned _BitInt(120) get_x_120(struct P120bi *p)
{
	return p->x;
}

unsigned _BitInt(20) get_u20(struct U20bi *p)
{
	return p->x;
}

/*
 * check-name: llvm-bitfield-packed-128
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(3): load i136, ptr %.*, align 1$
 * check-output-contains: load i128, ptr %.*, align 1$
 * check-output-contains: lshr i136 %.*, 4
 * check-output-contains: lshr i136 %.*, 7
 * check-output-contains: trunc i136 %.* to i125
 * check-output-contains: zext i125 %.* to i128
 */
