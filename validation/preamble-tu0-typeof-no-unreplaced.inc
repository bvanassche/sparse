struct sf9;

typedef typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf9, address_space),
	0ULL, (unsigned short)0)) r9_t;

int tu0_fn9(int n)
{
	int x = 1;
	r9_t a[n];

	return (int)sizeof(r9_t[n]) +
	       (int)sizeof(typeof(x + (r9_t)0)) +
	       (int)sizeof(a);
}
