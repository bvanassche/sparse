struct S {
	int a[({ { 4; } })];
};
_Static_assert(sizeof(struct S) == 4 * sizeof(int), "nested stmt expr array");

static void test_div_zero_bound(void)
{
	int a[1 / 0];
	(void)a;
}

/*
 * check-name: thread-safety-provenance-array
 * check-command: sparse -std=c23 -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-provenance-array.c:8:17: warning: division by zero
thread-safety-provenance-array.c:8:17: warning: Variable length array is used.
 * check-error-end
 */
