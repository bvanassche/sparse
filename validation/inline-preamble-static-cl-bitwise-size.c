struct sf {
	int x;
} __attribute__((address_space(1)));

int tu2_bw_sz(void)
{
	return get_bw_sz();
}

/*
 * check-name: preamble static compound literal remaps local bitwise type per TU
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-static-cl-bitwise-size.inc ./inline-preamble-static-cl-bitwise-size-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\.32 *\$2
 * check-output-contains: ret\.32 *\$4
 */
