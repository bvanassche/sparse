static inline int helper(int x);
static inline int wrap2(int x)
{
	return helper(x);
}
static inline int (*get_w2(void))(int)
{
	return &wrap2;
}

static inline int wrap(int x)
{
	return helper(x);
}
static inline int wrap(int x);

static int ni_helper(int x);
static inline int wrap_ni(int x)
{
	return ni_helper(x);
}
