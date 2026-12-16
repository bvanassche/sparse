struct S128 {
	signed _BitInt(128) a : 65;
	signed _BitInt(128) b : 10;
};

struct S32 {
	int a : 10;
	int b : 10;
	int c : 10;
};

struct S64 {
	long long a : 10;
	long long b : 10;
	long long c : 10;
};

void store_neg_bi128_bf(struct S128 *s)
{
	s->b = -1;
}

void store_neg_s32_bf(struct S32 *s)
{
	s->b = -1;
}

void store_neg_s64_bf(struct S64 *s)
{
	s->b = -1;
}

/*
 * check-name: bitfield-signed-neg-store
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: or\\.64 .*\\$0x7fe$
 * check-output-contains: or\\.32 .*\\$0xffc00$
 * check-output-contains: or\\.64 .*\\$0xffc00$
 * check-output-excludes: \\$-2$
 * check-output-excludes: \\$0xfffffc00$
 */
