static inline int leaf1(void)
{
	return 1;
}

static inline int leaf2(void)
{
	return 1;
}

static inline int mid2(void)
{
	return leaf2();
}

static inline int leaf3(void)
{
	return 1;
}

static int (*tu1_p1)(void) = &wrapper1;
static int (*tu1_p2)(void) = &wrapper2;
static int (*tu1_p3)(void) = &wrapper3;
