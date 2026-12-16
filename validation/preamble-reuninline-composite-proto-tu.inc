enum G : unsigned char;

static inline void h_inl(void (*cb)(typeof(__builtin_choose_expr(
	_Alignof(enum G) == 16, (long *)0, (short *)0))));
static inline void h_inl(void (*cb)())
{
	cb((int *)0);
}
