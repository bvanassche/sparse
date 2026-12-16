struct pt_state {
	unsigned long a;
	unsigned long b;
	unsigned long c;
	unsigned long d;
	unsigned long e;
	unsigned char level;
	unsigned short flags;
};

static inline struct pt_state pt_init(unsigned long a, unsigned char level)
{
	return (struct pt_state){
		.a = a,
		.level = level,
	};
}

static inline unsigned long long map_helper(struct pt_state pts, int check)
{
	unsigned int isz = pts.level * 9U + 12U;

	if (check && isz > 12U)
		return 0;
	if (12U < isz)
		return 1ULL << (isz - 12U);
	if (12U == isz)
		return 0;
	return 1ULL << (12U - isz - 1U);
}

unsigned long long test_const_with_check(unsigned long a)
{
	struct pt_state pts = pt_init(a, 0);

	return map_helper(pts, 1);
}

unsigned long long test_const_no_check(unsigned long a)
{
	struct pt_state pts = pt_init(a, 0);

	return map_helper(pts, 0);
}

unsigned long long test_const_level1(unsigned long a)
{
	struct pt_state pts = pt_init(a, 1);

	return map_helper(pts, 0);
}

unsigned long test_zero_and_overwrite(unsigned long a)
{
	struct pt_state pts = {};

	pts.flags = 7;
	pts.a = a;
	return pts.b + pts.level + pts.flags;
}

struct wide_be {
	__int128 a;
	int b;
};

__int128 test_zero_i128_subload_be(int cond)
{
	struct wide_be box = {};

	if (cond)
		box.b = 42;
	return box.a;
}

/*
 * check-name: memops struct return sub-field forwarding (big-endian)
 * check-command: test-linearize --arch=ppc64 -mbig-endian -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\.64 *\$0$
 * check-output-contains: ret\.64 *\$512$
 * check-output-contains: ret\.64 *\$7$
 * check-output-contains: ret\.128 *\$0$
 * check-output-excludes: shl\.
 */
