enum e1 : unsigned char;
struct box1 {
	char pad;
	enum e1 e;
};

static inline int check_fn(void)
{
	constexpr int a[sizeof(struct box1)] = { 1, 2 };
	auto check_ptr = &a;
	auto check_cl = (constexpr int[sizeof(struct box1)]){ 1 };
	_Static_assert(sizeof(*check_ptr) == sizeof(struct box1) * sizeof(int), "arr size");
	_Static_assert(sizeof(check_cl) == sizeof(int *), "cl decayed ptr");
	return (*check_ptr)[0] + check_cl[0];
}

enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));

int caller(void)
{
	return check_fn();
}

/*
 * check-name: constexpr array bounds re-evaluated conservatively after tag completion
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
