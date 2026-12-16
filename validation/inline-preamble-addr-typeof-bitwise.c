struct sf {
	int x;
} __attribute__((address_space(1)));

int (*tu2_p(void))(void)
{
	return &f_addr_bw;
}

int (*tu2_op(void))(void)
{
	return &f_outer_bw;
}

int (*tu2_tdp(void))(void)
{
	return &f_td_bw;
}

/*
 * check-name: inline-preamble-addr-typeof-bitwise
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-addr-typeof-bitwise.inc ./inline-preamble-addr-typeof-bitwise-tu1.inc $file
 *
 * check-error-start
inline-preamble-addr-typeof-bitwise.c: note: in included file (through builtin):
./inline-preamble-addr-typeof-bitwise.inc:16:16: warning: restricted lbw_t degrades to integer
./inline-preamble-addr-typeof-bitwise.inc:16:22: warning: restricted lbw_t degrades to integer
./inline-preamble-addr-typeof-bitwise.inc:42:16: warning: restricted lbw_t degrades to integer
./inline-preamble-addr-typeof-bitwise.inc:42:22: warning: restricted lbw_t degrades to integer
./inline-preamble-addr-typeof-bitwise.inc:28:16: warning: restricted lbw_t degrades to integer
./inline-preamble-addr-typeof-bitwise.inc:28:22: warning: restricted lbw_t degrades to integer
 * check-error-end
 */
