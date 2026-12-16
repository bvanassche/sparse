enum E : unsigned char;

void f_tu0(enum E x)
{
	(void)x;
}

static inline void call_f_tu0(void)
{
	extern void f_tu0(enum E x);
	f_tu0(1);
}
