int tu2_ok(void)
{
	enum E a = E0 + E1;

	return a;
}

/*
 * check-name: preamble-enum-bitwise-tu
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-enum-bitwise-tu.inc ./preamble-enum-bitwise-tu-tu1.inc $file
 *
 * check-error-start
./preamble-enum-bitwise-tu-tu1.inc:4:41: warning: incorrect type in initializer (different base types)
./preamble-enum-bitwise-tu-tu1.inc:4:41:    expected restricted E [addressable] [toplevel] tu1_v
./preamble-enum-bitwise-tu-tu1.inc:4:41:    got int
./preamble-enum-bitwise-tu-tu1.inc:5:20: warning: incorrect type in initializer (different base types)
./preamble-enum-bitwise-tu-tu1.inc:5:20:    expected restricted E [addressable] [toplevel] [usertype] tu1_bad
./preamble-enum-bitwise-tu-tu1.inc:5:20:    got int
 * check-error-end
 */
