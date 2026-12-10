inline int pre_c99_rec(int n)
{
	return n > 0 ? pre_c99_rec(n - 1) : 1;
}

extern inline __attribute__((gnu_inline)) int pre_gi_rec(int n)
{
	return n > 0 ? pre_gi_rec(n - 1) : 2;
}
