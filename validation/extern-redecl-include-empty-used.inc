extern inline int ext_fn(void);
inline int indirect_fn(void);
static inline int (*pre_h(void))(void)
{
	return indirect_fn;
}
int pre_use = (int)sizeof(&ext_fn) + (int)sizeof(&pre_h);
