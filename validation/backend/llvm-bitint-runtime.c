/*
 * Verify >64-bit integer constant folding and switch case emission for
 * nested casts, C23 constexpr values, and high-bit unsigned literals.
 */
unsigned _BitInt(128) nested_const(void)
{
	return (unsigned _BitInt(128))((_BitInt(7))-1);
}

unsigned _BitInt(128) constexpr_u128(void)
{
	constexpr unsigned long long v = ~0ULL;

	return v;
}

int switch_u128(unsigned _BitInt(128) x)
{
	switch (x) {
	case 0x8000000000000000ULL:
		return 1;
	case 0xffffffffffffffffULL:
		return 2;
	default:
		return 0;
	}
}

/*
 * check-name: llvm-bitint-runtime
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret i128 -1
 * check-output-contains: ret i128 18446744073709551615
 * check-output-contains: i128 9223372036854775808, label
 * check-output-contains: i128 18446744073709551615, label
 */
