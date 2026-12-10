static inline int helper(int x)
{
	return x << 40;
}

static inline int redecl(int x)
{
	int (*q)(int) = helper;

	return q(x);
}

static inline int redecl(int x);

static inline int self_redecl(int x)
{
	int (*q)(int) = self_redecl;

	return x ? q(x - 1) : (x << 40);
}

static inline int self_redecl(int x);

static inline int helper2(int x)
{
	return x << 41;
}

static inline int redecl2(int x)
{
	int (*q)(int) = helper2;

	return q(x);
}

static inline int redecl2(int x);

static inline int unused_helper(int x)
{
	return x << 42;
}

static inline int unused_redecl(int x)
{
	int (*q)(int) = unused_helper;

	return q(x);
}

static inline int unused_redecl(int x);
