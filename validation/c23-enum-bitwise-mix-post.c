#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;

enum E1 : int { E1_A = (__force be32)1, E1_B = 2 } __bitwise;
enum __bitwise E2;
enum E2 { E2_A = (__force be32)1, E2_B = 2 };
enum __bitwise E3;
enum E3 { E3_A = (__force be32)1 };

/*
 * check-name: c23-enum-bitwise-mix-post
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
c23-enum-bitwise-mix-post.c:5:25: warning: mixed bitwiseness
c23-enum-bitwise-mix-post.c:7:42: warning: mixed bitwiseness
c23-enum-bitwise-mix-post.c:9:35: error: invalid modifier
 * check-error-end
 */
