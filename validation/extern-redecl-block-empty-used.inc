extern inline int blk_fn(void);
void pre_f(void)
{
	extern typeof(&blk_fn) blk_x;
}
int (*blk_x)(void) = (void *)0;

extern inline int ext_fn(void);
inline int ind_fn(void);
static inline int (*pre_h(void))(void)
{
	return ind_fn;
}
