static inline int counter(void)
{
	static int c = 5;

	return ++c;
}
