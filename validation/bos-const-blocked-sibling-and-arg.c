enum e1 : unsigned char;
struct box1 {
	int pad;
	enum e1 e;
};

unsigned long test_sibling_no_leak(int ext)
{
	int a = 1;
	auto sz = __builtin_object_size(
		&((struct box1){ .pad = 1, .e = (enum e1)2 }),
		(__builtin_safe_p(a) - 1) + __builtin_constant_p(ext));
	_Static_assert(sizeof(sz) > 0, "sz1");
	return sz;
}

enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
_Static_assert(sizeof(struct box1) == 32, "must not freeze");

enum e2 : unsigned char;
struct box2 {
	int pad;
	enum e2 e;
};

static inline int helper_mut_arg(int y)
{
	for (int i = 0; i < 2; i++) {
		unsigned long sz = __builtin_object_size(
			&((struct box2){ .pad = 1, .e = (enum e2)2 }), y);
		y = 1;
		(void)sz;
	}
	return 1;
}

void test_mut_arg(void)
{
	int a[helper_mut_arg(0)];
	auto p = &a;
	_Static_assert(sizeof(p) > 0, "force");
}

enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
_Static_assert(sizeof(struct box2) == 8, "mutated inline_arg must freeze");

/*
 * check-name: bos-const-blocked-sibling-and-arg
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla $file
 */
