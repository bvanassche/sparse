inline int tu_c99_rec(int n)
{
	return n > 0 ? tu_c99_rec(n - 1) : 1;
}

extern inline __attribute__((gnu_inline)) int tu_gi_rec(int n)
{
	return n > 0 ? tu_gi_rec(n - 1) : 2;
}

inline int ext_only_rec(int n)
{
	return n > 0 ? ext_only_rec(n - 1) : 3;
}

int use_tu1(int n)
{
	return pre_c99_rec(n) + pre_gi_rec(n) +
	       tu_c99_rec(n) + tu_gi_rec(n) + ext_only_rec(n);
}
