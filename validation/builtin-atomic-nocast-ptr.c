#define __noderef __attribute__((noderef))
#define __nocast __attribute__((nocast))

int load_const_ptr(int * const __nocast *p)
{
	int *v = __atomic_load_n(p, 0);
	return *v;
}

void store_nocast_ptr(const int * __nocast *p, const int *v)
{
	__atomic_store_n(p, v, 0);
}

void exchange_noderef_ptr(int __noderef * __nocast *d, int __noderef *v)
{
	(void)__atomic_exchange_n(d, v, 0);
}

void bad_nocast_ptr(int * __nocast *p, long *v)
{
	__atomic_store_n(p, v, 0);
}

void store_const_typeof(const int * __nocast *p)
{
	__typeof__(__atomic_load_n(p, 0)) x = (void *)0;
	x = (void *)0;
}

void bad_noderef_msg(int __noderef * __nocast *d, long *v)
{
	__atomic_store_n(d, v, 0);
}

void bad_const_msg(const int * __nocast *p, long *v)
{
	__atomic_store_n(p, v, 0);
}

/*
 * check-name: builtin-atomic-nocast-ptr
 * check-command: sparse -Wbitwise -Wcast-from-as -Waddress-space -Wno-decl $file
 *
 * check-error-start
builtin-atomic-nocast-ptr.c:22:29: warning: incorrect type in argument 2 (different type sizes)
builtin-atomic-nocast-ptr.c:22:29:    expected int *[nocast]
builtin-atomic-nocast-ptr.c:22:29:    got long *v
builtin-atomic-nocast-ptr.c:22:29: warning: implicit cast to nocast type
builtin-atomic-nocast-ptr.c:33:29: warning: incorrect type in argument 2 (different type sizes)
builtin-atomic-nocast-ptr.c:33:29:    expected int [noderef] *[nocast]
builtin-atomic-nocast-ptr.c:33:29:    got long *v
builtin-atomic-nocast-ptr.c:33:29: warning: implicit cast to nocast type
builtin-atomic-nocast-ptr.c:38:29: warning: incorrect type in argument 2 (different type sizes)
builtin-atomic-nocast-ptr.c:38:29:    expected int const *[nocast]
builtin-atomic-nocast-ptr.c:38:29:    got long *v
builtin-atomic-nocast-ptr.c:38:29: warning: implicit cast to nocast type
 * check-error-end
 */
