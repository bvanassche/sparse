extern inline int fa(void);

inline int fb(void);
static inline int (*get_fb(void))(void)
{
	return fb;
}

inline int fc(void);
static inline int (*get_fc(void))(void)
{
	return fc;
}

static inline int g_shift(int x)
{
	return x << 40;
}

inline int fd(void);
inline int fg(void);
static inline int (*get_fd(void))(void)
{
	return fd;
}

static inline int helper_blk(void)
{
	int *p = 8;
	return (int)(long)p;
}
extern typeof(&helper_blk) fp_blk;
