struct fwd_attr __attribute__((designated_init));

be32 (*tu2_p(void))(void)
{
	return &h_ret;
}

/*
 * check-name: inline-preamble-ret-typeof-reuninline
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-ret-typeof-reuninline.inc ./inline-preamble-ret-typeof-reuninline-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): h_ret:
 * check-error-start
inline-preamble-ret-typeof-reuninline.c: note: in included file (through builtin):
./inline-preamble-ret-typeof-reuninline.inc:12:17: warning: incorrect type in return expression (different base types)
./inline-preamble-ret-typeof-reuninline.inc:12:17:    expected restricted be32
./inline-preamble-ret-typeof-reuninline.inc:12:17:    got int
 * check-error-end
 */
