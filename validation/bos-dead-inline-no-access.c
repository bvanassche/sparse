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

unsigned long test_bos_dead_probe(void)
{
	char buf[8];
	return 0 ? __builtin_object_size(buf, helper_takes_sub()) : 0;
}

/*
 * check-name: bos-dead-inline-no-access
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
