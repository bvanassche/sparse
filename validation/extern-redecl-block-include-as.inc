#define __as1 __attribute__((address_space(1)))

struct sf;
extern struct sf sv;
extern void *vp;

static inline void blk1(void)
{
	extern void blk_as(void);
	(void)blk_as;
}

static inline void blk2(void)
{
	extern void blk_as(void);
	(void)blk_as;
}

inline void blk_as(void)
{
	vp = &sv;
}

inline void blk_as_after(void)
{
	vp = &sv;
}

static inline void blk_after(void)
{
	extern void blk_as_after(void);
	(void)blk_as_after;
}
