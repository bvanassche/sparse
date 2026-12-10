static inline int leaf1(void);
static inline int wrapper1(void)
{
	return leaf1();
}

static inline int leaf2(void);
static inline int mid2(void);
static inline int wrapper2(void)
{
	return mid2();
}

static inline int leaf3(void);
static inline int mid3(void)
{
	return leaf3();
}
static inline int wrapper3(void)
{
	return mid3();
}
