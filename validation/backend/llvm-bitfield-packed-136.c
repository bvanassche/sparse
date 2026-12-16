struct __attribute__((packed)) P125_tail {
	unsigned char head:4;
	unsigned _BitInt(125) x:125;
	unsigned char tail:7;
};

struct __attribute__((packed)) P128_tail {
	unsigned char head:7;
	unsigned _BitInt(128) x:128;
	unsigned char tail:1;
};

void set_x125(struct P125_tail *p, unsigned _BitInt(125) v)
{
	p->x = v;
}

void set_x128(struct P128_tail *p, unsigned _BitInt(128) v)
{
	p->x = v;
}

/*
 * check-name: llvm-bitfield-packed-136
 * check-command: sparse-llvm-dis -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: and i136 %R[0-9]*\\., -680564733841876926926749214863536422897$
 * check-output-contains: and i136 %R[0-9]*\\., -43556142965880123323311949751266331066241$
 * check-output-pattern(2): store i136
 */
