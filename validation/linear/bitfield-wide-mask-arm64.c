typedef unsigned _BitInt(128) u128;

struct bf128_3 {
	u128 a : 50;
	u128 b : 40;
	u128 c : 30;
};

u128 write_c_hi(struct bf128_3 *p)
{
	p->a = 1;
	p->c = 0x123456;
	return p->c;
}

/*
 * check-name: bitfield-wide-mask-arm64
 * check-command: test-linearize --arch=arm64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: \$0xff00000003ffffff$
 * check-output-excludes: \$0xf00000003fffffff$
 */
