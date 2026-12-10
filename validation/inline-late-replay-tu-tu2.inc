static inline void tu_hook(void)
{
	__context__(2);
}

void f2(int n)
{
	caller_ctx();
	rec_ctx(n);
}
