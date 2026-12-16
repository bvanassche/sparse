struct sf {
	int x;
} __attribute__((address_space(1)));

int tu2_f(void)
{
	return check_bw_typeof(4) + check_bw_typeof(4) +
	       check_bw_nested_cl() + check_bw_nested_cl();
}

/*
 * check-name: inline-preamble-static-cl-bitwise
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-static-cl-bitwise.inc ./inline-preamble-static-cl-bitwise-tu1.inc $file
 */
