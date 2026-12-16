int eq_tilde(const void *p)
{
	return __builtin_object_size(p, 0) == ~(__SIZE_TYPE__)0;
}

int eq_cast_neg1(const void *p)
{
	return __builtin_object_size(p, 0) == (__SIZE_TYPE__)-1;
}

int eq_neg1(const void *p)
{
	return __builtin_object_size(p, 0) == -1;
}

int dyn_eq_tilde(const void *p)
{
	return __builtin_dynamic_object_size(p, 0) == ~(__SIZE_TYPE__)0;
}

int type2_zero(const void *p)
{
	return __builtin_object_size(p, 2) == 0;
}

__SIZE_TYPE__ ret_unknown(const void *p)
{
	return __builtin_object_size(p, 0);
}

__SIZE_TYPE__ neg_offset(void)
{
	char buf[8];
	char *p = buf + 4;

	return __builtin_object_size(p + (-2), 0);
}

/*
 * check-name: builtin-objsize-m32
 * check-command: test-linearize -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(5): ret\.32 *\$1
 * check-output-contains: ret\.32 *\$0xffffffff
 * check-output-contains: ret\.32 *\$6$
 * check-output-excludes: ret\.32 *\$0$
 */
