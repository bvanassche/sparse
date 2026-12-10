static inline int pre_helper(int __user *u)
{
	return *u;
}

int f1(int __user *u)
{
	extern int pre_get_inl(int __user *);
	int (*p)(int __user *) = pre_get_inl;

	return p(u);
}
