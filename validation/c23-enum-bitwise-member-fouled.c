/*
 * C23 bitwise enum member handling:
 * - enum_member_base_type() must recognize the enum's own tag_r / tag_f so
 *   negated/fouled values and implicit increments after bitwise enumerators
 *   work cleanly, while unsigned range checks still catch negative values.
 * - Retroactive enum __bitwise must re-examine and collapse EXPR_VALUE
 *   enumerators carrying SYM_RESTRICT or SYM_FOULED typedefs over the enum
 *   even before touching the typedef directly.
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

enum __bitwise E1 : short {
	E1_A = 1,
	E1_B = ~(enum E1)0,
};

enum __bitwise E5 : short {
	E5_A = ((__force enum E5)1) | ((__force enum E5)2),
	E5_B,
};

enum __bitwise E6 : int {
	E6_A = ~(enum E6)0,
	E6_B,
};

enum E2 : unsigned short;
typedef enum E2 __bitwise my_bw2;
enum Holder2 {
	H2_VAL = (__force my_bw2)1,
};
enum __bitwise E2 : unsigned short {
	E2_A = 1,
};

void test_or_only(enum E2 x)
{
	(void)(x | H2_VAL);
}

enum E3 : unsigned short;
typedef enum E3 __bitwise my_bw3;
enum Holder3 {
	H3_FOULED = ~((__force my_bw3)1),
};
enum __bitwise E3 : unsigned short {
	E3_A = 1,
};

void test_fouled_only(enum E3 x)
{
	(void)((~x) & H3_FOULED);
	(void)(x & H3_FOULED);
}

/*
 * check-name: c23-enum-bitwise-member-fouled
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
