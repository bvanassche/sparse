/*
 * Retroactively attaching __attribute__((bitwise)) to an enum tag after
 * enumerator references have already been parsed must not cause false-positive
 * -Wbitwise warnings when assigning those enumerators to variables of that
 * enum type.
 */
enum E1 { E1_A = 1 };
enum E1 g1 = E1_A;
void f1(void)
{
	enum E1 a = E1_A;
	(void)a;
}
typedef enum __attribute__((bitwise)) E1 bw_E1;

enum E2 { E2_A = 1 };
enum E2 g2 = E2_A;
void f2(void)
{
	enum E2 a = E2_A;
	(void)a;
}
enum __attribute__((bitwise)) E2;

enum E1 bad_plain = 1;
enum E2 bad_plain2 = 1;

/*
 * check-name: bitwise-enum-retroactive-tag
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-enum-retroactive-tag.c:25:21: warning: incorrect type in initializer (different base types)
bitwise-enum-retroactive-tag.c:25:21:    expected restricted E1 enum E1 [addressable] [toplevel] bad_plain
bitwise-enum-retroactive-tag.c:25:21:    got int
bitwise-enum-retroactive-tag.c:26:22: warning: incorrect type in initializer (different base types)
bitwise-enum-retroactive-tag.c:26:22:    expected restricted E2 enum E2 [addressable] [toplevel] bad_plain2
bitwise-enum-retroactive-tag.c:26:22:    got int
 * check-error-end
 */
