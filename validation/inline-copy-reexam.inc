#define __as1 __attribute__((address_space(1)))

enum ef : unsigned char;
struct box {
	char c;
	enum ef e;
};
extern struct box g;
extern struct box *gp;

static inline int check_sz(int sub)
{
	return 100 / ((int)sizeof(g) - sub);
}

static inline int check_type_sz(int sub)
{
	return 100 / ((int)sizeof(struct box) - sub);
}

static inline int check_al(int sub)
{
	return 100 / ((int)_Alignof(g) - sub);
}

static inline int check_off(int sub)
{
	return 100 / ((int)__builtin_offsetof(struct box, e) - sub);
}

static inline int check_ptr(int sub)
{
	return 100 / ((int)((char *)(gp + 1) - (char *)gp) - sub);
}

struct sf;
extern struct sf sv;
extern struct sf *sfp;
extern void *vp;

static inline void assign_sv(void)
{
	vp = &sv;
}

static inline void assign_sfp(void)
{
	vp = sfp;
}

static inline int cmp_sfp(void)
{
	return sfp == vp;
}

static inline void *cond_sfp(int c)
{
	return c ? &sv : vp;
}
