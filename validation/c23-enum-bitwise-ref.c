#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef unsigned int __bitwise be32;
typedef unsigned int __bitwise le32;
typedef unsigned short __bitwise be16;
typedef typeof(~((be16)0)) fouled_be16;

enum e_ref_fix1 : unsigned int {
	ERF_A = (__force be32)1,
	ERF_B = ERF_A,
};

enum e_ref_foul : unsigned int {
	EF_A = (__force fouled_be16)1,
};

enum e_mix_ull {
	MU_P = 1ULL,
	MU_A = (__force be32)1,
};

enum e_ref_fix2 : unsigned int {
	ER2_A = ERF_A,
	ER2_B = ERF_B,
	ER2_C = (__force le32)2,
};

enum e_ref_foul2 : unsigned int {
	EF2_A = EF_A,
	EF2_B = (__force be32)2,
};

enum e_mix_ull2 : unsigned int {
	MU2_A = MU_A,
	MU2_B = (__force le32)2,
};

/*
 * check-name: c23-enum-bitwise-ref
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
c23-enum-bitwise-ref.c:10:18: warning: mixed bitwiseness
c23-enum-bitwise-ref.c:15:17: warning: mixed bitwiseness
c23-enum-bitwise-ref.c:20:17: warning: mixed bitwiseness
c23-enum-bitwise-ref.c:24:17: warning: mixed bitwiseness
c23-enum-bitwise-ref.c:26:18: error: incompatible restricted type
c23-enum-bitwise-ref.c:26:18:    expected: restricted be32
c23-enum-bitwise-ref.c:26:18:         got: restricted le32
c23-enum-bitwise-ref.c:31:18: error: incompatible restricted type
c23-enum-bitwise-ref.c:31:18:    expected: fouled restricted be16
c23-enum-bitwise-ref.c:31:18:         got: restricted be32
c23-enum-bitwise-ref.c:36:18: error: incompatible restricted type
c23-enum-bitwise-ref.c:36:18:    expected: restricted be32
c23-enum-bitwise-ref.c:36:18:         got: restricted le32
 * check-error-end
 */
