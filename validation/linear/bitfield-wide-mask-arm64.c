typedef unsigned _BitInt(128) u128;

struct bf128_3 {
	u128 a : 50;
	u128 b : 40;
	u128 c : 30;
};

u128 write_c_hi(void)
{
	struct bf128_3 s = { 0 };
	s.a = 1;
	s.c = 0x123456;
	return s.c;
}

/*
 * check-name: bitfield-wide-mask-arm64
 * check-command: test-linearize --arch=arm64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: \$0xff00000003ffffff$
 * check-output-excludes: \$0xf00000003fffffff$
 */
