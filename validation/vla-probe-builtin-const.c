enum E1 : unsigned char;
struct B1 {
	enum E1 e;
};

int test_generic(int n, int (*x)[1])
{
	int a = _Generic(x,
		int (*)[sizeof(struct B1) + __builtin_constant_p(n)]: 1,
		default: 0);
	int b = _Generic(x,
		int (*)[sizeof(struct B1) + __builtin_safe_p(n++)]: 1,
		default: 0);
	return a + b;
}

void test_constexpr(int n)
{
	constexpr int (*p1)[sizeof(struct B1) + __builtin_constant_p(n)] = nullptr;
	constexpr int (*p2)[sizeof(struct B1) + __builtin_safe_p(n++)] = nullptr;
	(void)p1;
	(void)p2;
}

/*
 * check-name: vla-probe-builtin-const
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
