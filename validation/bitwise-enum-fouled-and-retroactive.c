/*
 * Collapsing a SYM_RESTRICT typedef over a narrow bitwise enum tag must keep
 * the fouled type valid and preserve SYM_RESTRICT identity when the enum tag
 * becomes bitwise retroactively after an earlier sizeof/_Static_assert.
 */
#define __bitwise __attribute__((bitwise))

enum __bitwise E16 : unsigned short {
	E16_A = 1,
	E16_B = 2,
};
typedef enum E16 __bitwise td16_t;

void test_fouled_narrow_enum(td16_t x)
{
	td16_t y = ~x;
	enum E16 z = ~x;

	(void)(y & z);
}

enum E_retro : unsigned short;
typedef enum E_retro __bitwise retro_t;
_Static_assert(sizeof(retro_t) == sizeof(unsigned short), "before");
enum __bitwise E_retro : unsigned short {
	ER_A = 1,
	ER_B = 2,
};

void test_retroactive_tag_bitwise(retro_t a, enum E_retro b)
{
	retro_t c = a | b;
	enum E_retro d = ~a;

	(void)(c & d);
}

/*
 * check-name: bitwise-enum-fouled-and-retroactive
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
