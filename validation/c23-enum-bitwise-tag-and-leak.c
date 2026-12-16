#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;

enum __bitwise E_a1 : int {
	EA1_0 = 1,
	EA1_B = (__force be32)2,
};

enum __bitwise E_a2 : int;
enum E_a2 : int {
	EA2_0 = 1,
	EA2_B = (__force be32)2,
};

enum __bitwise E_b1 : unsigned int {
	EB1_0 = (__force be32)1,
	EB1_1 = (__force enum E_b1)2,
};

enum __bitwise E_b2 : unsigned int {
	EB2_0 = 1,
	EB2_1 = EB2_0,
	EB2_2 = (__force be32)2,
};

enum __bitwise E11 {
	E11_A = 1,
	E11_B = (__force be32)2,
} x11, *p11;

/*
 * check-name: c23-enum-bitwise-tag-and-leak
 * check-command: sparse -std=gnu23 -Wbitwise -Wbitwise-pointer -Wno-decl $file
 *
 * check-error-start
c23-enum-bitwise-tag-and-leak.c:7:18: error: incompatible restricted type
c23-enum-bitwise-tag-and-leak.c:7:18:    expected: restricted E_a1
c23-enum-bitwise-tag-and-leak.c:7:18:         got: restricted be32
c23-enum-bitwise-tag-and-leak.c:13:18: error: incompatible restricted type
c23-enum-bitwise-tag-and-leak.c:13:18:    expected: restricted E_a2
c23-enum-bitwise-tag-and-leak.c:13:18:         got: restricted be32
c23-enum-bitwise-tag-and-leak.c:17:18: error: incompatible restricted type
c23-enum-bitwise-tag-and-leak.c:17:18:    expected: restricted E_b1
c23-enum-bitwise-tag-and-leak.c:17:18:         got: restricted be32
c23-enum-bitwise-tag-and-leak.c:24:18: error: incompatible restricted type
c23-enum-bitwise-tag-and-leak.c:24:18:    expected: restricted E_b2
c23-enum-bitwise-tag-and-leak.c:24:18:         got: restricted be32
 * check-error-end
 */
