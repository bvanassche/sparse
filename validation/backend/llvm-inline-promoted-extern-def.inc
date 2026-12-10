inline int pre_rec(int x)
{
	return x > 0 ? pre_rec(x - 1) + 1 : 0;
}

inline int pre_nocall(int x)
{
	return x + 10;
}

inline int pre_addr(int x)
{
	return x + 15;
}

inline int pre_late_addr(int x)
{
	return x + 16;
}

static inline int (*get_pre_late_addr_helper(void))(int)
{
	return pre_late_addr;
}

extern int pre_prom(int x);
inline int pre_prom(int x)
{
	return x + 17;
}

inline int pre_prom_after(int x)
{
	return x + 18;
}
extern int pre_prom_after(int x);

inline __attribute__((gnu_inline)) int pre_gnu(int x)
{
	return x + 19;
}
