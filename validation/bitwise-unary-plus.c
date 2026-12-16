#define __bitwise __attribute__((bitwise))
typedef unsigned char __bitwise be8;
typedef unsigned short __bitwise be16;
typedef signed short __bitwise sbe16;
typedef _Bool __bitwise bw_bool;
typedef unsigned int __bitwise be32;
typedef unsigned _BitInt(16) __bitwise bbi16;

static int test(be8 a8, be16 a16, sbe16 s16, bw_bool bb, be32 a32, bbi16 bi16)
{
	int x = +a8 + (+a16 == 0x1234) + (+s16 < 0) + +bb + +bi16;
	int y = +a32 + +(~a16);
	return x + y;
}

/*
 * check-name: bitwise-unary-plus
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-unary-plus.c:11:17: warning: restricted be8 degrades to integer
bitwise-unary-plus.c:11:24: warning: restricted be16 degrades to integer
bitwise-unary-plus.c:11:43: warning: restricted sbe16 degrades to integer
bitwise-unary-plus.c:11:55: warning: restricted bw_bool degrades to integer
bitwise-unary-plus.c:11:61: warning: restricted bbi16 degrades to integer
bitwise-unary-plus.c:12:17: warning: restricted be32 degrades to integer
bitwise-unary-plus.c:12:24: warning: restricted be16 degrades to integer
 * check-error-end
 */
