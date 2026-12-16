struct S;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct S, designated_init),
	(double *)0, (int *)0)) t_s;
void f_s(t_s x)
{
	(void)x;
}
static inline void call_s(int *p)
{
	extern void f_s(t_s x);
	f_s(p);
}

enum E : unsigned char;
typedef typeof(__builtin_choose_expr(
	_Alignof(enum E) == 16,
	(double *)0, (int *)0)) t_e;
void f_e(t_e x)
{
	(void)x;
}
static inline void call_e(int *p)
{
	extern void f_e(t_e x);
	f_e(p);
}
