struct Inner {
	int x;
	int y;
};

struct Outer {
	int a;
	struct Inner b;
};

constexpr struct Inner inner = { 10, 20 };
constexpr struct Outer outer = { 1, inner };
constexpr struct Outer outer2 = { 2, outer.b };
constexpr struct Inner partial = { .x = 7 };
constexpr struct Outer outer3 = { .b = partial };
constexpr struct Inner arr[2] = { [0 ... 1] = inner };

int get_nested(void)
{
	return outer.b.y;
}

int get_nested_deref(void)
{
	return outer2.b.y;
}

int get_nested_default(void)
{
	return outer3.b.y;
}

int get_nested_arr(void)
{
	return arr[1].y;
}

/*
 * check-name: constexpr-nested-struct
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(3): ret\\.32 *\\$20
 * check-output-contains: ret\\.32 *\\$0
 * check-output-excludes: load\\.
 */
