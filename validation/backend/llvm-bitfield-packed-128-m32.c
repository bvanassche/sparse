struct __attribute__((packed)) P125bi {
	unsigned char c:4;
	unsigned _BitInt(125) x:125;
};

unsigned _BitInt(125) get_x_bi(struct P125bi *p)
{
	return p->x;
}

/*
 * check-name: llvm-bitfield-packed-128-m32
 * check-command: sparse-llvm-dis -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: load i136, ptr %.*, align 1$
 * check-output-contains: lshr i136 %.*, 4
 * check-output-contains: trunc i136 %.* to i125
 */
