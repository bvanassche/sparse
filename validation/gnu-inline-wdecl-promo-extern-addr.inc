#define __user __attribute__((noderef, address_space(__user)))
extern int lock;

extern inline __attribute__((gnu_inline)) int gi_pre_p(int __user *u)
{
	__context__(lock, 1);
	return *u;
}
