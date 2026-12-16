/*
 * Error-free companion to c23-enum-bitwise-tag-and-leak.c: verify that valid
 * bitwise enum declarations and pointer/value assignments emit no -Wbitwise
 * or -Wbitwise-pointer warnings, while leaking to plain int / int * does warn.
 */
#define __bitwise __attribute__((bitwise))

enum __bitwise E_a1 : int {
	EA1_0 = 1,
};

enum __bitwise E_a2 : int;
enum E_a2 : int {
	EA2_0 = 1,
};

enum __bitwise E11 {
	E11_A = 1,
} x11, *p11;

void use_e11(void)
{
	enum E11 y11 = E11_A, *q11 = &y11;
	enum E_a1 v1 = EA1_0;
	enum E_a2 v2 = EA2_0;

	x11 = y11;
	x11 = E11_A;
	p11 = q11;
	(void)v1;
	(void)v2;

	/* Positive controls: leaking restricted enum or pointer must warn. */
	int leak = x11;
	int *pleak = p11;
	(void)leak;
	(void)pleak;
}

/*
 * check-name: c23-enum-bitwise-no-leak
 * check-command: sparse -std=gnu23 -Wbitwise -Wbitwise-pointer -Wno-decl $file
 *
 * check-error-start
c23-enum-bitwise-no-leak.c:34:20: warning: incorrect type in initializer (different base types)
c23-enum-bitwise-no-leak.c:34:20:    expected int leak
c23-enum-bitwise-no-leak.c:34:20:    got restricted E11 enum E11 [addressable] [assigned] [toplevel] x11
c23-enum-bitwise-no-leak.c:35:22: warning: incorrect type in initializer (different base types)
c23-enum-bitwise-no-leak.c:35:22:    expected int *pleak
c23-enum-bitwise-no-leak.c:35:22:    got restricted E11 enum E11 *[addressable] [assigned] [toplevel] p11
 * check-error-end
 */
