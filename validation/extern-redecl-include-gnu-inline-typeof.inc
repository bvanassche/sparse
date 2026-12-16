static inline int helper(void)
{
	return 1;
}

extern inline __attribute__((gnu_inline)) int pre_fn(int x)
{
	return x + 1;
}

inline __attribute__((gnu_inline))
typeof(typeof(*(sizeof(&helper) ? (int (*)(int))0 : (int (*)(int))0))) pre_fn;

inline __attribute__((gnu_inline))
typeof(typeof(*(sizeof(&helper) ? (int (*)(int))0 : (int (*)(int))0))) pre_fn_rev;

extern inline __attribute__((gnu_inline)) int pre_fn_rev(int x)
{
	return x + 2;
}
