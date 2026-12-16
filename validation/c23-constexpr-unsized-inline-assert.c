struct sf_e5;

static inline int fn_e5_ce(void)
{
	constexpr int a[] = {
		__builtin_choose_expr(
			__builtin_has_attribute(struct sf_e5, designated_init),
			10, 20)
	};
	_Static_assert(sizeof(a) == sizeof(int), "sz");
	return a[0];
}

struct sf_e5 {
	int x;
} __attribute__((designated_init));

int main(void)
{
	return fn_e5_ce();
}

/*
 * check-name: c23-constexpr-unsized-inline-assert
 * check-command: sparse -std=gnu23 -Wno-decl -fdump-ir=linearize $file
 *
 * check-output-ignore
 * check-output-contains: phisrc\.32.*\$10
 */
