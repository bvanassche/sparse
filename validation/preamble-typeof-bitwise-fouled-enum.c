/*
 * Preamble typeof()-based bitwise/fouled typedefs and enums must:
 * - Reuse the canonical fouled twin via create_fouled() even when the
 *   unexamined SYM_RESTRICT has bit_size == 0 (C1, C2, typeof(~g)).
 * - Clone SYM_FOULED and SYM_ENUM cleanly in copy_type() and avoid mutating
 *   the original preamble bw2_t alignment in place across TUs.
 */
_Static_assert(_Generic(C1, typeof(~g): 1, default: 0),
	       "C1 must match typeof(~g)");

int test_c1_c2(void)
{
	return (C1 | C2) != 0;
}

_Static_assert(_Alignof(bw2_t) == _Alignof(unsigned short),
	       "preamble bw2_t alignment must not be mutated by TU1");

bw2_t f2_tu2(bw2_t x)
{
	return (x & C_M) | mask_c(x) | use_a(x) | (x | A_M);
}

/*
 * check-name: preamble-typeof-bitwise-fouled-enum
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-typeof-bitwise-fouled-enum.inc ./preamble-typeof-bitwise-fouled-enum-tu1.inc $file
 */
