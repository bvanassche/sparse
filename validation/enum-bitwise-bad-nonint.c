#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef unsigned int __bitwise be32;

enum e_bw_ptr {
	EBP_A = (__force be32)1,
	EBP_B = (void *)1,
};

enum e_ptr_bw {
	EPB_A = (void *)1,
	EPB_B = (__force be32)1,
};

enum e_plain_bw_ptr {
	EP_P = 0,
	EP_A = (__force be32)1,
	EP_B = (void *)1,
};

/*
 * check-name: enum-bitwise-bad-nonint
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
enum-bitwise-bad-nonint.c:8:9: error: bad enum definition
enum-bitwise-bad-nonint.c:13:9: error: bad enum definition
enum-bitwise-bad-nonint.c:19:9: error: bad enum definition
 * check-error-end
 */
