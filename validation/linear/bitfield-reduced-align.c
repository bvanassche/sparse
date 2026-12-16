typedef unsigned int __attribute__((aligned(2))) u32_a2;

struct S {
	unsigned short a;
	u32_a2 bf : 8;
};

int read_bf(struct S *p)
{
	return p->bf;
}

/*
 * check-name: bitfield-reduced-align
 * check-command: test-linearize -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: load\\.16
 * check-output-excludes: load\\.32
 */
