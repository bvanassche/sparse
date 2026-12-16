int test_constexpr(void)
{
	return read_constexpr();
}

/*
 * check-name: inline-preamble-constexpr-bitwise
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl -include ./linear/inline-preamble-constexpr-bitwise.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32.*\\$4$
 */
