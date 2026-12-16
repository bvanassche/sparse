typedef unsigned int __attribute__((bitwise)) be32;

static unsigned long t1(be32 n)
{
	return sizeof(({ int a[n]; 0; }));
}

static unsigned long t2(be32 n)
{
	return sizeof((void)0, *(int (*)[n])0);
}

static unsigned long t3(be32 n)
{
	return sizeof(1 ? (void *)0 : (int (*)[n])0);
}

/*
 * check-name: bitwise-sizeof-vla-probe-defer
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-vla -Wno-decl $file
 *
 * check-error-start
bitwise-sizeof-vla-probe-defer.c:5:32: warning: restricted be32 degrades to integer
bitwise-sizeof-vla-probe-defer.c:10:42: warning: restricted be32 degrades to integer
bitwise-sizeof-vla-probe-defer.c:15:48: warning: restricted be32 degrades to integer
 * check-error-end
 */
