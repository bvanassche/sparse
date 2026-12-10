/*
 * Constant lookup on an unsorted overlapping initializer (init_unsorted = 1)
 * must not break early on entry->init_offset > offset and must return the last
 * overriding entry for each member.
 */
struct S {
	int a;
	int b;
};

static constexpr struct S s1 = { .b = 5, .a = 6, .b = 7 };
_Static_assert(s1.a == 6, "s1.a");
_Static_assert(s1.b == 7, "s1.b");

void f(void)
{
	constexpr struct S s2 = { .b = 1, .a = 2, .b = 3 };
	_Static_assert(s2.a == 2, "s2.a");
	_Static_assert(s2.b == 3, "s2.b");
}

/*
 * check-name: constexpr-init-unsorted
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-override-init $file
 */
