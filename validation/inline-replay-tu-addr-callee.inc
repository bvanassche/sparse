#define __user __attribute__((noderef, address_space(__user)))
static inline int shook(int __user *u);
static inline int swrapper(int __user *u)
{
	int (*fp)(int __user *) = shook;
	return fp(u);
}
