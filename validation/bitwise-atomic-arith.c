#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;
typedef unsigned short __bitwise be16;

static int f(be32 *p, be32 b, be16 *p16, be16 b16,
	     _Atomic be32 *ap, volatile be32 *vp, typeof(~(be16)0) *fp)
{
	int res = 0;
	be32 r;

	res += (int)__atomic_fetch_add(p, b, 0);
	res += (int)__atomic_sub_fetch(p, 0, 0);
	res += (int)__atomic_add_fetch(p, 1, 0);
	res += (int)__sync_fetch_and_add(p, b);
	res += (int)__sync_sub_and_fetch(p16, ~b16);
	res += (int)__atomic_fetch_add(ap, 1, 0);
	res += (int)__atomic_fetch_add(vp, 1, 0);
	r = __atomic_fetch_add(p, 1, 0);
	(void)r;
	res += (int)__atomic_fetch_add(fp, 1, 0);

	/* Bitwise atomic ops remain valid on __bitwise types. */
	(void)__atomic_fetch_and(p, b, 0);
	(void)__atomic_fetch_or(p, b, 0);
	(void)__atomic_fetch_xor(p, b, 0);
	(void)__sync_fetch_and_or(p, b);
	return res;
}

/*
 * check-name: bitwise-atomic-arith
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-atomic-arith.c:11:40: warning: restricted be32 degrades to integer
bitwise-atomic-arith.c:11:43: warning: incorrect type in argument 2 (different base types)
bitwise-atomic-arith.c:11:43:    expected unsigned int
bitwise-atomic-arith.c:11:43:    got restricted be32 [usertype] b
bitwise-atomic-arith.c:12:40: warning: restricted be32 degrades to integer
bitwise-atomic-arith.c:13:40: warning: restricted be32 degrades to integer
bitwise-atomic-arith.c:14:42: warning: restricted be32 degrades to integer
bitwise-atomic-arith.c:14:45: warning: incorrect type in argument 2 (different base types)
bitwise-atomic-arith.c:14:45:    expected unsigned int
bitwise-atomic-arith.c:14:45:    got restricted be32 [usertype] b
bitwise-atomic-arith.c:15:42: warning: restricted be16 degrades to integer
bitwise-atomic-arith.c:15:47: warning: incorrect type in argument 2 (different base types)
bitwise-atomic-arith.c:15:47:    expected unsigned short
bitwise-atomic-arith.c:15:47:    got fouled restricted be16
bitwise-atomic-arith.c:16:40: warning: restricted be32 degrades to integer
bitwise-atomic-arith.c:17:40: warning: restricted be32 degrades to integer
bitwise-atomic-arith.c:18:32: warning: restricted be32 degrades to integer
bitwise-atomic-arith.c:18:11: warning: incorrect type in assignment (different base types)
bitwise-atomic-arith.c:18:11:    expected restricted be32 [usertype] r
bitwise-atomic-arith.c:18:11:    got unsigned int
bitwise-atomic-arith.c:20:40: warning: fouled restricted be16 degrades to integer
 * check-error-end
 */
