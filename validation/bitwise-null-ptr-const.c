#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;
typedef unsigned short __bitwise be16;
typedef typeof(nullptr) nullptr_t;
typedef union { int *p; double d; } tu_t __attribute__((transparent_union));

static void take_tu(tu_t u)
{
	(void)u;
}

static int *test(int c)
{
	constexpr be32 cz = 0;
	int *p = (be32)0;
	int *q = ((~((__force be16)0)) & 0);
	nullptr_t np = (be32)0;
	int r;

	take_tu((be32)0);
	r = (p == cz);
	(void)q;
	(void)r;
	(void)np;
	return c ? (be32)0 : p;
}

/*
 * check-name: bitwise-null-ptr-const
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-non-pointer-null -Wno-decl $file
 *
 * check-error-start
bitwise-null-ptr-const.c:16:19: warning: incorrect type in initializer (different base types)
bitwise-null-ptr-const.c:16:19:    expected int *p
bitwise-null-ptr-const.c:16:19:    got restricted be32 [usertype]
bitwise-null-ptr-const.c:17:40: warning: incorrect type in initializer (different base types)
bitwise-null-ptr-const.c:17:40:    expected int *q
bitwise-null-ptr-const.c:17:40:    got restricted be16
bitwise-null-ptr-const.c:18:25: warning: incorrect type in initializer (different base types)
bitwise-null-ptr-const.c:18:25:    expected nullptr_t [usertype] np
bitwise-null-ptr-const.c:18:25:    got restricted be32 [usertype]
bitwise-null-ptr-const.c:21:18: warning: incorrect type in argument 1 (invalid types)
bitwise-null-ptr-const.c:21:18:    expected union tu_t [usertype] u
bitwise-null-ptr-const.c:21:18:    got restricted be32 [usertype]
bitwise-null-ptr-const.c:22:16: error: incompatible types for operation (==):
bitwise-null-ptr-const.c:22:16:    int *p
bitwise-null-ptr-const.c:22:16:    restricted be32 constexpr const [usertype] cz
bitwise-null-ptr-const.c:26:18: error: incompatible types in conditional expression (different types):
bitwise-null-ptr-const.c:26:18:    restricted be32
bitwise-null-ptr-const.c:26:18:    int *
 * check-error-end
 */
