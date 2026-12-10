static inline int tu_hook(int x)
{
	return x + 10;
}

static inline int tu_hook2(int x)
{
	return x + 20;
}

static inline int tu_hook3(int x)
{
	return x + 30;
}

int call_tu1(int x)
{
	return pre_fp(x) + pre_call(x) + pre_arr[0](x) + cyc_a.other->fn(x);
}
