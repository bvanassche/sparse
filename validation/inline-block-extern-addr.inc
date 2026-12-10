#define __user __attribute__((noderef, address_space(__user)))
extern int lock;

static inline int pre_helper(int __user *u);
static inline int pre_get_inl(int __user *u)
{
	__context__(lock, 1);
	return pre_helper(u);
}
