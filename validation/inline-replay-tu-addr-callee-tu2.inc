static inline int shook(int __user *u)
{
	return *u + 2 / 0;
}
static int (*p2)(int __user *) = swrapper;
