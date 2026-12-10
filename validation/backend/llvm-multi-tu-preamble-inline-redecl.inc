static int helper(int);
static inline int wrap(int x)
{
	return helper(x);
}
static int wrap(int x);
static inline int wrap2(int x)
{
	return x > 0 ? wrap2(x - 1) : helper(x);
}
