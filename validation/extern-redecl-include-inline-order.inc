inline int foo(void);
static inline int call_foo(void)
{
	return foo();
}

inline int bar(void);
static inline int call_bar(void)
{
	return bar();
}

extern inline __attribute__((gnu_inline)) int baz(void);
static inline int call_baz(void)
{
	return baz();
}
