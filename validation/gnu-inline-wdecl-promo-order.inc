#define __user __attribute__((noderef, address_space(__user)))
extern int lock;
extern inline __attribute__((gnu_inline)) int foo_b(int __user *u)
{
	__context__(lock, 1);
	return *u;
}
extern inline __attribute__((gnu_inline)) int foo_a(int __user *u)
{
	__context__(lock, 1);
	return *u;
}
