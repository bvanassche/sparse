struct __attribute__((packed)) sf { int x; };

int tu2_packed(void)
{
	return (f_typeof_scalar() == 8) +
	       (f_td_scalar() == 8) * 0x10 +
	       (f_cl_ptr() == 8) * 0x100 +
	       (f_td_cl_ptr() == 8) * 0x1000 +
	       (f_const_typeof_scalar() == 8) * 0x10000 +
	       (f_chain_auto() == 8) * 0x100000 +
	       (f_constexpr_auto() == 8) * 0x1000000 +
	       (f_stmt_expr_ptr() == 8) * 0x10000000;
}

/*
 * check-name: inline-preamble-typeof-auto-probe
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl -include ./linear/inline-preamble-typeof-auto-probe.inc ./linear/inline-preamble-typeof-auto-probe-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\.32 *\$0x11111111$
 */
