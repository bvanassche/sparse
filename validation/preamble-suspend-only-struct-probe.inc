enum E : unsigned char;
struct Box {
	enum E e;
};
extern struct Box g_box;

typedef typeof(__builtin_choose_expr(
	_Alignof(g_box) == 16,
	(double *)0, (int *)0)) t_box;

void f(t_box x)
{
	(void)x;
}

static inline void call_f(int *p)
{
	extern void f(t_box x);
	f(p);
}
