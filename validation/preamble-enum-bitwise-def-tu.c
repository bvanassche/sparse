/*
 * Defining a preamble forward-declared enum with __attribute__((bitwise)) in
 * TU1 must be reverted between translation units so TU2 sees the plain
 * non-bitwise forward enum.
 */
enum E : unsigned short {
	E_B = 2,
};

int use_e(enum E x)
{
	return x + 1;
}

/*
 * check-name: preamble-enum-bitwise-def-tu
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-enum-bitwise-def-tu.inc preamble-enum-bitwise-def-tu-tu1.inc $file
 */
