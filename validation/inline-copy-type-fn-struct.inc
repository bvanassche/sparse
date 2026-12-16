#define __as1 __attribute__((address_space(1)))
struct sf;

static inline int check_fn_hasattr(int sub)
{
	char (*(*fp)(void))[__builtin_has_attribute(struct sf, address_space) ? 4 : 1] = (void *)0;
	return 100 / ((int)sizeof(*fp()) - sub);
}

static inline int check_fn_param_choose(int call)
{
	void (*fp)(typeof(__builtin_choose_expr(__builtin_has_attribute(struct sf, address_space), 0, (short)0)) *p) = (void *)0;
	int x = 0;
	if (call)
		fp(&x);
	return 0;
}

static inline int check_struct_hasattr(int sub)
{
	return 100 / ((int)sizeof(struct { char a[__builtin_has_attribute(struct sf, address_space) ? 4 : 1]; }) - sub);
}

static inline int check_union_hasattr(int sub)
{
	return 100 / ((int)sizeof(union { char a[__builtin_has_attribute(struct sf, address_space) ? 4 : 1]; }) - sub);
}

static inline int check_named_local_struct(int sub, int c)
{
	struct local_s {
		struct local_s *next;
		char a[__builtin_has_attribute(struct sf, address_space) ? 4 : 1];
	};
	struct local_s x = { (void *)0, { 1 } };
	struct local_s y = x;
	struct local_s z = c ? x : y;
	x.next = &y;
	y = z;
	return 100 / ((int)sizeof(y.a) - sub);
}

static inline int check_static_local_struct(void)
{
	struct ls { char a[4]; };
	static struct ls cached;
	struct ls x = cached;
	cached = x;
	return (int)sizeof(x);
}

typedef struct { char a[4]; } file_anon_t;
extern file_anon_t g_file_anon;

static inline file_anon_t check_file_anon_struct(void)
{
	file_anon_t x = g_file_anon;
	g_file_anon = x;
	return x;
}
