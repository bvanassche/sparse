inline int f(void);
static inline int (*get_f(void))(void)
{
	return f;
}

struct sb;
extern struct sb vb;
static inline void blk_pre(void)
{
	extern struct sb vb;
	(void)&vb;
}
