struct sf {
	int x;
} __attribute__((address_space(1)));

int (*tu2_h(void))(void)
{
	return &h_decl;
}

int (*tu2_late(void))(void)
{
	return &h_late;
}

int (*tu2_wrap(void))(void)
{
	return &h_wrap;
}

/*
 * check-name: inline-preamble-addr-typeof-static
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-addr-typeof-static.inc ./inline-preamble-addr-typeof-static-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): ^h_late:
 * check-output-pattern(1): ^h_wrap:
 * check-error-start
command-line: note: in included file (through builtin):
./inline-preamble-addr-typeof-static.inc:19:17: warning: incorrect type in return expression (different base types)
./inline-preamble-addr-typeof-static.inc:19:17:    expected restricted be32
./inline-preamble-addr-typeof-static.inc:19:17:    got int
./inline-preamble-addr-typeof-static-tu1.inc: note: in included file (through builtin):
./inline-preamble-addr-typeof-static.inc:30:17: warning: incorrect type in return expression (different base types)
./inline-preamble-addr-typeof-static.inc:30:17:    expected restricted be32
./inline-preamble-addr-typeof-static.inc:30:17:    got int
inline-preamble-addr-typeof-static.c:7:17: warning: incorrect type in return expression (different base types)
inline-preamble-addr-typeof-static.c:7:17:    expected int ( * )( ... )
inline-preamble-addr-typeof-static.c:7:17:    got restricted be32 ( * )( ... )
inline-preamble-addr-typeof-static.c: note: in included file (through builtin):
./inline-preamble-addr-typeof-static.inc:14:22: warning: incorrect type in return expression (different base types)
./inline-preamble-addr-typeof-static.inc:14:22:    expected int
./inline-preamble-addr-typeof-static.inc:14:22:    got restricted be32
 * check-error-end
 */
