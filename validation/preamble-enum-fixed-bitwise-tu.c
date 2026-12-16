/*
 * Applying __attribute__((bitwise)) in TU0 to an opaque fixed-underlying-type
 * preamble enum must take effect within TU0 without leaking into TU1.
 */
enum E_pre : unsigned char { EP0 = 0, EP1 = 1 };
enum E_post : unsigned char { EO0 = 0, EO1 = 1 };

void tu1_use(void)
{
	enum E_pre a = 1;
	enum E_post b = 1;

	(void)a;
	(void)b;
}

/*
 * check-name: preamble-enum-fixed-bitwise-tu
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-enum-fixed-bitwise-tu.inc ./preamble-enum-fixed-bitwise-tu-tu0.inc $file
 *
 * check-error-start
./preamble-enum-fixed-bitwise-tu-tu0.inc:6:24: warning: incorrect type in initializer (different base types)
./preamble-enum-fixed-bitwise-tu-tu0.inc:6:24:    expected restricted E_pre enum E_pre x
./preamble-enum-fixed-bitwise-tu-tu0.inc:6:24:    got int
./preamble-enum-fixed-bitwise-tu-tu0.inc:7:25: warning: incorrect type in initializer (different base types)
./preamble-enum-fixed-bitwise-tu-tu0.inc:7:25:    expected restricted E_post enum E_post y
./preamble-enum-fixed-bitwise-tu-tu0.inc:7:25:    got int
 * check-error-end
 */
