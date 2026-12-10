extern inline __attribute__((gnu_inline)) int h_gnu_unused(void)
{
	int *p = 1;
	return 0;
}
extern int h_gnu_unused(void);

static inline int unused_gnu_wrapper(void)
{
	return (int)sizeof(typeof(typeof(&h_gnu_unused)));
}

extern int h_fwd_unused(void);

static inline int unused_fwd_wrapper(void)
{
	return (int)sizeof(typeof(typeof(&h_fwd_unused)));
}

extern inline __attribute__((gnu_inline)) int h_fwd_unused(void)
{
	int *p = 1;
	return 0;
}

static inline int h_blk_unused(void)
{
	int *p = 1;
	return 0;
}

static inline int unused_blk_wrapper(void)
{
	extern int h_blk_unused(void);
	return (int)sizeof(typeof(typeof(&h_blk_unused)));
}

static inline int h_blk_used(void)
{
	int *p = 1;
	return 0;
}

static inline int used_blk_wrapper(void)
{
	extern int h_blk_used(void);
	return (int)sizeof(typeof(typeof(&h_blk_used)));
}

extern inline __attribute__((gnu_inline)) int h_gnu_tu1(void)
{
	int *p = 1;
	return 0;
}
extern int h_gnu_tu1(void);

extern inline __attribute__((gnu_inline)) int h_gnu_tu2(void)
{
	int *p = 1;
	return 0;
}
extern int h_gnu_tu2(void);

extern int h_fwd_tu2(void);
extern inline __attribute__((gnu_inline)) int h_fwd_tu2(void)
{
	int *p = 1;
	return 0;
}
