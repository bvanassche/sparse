static int (*p1)(int __user *) = hook;
inline int hook(int __user *u)
{
	__context__(lock, 1);
	return *u;
}

inline int bar(int __user *u)
{
	__context__(lock, 1);
	return *u;
}
static int (*q1)(int __user *) = foo;
