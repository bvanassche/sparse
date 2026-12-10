static int (*pre_fp)(int);
extern inline typeof(*pre_fp) pre_ext_inl;
inline typeof(*pre_fp) pre_bare_inl;
inline int pre_bare_inl(int x)
{
	return x;
}
