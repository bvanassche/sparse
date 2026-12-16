/*
 * Verify parse_enum_declaration() unwraps SYM_FOULED when comparing restricted
 * enumerator types, so narrow bitwise enumerators and their ~ complements in
 * the same enum are compatible in either order and in C23 fixed-type enums,
 * while distinct restricted types (even fouled) are still rejected.
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned short __bitwise be16;
typedef unsigned short __bitwise le16;
typedef signed short __bitwise sbe16;

enum eu {
	EU_A = (__force be16)1,
	EU_B = ~EU_A,
};
_Static_assert(sizeof(enum eu) == sizeof(int), "eu size");
_Static_assert((__force int)EU_B == -2, "eu neg");

enum es_fwd {
	ESF_A = (__force sbe16)1,
	ESF_B = ~ESF_A,
};
_Static_assert(sizeof(enum es_fwd) == sizeof(int), "es_fwd size");
_Static_assert((__force int)ESF_B == -2, "es_fwd neg");

enum es_rev {
	ESR_A = ~((__force sbe16)1),
	ESR_B = (__force sbe16)1,
};
_Static_assert(sizeof(enum es_rev) == sizeof(int), "es_rev size");
_Static_assert((__force int)ESR_A == -2, "es_rev neg");

enum e_fix : short {
	EFX_A = (__force be16)1,
	EFX_B = ~EFX_A,
};

enum e_diff_foul {
	EDF_A = (__force be16)1,
	EDF_B = ~((__force le16)1),
};

be16 mask_ok(be16 x)
{
	return x & EU_B;
}

/*
 * check-name: enum-bitwise-mix-fouled
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
enum-bitwise-mix-fouled.c:35:18: warning: mixed bitwiseness
enum-bitwise-mix-fouled.c:41:17: error: incompatible restricted type
enum-bitwise-mix-fouled.c:41:17:    expected: restricted be16
enum-bitwise-mix-fouled.c:41:17:         got: fouled restricted le16
 * check-error-end
 */
