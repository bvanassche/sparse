#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;
typedef signed int __bitwise sbe32;
typedef _Bool __bitwise bw_bool;

static int ce1 = (nullptr == nullptr);

static void test(int c, be32 u32, sbe32 s32, bw_bool bb)
{
	be32 a = (nullptr != nullptr);
	be32 b = ((void *)0 != (void *)0);
	be32 p = (0 != 0);

	u32 |= (nullptr != nullptr);
	(void)(u32 < (nullptr != nullptr));
	(void)(s32 == ((void *)0 != (void *)0));
	(void)(c ? u32 : (nullptr != nullptr));
	(void)(bb == (nullptr == nullptr));
	(void)(bb == (0 == 0));
	(void)a; (void)b; (void)p;
	(void)ce1;
}

/*
 * check-name: bitwise-null-cmp-const
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-null-cmp-const.c:10:27: warning: incorrect type in initializer (different base types)
bitwise-null-cmp-const.c:10:27:    expected restricted be32 [usertype] a
bitwise-null-cmp-const.c:10:27:    got int
bitwise-null-cmp-const.c:11:29: warning: incorrect type in initializer (different base types)
bitwise-null-cmp-const.c:11:29:    expected restricted be32 [usertype] b
bitwise-null-cmp-const.c:11:29:    got int
bitwise-null-cmp-const.c:12:21: warning: incorrect type in initializer (different base types)
bitwise-null-cmp-const.c:12:21:    expected restricted be32 [usertype] p
bitwise-null-cmp-const.c:12:21:    got int
bitwise-null-cmp-const.c:14:13: warning: invalid assignment: |=
bitwise-null-cmp-const.c:14:13:    left side has type restricted be32
bitwise-null-cmp-const.c:14:13:    right side has type int
bitwise-null-cmp-const.c:15:16: warning: restricted be32 degrades to integer
bitwise-null-cmp-const.c:16:16: warning: restricted sbe32 degrades to integer
bitwise-null-cmp-const.c:17:20: warning: restricted be32 degrades to integer
bitwise-null-cmp-const.c:18:16: warning: restricted bw_bool degrades to integer
bitwise-null-cmp-const.c:19:16: warning: restricted bw_bool degrades to integer
 * check-error-end
 */
