typedef void *cap_t __attribute__((capability("lock")));

static int *test_ternary(int *p)
{
	_Static_assert(_Generic(1 ? p : (cap_t)0, int *: 1, default: 0),
		       "(cap_t)0 is a null pointer constant");
	return 1 ? p : (cap_t)0;
}

static void test_nullptr(void)
{
	typeof(nullptr) np = (cap_t)0;
	(void)np;
}

static void test_as(void)
{
	int __attribute__((address_space(1))) *ap = (cap_t)0;
	(void)ap;
}

/*
 * check-name: thread-safety: capability 'void *' zero cast is a null pointer constant
 * check-command: sparse -std=c23 -Wno-decl $file
 */
