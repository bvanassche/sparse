/*
 * Collapsing a SYM_RESTRICT typedef over a retroactively bitwise fixed-type
 * enum must unify its SYM_FOULED twin with befoul(tag_r) so fouled expressions
 * keep a single SYM_FOULED identity even if the original typedef is not
 * separately re-examined.
 */
enum E1 : unsigned short;
typedef enum E1 __attribute__((bitwise)) my_bw1;
extern my_bw1 v1;
typedef typeof(~v1) retro_f1;
enum __attribute__((bitwise)) E1;

void test_both(my_bw1 m, retro_f1 a, enum E1 y)
{
	retro_f1 b = ~y;

	(void)m;
	(void)(a & b);
	(void)(a & ~y);
}

enum E2 : unsigned short;
typedef enum E2 __attribute__((bitwise)) my_bw2;
extern my_bw2 v2;
typedef typeof(~v2) retro_f2;
enum __attribute__((bitwise)) E2;

void test_fouled_only(retro_f2 a, enum E2 y)
{
	retro_f2 b = ~y;

	(void)(a & b);
	(void)(a & ~y);
}

/*
 * check-name: bitwise-enum-retro-fouled-id
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
