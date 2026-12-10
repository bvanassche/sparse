void *tu1_p = &ext_fn;
void *tu1_h = &pre_h;

extern inline int ext_fn(void)
{
	return 1;
}

inline int ind_fn(void)
{
	return 2;
}
