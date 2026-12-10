/*
 * Omitted subobjects inside nested structs, unions, and arrays of C23
 * constexpr objects must synthesize matching zero default initializers
 * rather than failing lookup or emitting runtime loads.
 */
struct inner {
	int a;
	int b;
	double d;
};

struct outer {
	int x;
	struct inner in;
};

constexpr struct outer o1 = { .x = 1, .in.a = 2 };
_Static_assert(o1.in.a == 2, "o1.in.a");
_Static_assert(o1.in.b == 0, "o1.in.b");

constexpr struct outer o2 = { .x = 1 };
_Static_assert(o2.in.a == 0, "o2.in.a");
_Static_assert(o2.in.b == 0, "o2.in.b");

struct deep {
	char c;
	struct outer out;
};

constexpr struct deep d1 = { .c = 3 };
_Static_assert(d1.out.x == 0, "d1.out.x");
_Static_assert(d1.out.in.b == 0, "d1.out.in.b");

union u {
	struct inner in;
	long long l;
};

constexpr union u u1 = { .in.a = 5 };
_Static_assert(u1.in.b == 0, "u1.in.b");

struct with_union {
	int x;
	union u u;
};

constexpr struct with_union w1 = { .x = 4 };
_Static_assert(w1.u.in.a == 0, "w1.u.in.a");
_Static_assert(w1.u.in.b == 0, "w1.u.in.b");

constexpr struct inner arr[2][2] = { [0][0].a = 1 };
int f_arr(void)
{
	return arr[1][1].b;
}

struct with_arr {
	int x;
	struct inner a[2];
};

constexpr struct with_arr s_arr = { .x = 1 };
int f_s_arr(void)
{
	return s_arr.a[1].b;
}

double f_double(void)
{
	return o2.in.d;
}

/*
 * check-name: c23-constexpr-nested-default
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: load\\.
 * check-output-pattern(2): ret\\.32 *\\$0$
 * check-output-contains: setfval\\.64
 */
