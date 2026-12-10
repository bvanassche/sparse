static inline int h_si(int x)
{
	return x + 1;
}
int (*fp1)(int) = wrap_si;
