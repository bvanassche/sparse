static inline void tu_hook(void)
{
	__context__(1);
}

void f1(int n)
{
	caller_ctx();
	rec_ctx(n);
}
