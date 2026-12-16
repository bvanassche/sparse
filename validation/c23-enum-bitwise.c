#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef int __bitwise apple_t;
typedef int __bitwise orange_t;
typedef unsigned int __bitwise be32;
typedef unsigned int __bitwise le32;
typedef unsigned short __bitwise be16;
typedef typeof(~((be16)0)) fouled_be16;

enum bw_src {
	BS_0 = (__force be32)0,
	BS_1 = (__force be32)1,
};

enum e_fix_plain : unsigned int {
	EFP_A = 1,
	EFP_B,
};

enum e_fix_mix : unsigned int {
	EFM_A = (__force be32)1,
	EFM_B = 2,
};

enum e_fix_foul : unsigned int {
	EFF_A = (__force fouled_be16)1,
};

enum e_fix_from_enum : unsigned int {
	EFE_A = BS_1,
};

enum e_bw_then_plain {
	EBP_A = (__force be32)0,
	EBP_B = 1,
	EBP_C = -1,
};
_Static_assert(_Generic(EBP_B, int: 1, default: 0), "EBP_B");

enum e_mix_big {
	EMB_A = (__force be32)0,
	EMB_B = (1ULL << 40),
};
_Static_assert(sizeof(EMB_B) >= 8, "EMB_B wide");

enum e_fix_plain_then_two : unsigned int {
	EP2_P = 0,
	EP2_A = (__force apple_t)1,
	EP2_B = (__force orange_t)2,
};

enum e_fix_two : unsigned int {
	EFT_A = (__force be32)1,
	EFT_B = (__force le32)2,
};

enum e_mix_two {
	P = 0,
	A = (__force apple_t)1,
	B = (__force orange_t)2,
};

enum e_bw_then_bad : int {
	EBB_A = (__force be32)0,
	EBB_B = (void *)1,
};

/*
 * check-name: c23-enum-bitwise
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
c23-enum-bitwise.c:22:18: warning: mixed bitwiseness
c23-enum-bitwise.c:27:18: warning: mixed bitwiseness
c23-enum-bitwise.c:31:17: warning: mixed bitwiseness
c23-enum-bitwise.c:36:17: warning: mixed bitwiseness
c23-enum-bitwise.c:43:23: warning: mixed bitwiseness
c23-enum-bitwise.c:49:18: warning: mixed bitwiseness
c23-enum-bitwise.c:50:18: error: incompatible restricted type
c23-enum-bitwise.c:50:18:    expected: restricted apple_t
c23-enum-bitwise.c:50:18:         got: restricted orange_t
c23-enum-bitwise.c:55:18: error: incompatible restricted type
c23-enum-bitwise.c:55:18:    expected: restricted be32
c23-enum-bitwise.c:55:18:         got: restricted le32
c23-enum-bitwise.c:61:14: error: incompatible restricted type
c23-enum-bitwise.c:61:14:    expected: restricted apple_t
c23-enum-bitwise.c:61:14:         got: restricted orange_t
c23-enum-bitwise.c:66:18: error: enumerator value for 'EBB_B' is not an integer constant
 * check-error-end
 */
