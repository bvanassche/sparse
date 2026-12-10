static inline int helper_a(void)
{
	int *p = 1;
	return (int)(long)p;
}

int (*u_fa2(void))(void)
{
	return fa;
}

extern inline int fa(void)
{
	int *q = 1;
	int (*fp)(void) = helper_a;
	return (int)(long)q + fp();
}

static inline int helper_b(void)
{
	int *p = 2;
	return (int)(long)p;
}

inline int fb(void)
{
	int *q = 2;
	int (*fp)(void) = helper_b;
	return (int)(long)q + fp();
}

int (*(*u_fb2(void))(void))(void)
{
	return get_fb;
}

static inline int helper_c(void)
{
	int *p = 3;
	return (int)(long)p;
}

inline int fc(void)
{
	int *q = 3;
	int (*fp)(void) = helper_c;
	return (int)(long)q + fp();
}

int (*(*u_fc2(void))(void))(void)
{
	return get_fc;
}

int (*u_sh2(void))(int)
{
	return g_shift;
}

inline int fd(void)
{
	int (*fp)(void) = fg;
	return fp();
}

int (*(*u_fd2(void))(void))(void)
{
	return get_fd;
}

int u_blk2(void)
{
	return fp_blk();
}
