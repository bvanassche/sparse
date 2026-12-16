#define __bitwise __attribute__((bitwise))

enum __bitwise E_self : short {
	ES_A = 1,
	ES_B = ~ES_A,
	ES_C = ES_A + 1,
	ES_D = ES_A < 2,
	ES_E = (~ES_A) == ES_A,
	ES_INC,
	ES_INC_BAD = ES_INC + 1,
};

/*
 * check-name: enum-bitwise-fixed-body-ops
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
enum-bitwise-fixed-body-ops.c:6:16: warning: restricted E_self degrades to integer
enum-bitwise-fixed-body-ops.c:7:16: warning: restricted E_self degrades to integer
enum-bitwise-fixed-body-ops.c:8:17: warning: restricted E_self degrades to integer
enum-bitwise-fixed-body-ops.c:8:27: warning: restricted E_self degrades to integer
enum-bitwise-fixed-body-ops.c:10:22: warning: restricted E_self degrades to integer
 * check-error-end
 */
