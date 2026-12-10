inline int pre_rec(int x)
{
	return x > 0 ? pre_rec(x - 1) + 1 : 0;
}

inline int pre_nocall(int x)
{
	return x + 10;
}

extern int pre_prom(int x);
inline int pre_prom(int x)
{
	return x + 11;
}

inline int pre_prom_after(int x)
{
	return x + 12;
}
extern int pre_prom_after(int x);

inline __attribute__((gnu_inline)) int pre_gnu(int x)
{
	return x + 13;
}
