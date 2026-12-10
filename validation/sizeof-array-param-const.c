typedef int arr10[10];

static void f_arr(int a[10])
{
	enum { E = sizeof(a) };
	_Static_assert(E == sizeof(int *), "array parameter must decay");
}

static void f_typedef_arr(arr10 a)
{
	enum { E = sizeof(a) };
	_Static_assert(E == sizeof(int *), "typedef array parameter must decay");
}

static void f_fn(int fn(void))
{
	enum { E = sizeof(fn) };
	_Static_assert(E == sizeof(int (*)(void)), "function parameter must decay");
}

static void f_vla(int n, int a[n])
{
	enum { E = sizeof(a) };
	_Static_assert(E == sizeof(int *), "VLA parameter must decay");
}

static void f_kr(a)
	int a[10];
{
	enum { E = sizeof(a) };
	_Static_assert(E == sizeof(int *), "K&R array parameter must decay");
}

extern void f_proto(int a[10], char (*p)[sizeof(a)]);

static void check_proto(void)
{
	char buf[sizeof(int *)];
	f_proto((void *)0, &buf);
}


struct __attribute__((aligned(64))) aligned_s64 {
	char buf[64];
};

static int test_aligned_array_param(struct aligned_s64 a[10], char c[10], int b[10])
{
	enum {
		N = sizeof(typeof(a)[2]),
		AA = _Alignof(a),
		AC = _Alignof(c),
		AB = _Alignof(b),
	};
	_Static_assert(N == 2 * sizeof(struct aligned_s64 *), "N");
	_Static_assert(AA == _Alignof(struct aligned_s64 *), "AA");
	_Static_assert(AC == _Alignof(char *), "AC");
	_Static_assert(AB == _Alignof(int *), "AB");
	return N + AA + AC + AB;
}

static int test_kr_aligned_arr_param(a, b)
	struct aligned_s64 a[4] __attribute__((aligned(16)));
	int b[4];
{
	_Static_assert(_Alignof(a) == 16, "K&R aligned array param");
	_Static_assert(_Alignof(b) == _Alignof(int *), "K&R plain array param");
	return (int)sizeof(a) + (int)sizeof(b);
}

/*
 * check-name: sizeof-array-param-const
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-non-pointer-null -Wno-old-style-definition -Wvla $file
 *
 * check-error-start
sizeof-array-param-const.c:21:32: warning: Variable length array is used.
 * check-error-end
 */
