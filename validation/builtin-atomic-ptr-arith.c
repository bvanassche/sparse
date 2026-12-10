static char *atomic_fetch_add_ptr(char **p, long d)
{
	return __atomic_fetch_add(p, d, 0);
}

static char *atomic_fetch_sub_ptr(char **p, int d)
{
	return __atomic_fetch_sub(p, d, 0);
}

static int *atomic_add_fetch_ptr(int **p, long d)
{
	return __atomic_add_fetch(p, d, 0);
}

static int *atomic_sub_fetch_ptr(int **p, long d)
{
	return __atomic_sub_fetch(p, d, 0);
}

static char *sync_fetch_and_add_ptr(char **p, long d)
{
	return __sync_fetch_and_add(p, d);
}

static char *sync_fetch_and_sub_ptr(char **p, long d)
{
	return __sync_fetch_and_sub(p, d);
}

static int *sync_add_and_fetch_ptr(int **p, long d)
{
	return __sync_add_and_fetch(p, d);
}

static int *sync_sub_and_fetch_ptr(int **p, long d)
{
	return __sync_sub_and_fetch(p, d);
}

static long *sync_add_and_fetch_ptr_compat(long **p, long *v)
{
	return __sync_add_and_fetch(p, v);
}

static char *atomic_fetch_add_ptr_bad(char **p, int *bad)
{
	return __atomic_fetch_add(p, bad, 0);
}

/*
 * check-name: builtin-atomic-ptr-arith
 *
 * check-error-start
builtin-atomic-ptr-arith.c:48:38: warning: incorrect type in argument 2 (different type sizes)
builtin-atomic-ptr-arith.c:48:38:    expected char *
builtin-atomic-ptr-arith.c:48:38:    got int *bad
 * check-error-end
 */
