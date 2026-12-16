static int __attribute__((aligned(16))) aligned_var;

struct S {
	int __attribute__((aligned(16))) member;
};

void test_auto_aligned(void)
{
	struct S s = { 0 };
	__auto_type a = aligned_var;
	__auto_type b = s.member;
	_Static_assert(_Alignof(a) == _Alignof(int), "var align leaked");
	_Static_assert(_Alignof(b) == _Alignof(int), "member align leaked");
}

/*
 * check-name: __auto_type does not inherit variable or member alignment
 * check-command: sparse -std=gnu11 -Wno-decl $file
 */
