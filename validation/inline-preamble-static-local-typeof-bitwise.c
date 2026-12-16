struct sf {
	int x;
} __attribute__((address_space(1)));

int tu2_f(void)
{
	(void)named_static_local_addr();
	return two_step_bw_with_static_raw(2) + two_step_bw_with_static_raw(2);
}

/*
 * check-name: inline-preamble-static-local-typeof-bitwise
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-static-local-typeof-bitwise.inc ./inline-preamble-static-local-typeof-bitwise-tu1.inc $file
 *
 * check-error-start
inline-preamble-static-local-typeof-bitwise.c: note: in included file (through builtin):
./inline-preamble-static-local-typeof-bitwise.inc:29:17: warning: incorrect type in assignment (different base types)
./inline-preamble-static-local-typeof-bitwise.inc:29:17:    expected restricted nbe32 static [addressable] s_named
./inline-preamble-static-local-typeof-bitwise.inc:29:17:    got int
./inline-preamble-static-local-typeof-bitwise.inc:18:17: warning: restricted lbw_t degrades to integer
./inline-preamble-static-local-typeof-bitwise.inc:18:23: warning: restricted lbw_t degrades to integer
./inline-preamble-static-local-typeof-bitwise.inc:18:17: warning: restricted lbw_t degrades to integer
./inline-preamble-static-local-typeof-bitwise.inc:18:23: warning: restricted lbw_t degrades to integer
 * check-error-end
 */
