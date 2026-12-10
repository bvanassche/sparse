inline int tu_inl(int x);
static int tu_static(int x);

inline int pre_f(int x)
{
	return tu_inl(x) + 1;
}
extern int pre_f(int x);

inline int pre_g(int x)
{
	__context__(1);
	return tu_static(x) + 1;
}
extern int pre_g(int x);
