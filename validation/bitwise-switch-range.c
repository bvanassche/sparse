#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned short __bitwise be16;
typedef signed int __bitwise sbe32;

static void test(be16 a16, sbe32 s32)
{
	switch (a16) {
	case (__force be16)1:
	case (__force be16)0 ... (__force be16)0xffff:
		break;
	case (__force be16)2 ... (__force be16)5:
		break;
	}
	switch (s32) {
	case (__force sbe32)1:
		break;
	case (__force sbe32)0 ... (__force sbe32)5:
		break;
	}
}

/*
 * check-name: bitwise-switch-range
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-switch-range.c:12:15: warning: restricted be16 degrades to integer
bitwise-switch-range.c:8:17: warning: restricted be16 degrades to integer
bitwise-switch-range.c:12:35: warning: restricted be16 degrades to integer
bitwise-switch-range.c:8:17: warning: restricted be16 degrades to integer
bitwise-switch-range.c:18:15: warning: restricted sbe32 degrades to integer
bitwise-switch-range.c:15:17: warning: restricted sbe32 degrades to integer
bitwise-switch-range.c:18:36: warning: restricted sbe32 degrades to integer
bitwise-switch-range.c:15:17: warning: restricted sbe32 degrades to integer
 * check-error-end
 */
