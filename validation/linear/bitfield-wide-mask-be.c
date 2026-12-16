typedef unsigned _BitInt(128) u128;

struct bf128_3 {
	u128 a : 50;
	u128 b : 40;
	u128 c : 30;
};

u128 overwrite_c(void)
{
	struct bf128_3 s = { 0 };
	s.c = 0x123456;
	s.b = 0x789abc;
	return s.c;
}

u128 overwrite_b_100(u128 a_val, u128 b_val)
{
	struct {
		u128 a : 100;
		u128 b : 28;
	} s = { 0 };
	s.b = b_val;
	s.a = a_val;
	return s.b;
}

struct bf_small {
	u128 a : 40;
};

u128 write_small(struct bf_small *p, u128 v)
{
	struct bf_small s = { 0 };
	s.a = v;
	p->a = v;
	return s.a;
}

__int128 write_s128_bf(__int128 a, __int128 b)
{
	struct {
		__int128 x : 70;
		__int128 y : 50;
	} s = { .x = a };
	if (a)
		s.y = b;
	s.y = b;
	s.x = a;
	return s.y;
}

/*
 * check-name: bitfield-wide-mask-be
 * check-command: test-linearize --arch=ppc64 -mbig-endian -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: \$0xfffffffffc000000$
 * check-output-contains: \$0xfffffff000000000$
 * check-output-contains: \$0xff0000000000003f$
 * check-output-excludes: and\.128 .*, \$0x3ffffffffffff$
 * check-output-contains: store\.64.*8\\[
 */
