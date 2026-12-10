static inline int leaf(void);

static inline int wrapper(void)
{
	return leaf();
}
