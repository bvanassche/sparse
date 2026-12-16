#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef unsigned int __bitwise be32;

enum e_ref_inc : unsigned int {
	ERI_A = (__force be32)1,
	ERI_B = ERI_A,
	ERI_C,
	ERI_D,
};

enum e_after {
	EA_0 = 0,
	EA_1 = 1.5,
};

/*
 * check-name: c23-enum-bitwise-ref-inc-error
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
c23-enum-bitwise-ref-inc-error.c:7:18: warning: mixed bitwiseness
c23-enum-bitwise-ref-inc-error.c:9:9: error: can't increment the last enum member
c23-enum-bitwise-ref-inc-error.c:15:16: error: bad constant expression
 * check-error-end
 */
