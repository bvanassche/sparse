#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef unsigned int __bitwise be32;

enum e_fix_inc : unsigned int {
	EFI_A = (__force be32)1,
	EFI_B,
	EFI_C,
};

enum e_after {
	EA_0 = 0,
	EA_1 = 1.5,
};

/*
 * check-name: c23-enum-bitwise-inc-error
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
c23-enum-bitwise-inc-error.c:7:18: warning: mixed bitwiseness
c23-enum-bitwise-inc-error.c:8:9: error: can't increment the last enum member
c23-enum-bitwise-inc-error.c:14:16: error: bad constant expression
 * check-error-end
 */
