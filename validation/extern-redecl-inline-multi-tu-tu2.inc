extern inline __attribute__((gnu_inline)) int dup_ei(int x)
{
	return x + 2;
}
extern int dup_ei(int x);

inline int dup_bare(int x)
{
	return x + 2;
}

int call_in_tu2(void)
{
	return bare_def(1) + bare_proto(2);
}
