#define __user __attribute__((noderef, address_space(__user)))
extern int lock;

inline int hook(int __user *u);

inline int bar(int __user *u);
inline int foo(int __user *u)
{
	return bar(u);
}
inline int foo(int __user *u);
