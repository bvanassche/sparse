extern int pre_prom_rec(int x);
inline int pre_prom_rec(int x)
{
	return x > 0 ? pre_prom_rec(x - 1) + 1 : 0;
}

inline __attribute__((gnu_inline)) int pre_gnu_rec(int x)
{
	return x > 0 ? pre_gnu_rec(x - 1) + 1 : 0;
}

static int tu_static(int x);
inline int pre_tu_callee(int x)
{
	return tu_static(x) + 1;
}
extern int pre_tu_callee(int x);
