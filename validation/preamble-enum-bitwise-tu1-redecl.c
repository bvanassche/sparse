/*
 * Redeclaring an already-bitwise preamble enum in TU1 must not overwrite its
 * preamble-wide enum_bitwise_tu_gen == 0 with TU1's generation and drop
 * -Wbitwise diagnostics in TU2.
 */
enum E_f1 {
	EF1_0 = 0,
	EF1_1 = 1,
};

void tu2_check(void)
{
	enum E_f1 x = 1;
	int y = EF1_1;

	(void)x;
	(void)y;
}

/*
 * check-name: preamble-enum-bitwise-tu1-redecl
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-enum-bitwise-tu1-redecl.inc ./preamble-enum-bitwise-tu1-redecl-tu1.inc $file
 *
 * check-error-start
preamble-enum-bitwise-tu1-redecl.c:13:23: warning: incorrect type in initializer (different base types)
preamble-enum-bitwise-tu1-redecl.c:13:23:    expected restricted E_f1 enum E_f1 x
preamble-enum-bitwise-tu1-redecl.c:13:23:    got int
preamble-enum-bitwise-tu1-redecl.c:14:17: warning: incorrect type in initializer (different base types)
preamble-enum-bitwise-tu1-redecl.c:14:17:    expected int y
preamble-enum-bitwise-tu1-redecl.c:14:17:    got restricted E_f1
 * check-error-end
 */
