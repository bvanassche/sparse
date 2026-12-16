#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;

enum E1 : int { E1_A = (__force be32)1, E1_B = 2 } __bitwise x1;
enum E2 { E2_A = (__force be32)1, E2_B = 2 } __bitwise x2;
enum E3 { E3_A = (__force be32)1, E3_B = 2 };
enum __bitwise E3 x3;

void f(void)
{
	x1 = 1;
	x2 = 1;
	x3 = 1;
}

struct __bitwise S1 { int a; } __bitwise;

enum __bitwise E_anon { EA_A = (__force typeof(int) __bitwise)1 };
typedef int __bitwise E_same;
enum __bitwise E_same { ES_A = (__force E_same)1 };
typedef int __bitwise E_same2;
enum E_same2 { ES2_A = (__force E_same2)1 } __bitwise x4;

/*
 * check-name: bitwise-enum-mix-post-and-name
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-enum-mix-post-and-name.c:5:25: warning: mixed bitwiseness
bitwise-enum-mix-post-and-name.c:6:42: warning: mixed bitwiseness
bitwise-enum-mix-post-and-name.c:7:42: warning: mixed bitwiseness
bitwise-enum-mix-post-and-name.c:17:32: warning: duplicate [bitwise]
bitwise-enum-mix-post-and-name.c:17:41: error: invalid modifier
bitwise-enum-mix-post-and-name.c:19:66: error: invalid modifier
bitwise-enum-mix-post-and-name.c:21:51: error: invalid modifier
bitwise-enum-mix-post-and-name.c:23:55: error: invalid modifier
 * check-error-end
 */
