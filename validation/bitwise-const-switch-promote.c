#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;
typedef unsigned short __bitwise be16;
typedef signed short __bitwise sbe16;
enum e_u8 : unsigned char { EU8 = 255 };
struct bf {
	unsigned int u8 : 8;
};

static void f(int x)
{
	switch ((unsigned char)255) {
	case -1:
		break;
	default:
		(void)(be32)x;
	}
	switch ((__force be16)0xffff) {
	case ~0:
		break;
	default:
		(void)(be32)x;
	}
	switch ((unsigned short)0xffff) {
	case 0xffff:
		(void)(be32)x;
		break;
	default:
		(void)(be32)x;
	}
	switch ((sbe16)-1) {
	case (__force sbe16)-1:
		(void)(be32)x;
		break;
	default:
		(void)(be32)x;
	}
	switch ((enum e_u8)255) {
	case -1:
		break;
	default:
		(void)(be32)x;
	}
	switch (((struct bf){ .u8 = 255 }).u8) {
	case -1:
		break;
	default:
		(void)(be32)x;
	}
}

/*
 * check-name: bitwise-const-switch-promote
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-const-switch-promote.c:17:24: warning: cast to restricted be32
bitwise-const-switch-promote.c:23:24: warning: cast to restricted be32
bitwise-const-switch-promote.c:27:24: warning: cast to restricted be32
bitwise-const-switch-promote.c:34:24: warning: cast to restricted be32
bitwise-const-switch-promote.c:43:24: warning: cast to restricted be32
bitwise-const-switch-promote.c:49:24: warning: cast to restricted be32
 * check-error-end
 */
