enum E : unsigned short;

short f_mismatch(int p, enum E x)
{
	return (short)(p + (int)x);
}

static inline int call_mismatch(int p)
{
	extern typeof(__builtin_choose_expr(_Alignof(enum E) == 2, 0.0, (short)0))
		f_mismatch(typeof(p), enum E x);
	return (int)f_mismatch(p, 0);
}

int f_typeof(enum E x)
{
	return (int)x;
}

typedef int fn_e_t(enum E);

static inline int call_typeof(void)
{
	extern typeof(fn_e_t) f_typeof;
	return f_typeof(1);
}

unsigned short g_plain = 1;

static inline unsigned short call_plain_obj(void)
{
	extern enum E g_plain;
	return g_plain;
}

int f_plain(unsigned short x)
{
	return (int)x;
}

static inline int call_plain_fn(void)
{
	extern int f_plain(enum E x);
	return f_plain(1);
}
