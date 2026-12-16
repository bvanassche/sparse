#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef int __bitwise sbe32;
typedef unsigned short __bitwise be16;
typedef short __bitwise sbe16;
typedef unsigned __int128 __bitwise ubw128;
typedef __int128 __bitwise sbw128;
typedef unsigned _BitInt(128) __bitwise ubi128;
typedef _BitInt(37) __bitwise sbi37;

enum e_signed_mix {
	ESM_P = 0,
	ESM_N = (__force sbe32)(-1),
};
_Static_assert((enum e_signed_mix)-1 < 0, "mixed enum must stay signed");

enum e_foul_fit : long long {
	EFF_A = ~((__force be16)0),
};

enum e_be16_fit : unsigned long long {
	EBF_A = (__force be16)(-1),
};

enum e1 : unsigned long long {
	E1_A = (__force sbe32)(-1),
};

enum e2 : unsigned long long {
	E2_A = ~((__force be16)0),
};

enum e3 : unsigned long long {
	E3_A = (__force sbe16)(-1),
};

enum e4 {
	E4_A = (__force ubw128)((unsigned __int128)1 << 100),
};

enum e5 : unsigned int {
	E5_A = (__force ubw128)((unsigned __int128)1 << 100),
};

enum e6 : unsigned int {
	E6_A = (__force ubi128)((unsigned _BitInt(128))1 << 100),
};

enum e7 : unsigned __int128 {
	E7_A = (__force sbw128)(-1),
};

enum e8 : unsigned long long {
	E8_A = (__force sbi37)(-1),
};

/*
 * check-name: enum-bitwise-range-sign
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
enum-bitwise-range-sign.c:14:18: warning: mixed bitwiseness
enum-bitwise-range-sign.c:19:17: warning: mixed bitwiseness
enum-bitwise-range-sign.c:23:18: warning: mixed bitwiseness
enum-bitwise-range-sign.c:27:9: error: enumerator value outside the range of underlying type
enum-bitwise-range-sign.c:31:9: error: enumerator value outside the range of underlying type
enum-bitwise-range-sign.c:35:9: error: enumerator value outside the range of underlying type
enum-bitwise-range-sign.c:39:9: error: enumerator value for 'E4_A' overflows
enum-bitwise-range-sign.c:43:9: error: enumerator value outside the range of underlying type
enum-bitwise-range-sign.c:47:9: error: enumerator value outside the range of underlying type
enum-bitwise-range-sign.c:51:9: error: enumerator value outside the range of underlying type
enum-bitwise-range-sign.c:55:9: error: enumerator value outside the range of underlying type
 * check-error-end
 */
