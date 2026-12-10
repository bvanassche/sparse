/*
 * Verify negative-to-unsigned >64-bit _BitInt(N) casts fold in constant
 * expressions (_Static_assert, case labels, constexpr, array sizes) without
 * disturbing runtime comparison lowering.
 */

_Static_assert((unsigned _BitInt(128))-1 == ~(unsigned _BitInt(128))0,
	       "u128_neg1_eq");
_Static_assert((unsigned _BitInt(128))-1 >
	       (unsigned _BitInt(128))0xffffffffffffffffULL,
	       "u128_neg1_gt_u64max");
_Static_assert((unsigned _BitInt(70))-1 == ~(unsigned _BitInt(70))0,
	       "u70_neg1");
_Static_assert((unsigned _BitInt(70))-1 ==
	       (((unsigned _BitInt(70))1 << 69) +
		(((unsigned _BitInt(70))1 << 69) - 1)),
	       "u70_neg1_bits");
_Static_assert((unsigned _BitInt(128))-1, "u128_neg1_truth");

constexpr unsigned _BitInt(128) c_u128_max = (unsigned _BitInt(128))-1;
_Static_assert(c_u128_max == ~(unsigned _BitInt(128))0, "constexpr_u128_max");

int arr[(unsigned _BitInt(128))-1 == ~(unsigned _BitInt(128))0 ? 1 : -1];

int sw_u128(unsigned _BitInt(128) x)
{
	switch (x) {
	case (unsigned _BitInt(128))-1:
		return 1;
	case (unsigned _BitInt(128))-3 ... (unsigned _BitInt(128))-2:
		return 2;
	default:
		return 0;
	}
}

/*
 * check-name: expand-bitint-const-cast
 * check-command: sparse -Wno-decl -std=c23 $file
 */
