extern inline int f(void);
extern inline int f(void);

static inline int inner(void)
{
	int y = (void *)0;
	return y;
}

inline int g(void);
static inline int (*get_g(void))(void)
{
	return g;
}
