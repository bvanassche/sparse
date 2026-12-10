static inline int shook(int __user *u)
{
	return *u + 1 / 0;
}
static int (*p1)(int __user *) = swrapper;
