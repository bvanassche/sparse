enum e : unsigned char;
struct box {
	int pad;
	enum e e;
};

unsigned long test_bcp_local(void)
{
	int x = 1;
	auto sz = __builtin_object_size(&((struct box){ .pad = 1, .e = (enum e)2 }),
					__builtin_constant_p(x));
	_Static_assert(sizeof(sz) > 0, "sz");
	return sz;
}

static inline unsigned long helper_mutable_local(void)
{
	int y = 0;
	unsigned long sz = __builtin_object_size(
		&((struct box){ .pad = 1, .e = (enum e)2 }), y);
	y = 1;
	return sz;
}

unsigned long caller_mutable_local(void)
{
	return helper_mutable_local();
}

enum e : unsigned char { E0 = 1 } __attribute__((aligned(16)));
_Static_assert(sizeof(struct box) == 8, "bcp(x) is 1, must not skip freeze");

/*
 * check-name: bos-bcp-local-freeze
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
