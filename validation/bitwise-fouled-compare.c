#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned short __bitwise be16;

static int test(be16 a, be16 b)
{
	int r = (~a == b) + (~a != b) + (~a == 0) + (~a != 0) + (~a == -1);
	r += (a == ~((__force be16)0));
	switch (~a) { case 0: case (__force be16)1: break; }
	switch (a) { case ~((__force be16)1): case ~((__force be16)0): break; }
	_Static_assert((~((be16)0)) == -1, "ok");
	return r;
}

/*
 * check-name: bitwise-fouled-compare
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-fouled-compare.c:7:18: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:7:24: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:7:30: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:7:36: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:7:42: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:7:54: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:7:66: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:8:15: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:8:20: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:9:17: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:9:37: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:9:17: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:10:27: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:10:17: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:10:52: warning: restricted be16 degrades to integer
bitwise-fouled-compare.c:10:17: warning: restricted be16 degrades to integer
 * check-error-end
 */
