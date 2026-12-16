enum e : unsigned char;

struct box {
	int pad;
	enum e e;
};

static inline int zero(void)
{
	return 0;
}

static inline int id_const(int x)
{
	return x;
}

static inline int sneaky(void)
{
	return (int)(sizeof(struct box) & 0);
}

unsigned long test_inline_arg1(void)
{
	auto s1 = __builtin_object_size(&((struct box){ .pad = 1, .e = (enum e)2 }), zero());
	auto s2 = __builtin_object_size(&((struct box){ .pad = 1, .e = (enum e)2 }), id_const(0));
	auto s3 = __builtin_object_size(&((struct box){ .pad = 1, .e = (enum e)2 }), sneaky());

	_Static_assert(sizeof(s1) > 0, "s1");
	_Static_assert(sizeof(s2) > 0, "s2");
	_Static_assert(sizeof(s3) > 0, "s3");
	return s1 + s2 + s3;
}

enum e : unsigned char { E0 = 1 } __attribute__((aligned(16)));

_Static_assert(sizeof(struct box) == 32, "must not freeze");

/*
 * check-name: bos-inline-arg1-probe
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
