static inline int helper(int x)
{
	return x + 1;
}
static int ni_helper(int x)
{
	return x + 1;
}

int (*(*f1_w2(void))(void))(int)
{
	return &get_w2;
}
int (*f1_w(void))(int)
{
	return &wrap;
}
int (*f1_ni(void))(int)
{
	return &wrap_ni;
}
int c1(int x)
{
	return wrap(x);
}
