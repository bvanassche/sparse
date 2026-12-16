/*
 * A fouled preamble enumerator referencing a TU-dependent typeof __bitwise
 * type must not eagerly examine or foul the unexamined preamble SYM_RESTRICT
 * during preamble parsing or mid-copy_type(), and must unfoul cleanly in TUs
 * where the type resolves to 64-bit unsigned long long or unsigned _BitInt(8).
 */
enum __attribute__((aligned(32))) G : unsigned char;

int sz3 = sizeof(A);
_Static_assert(sizeof(bw_t) == 1, "TU3 unsigned _BitInt(8)");

bw_t f3(bw_t x)
{
	return x | A;
}

int c3(bw_t x)
{
	return x == A;
}

/*
 * check-name: preamble-enum-fouled-typeof-tu
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-enum-fouled-typeof-tu.inc preamble-enum-fouled-typeof-tu1.inc preamble-enum-fouled-typeof-tu2.inc $file
 */
