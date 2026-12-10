static int s = 10;
static int get_s(void)
{
	return s;
}
static inline int get_si(void)
{
	return s;
}
static int helper(int);
static int mid(int x)
{
	return helper(x);
}
