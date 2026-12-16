typedef unsigned int __attribute__((bitwise)) be32;

static inline int sub_never_used(void)
{
	return (int)(be32)1;
}

static inline int helper_takes_sub(void)
{
	int (*fp)(void) = sub_never_used;
	return fp != nullptr ? 0 : 1;
}

int test_dead_if(void)
{
	if (0)
		return helper_takes_sub();
	return 0;
}

/*
 * check-name: dead-if-inline-no-access
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
