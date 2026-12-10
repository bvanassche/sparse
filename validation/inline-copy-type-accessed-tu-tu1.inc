static inline int h_bad_in_tu2(void)
{
	return 1;
}

int (*tu1(void))(void)
{
	return outer;
}
