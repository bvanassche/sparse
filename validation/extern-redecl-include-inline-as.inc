#define __as1 __attribute__((address_space(1)))

struct sf;
extern struct sf sv;
extern struct sf *gp;
extern void *vp;

static inline void assign_sv(void)
{
	vp = &sv;
}
static inline void assign_sv(void);

static inline void assign_gp(void)
{
	vp = gp;
}
static inline void assign_gp(void);

static inline int cmp_gp(void)
{
	return gp == vp;
}
static inline int cmp_gp(void);

static inline void *cond_gp(int c)
{
	return c ? &sv : vp;
}
static inline void *cond_gp(int c);

static inline void *cast_sv(void)
{
	return (void *)&sv;
}
static inline void *cast_sv(void);

static inline void assign_ool(void)
{
	vp = &sv;
}
static inline void assign_ool(void);

static inline int *conflict_fn(int x)
{
	return (void *)0;
}
static inline void *conflict_fn(int x);
