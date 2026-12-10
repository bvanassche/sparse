#define __as1 __attribute__((address_space(1)))

enum ef : unsigned char;
struct box {
	char pad;
	enum ef e;
};

struct sp {
	int a;
} __attribute__((packed));

struct sn {
	int a;
};

static inline int f_ha_vla(int n)
{
	return __builtin_has_attribute(int[n], packed);
}

static inline int f_ha_choose(void)
{
	struct sp sp;
	struct sn sn;

	return __builtin_has_attribute(
		typeof(__builtin_choose_expr(sizeof(struct box) == 32, sp, sn)),
		packed);
}

static inline int f_ha_typeof_as(int c)
{
	int __as1 sv = 0;
	int *vp = (void *)0;

	return __builtin_has_attribute(typeof(c ? &sv : vp), packed);
}

static inline int f_ha_typeof_local(int n)
{
	int a[n];

	return __builtin_has_attribute(typeof(a), packed);
}
