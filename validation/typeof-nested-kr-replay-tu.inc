static inline int h_kr_tu(void)
{
	int *p = 1;
	(void)p;
	return 42;
}
typedef typeof((void)&h_kr_tu, 0) T_kr_tu;
typedef T_kr_tu T_kr_tu;
