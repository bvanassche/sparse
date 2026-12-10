int foo(void)
{
	return 1;
}

inline int bar(void)
{
	return 10;
}

extern inline __attribute__((gnu_inline)) int baz(void)
{
	return 100;
}
