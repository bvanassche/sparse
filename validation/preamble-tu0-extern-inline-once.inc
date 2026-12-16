struct sf;

inline __attribute__((gnu_inline))
int once_tu0(typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, designated_init), 0L, 0)) x)
{
	return (int)x;
}

void *p_tu0 = &once_tu0;
