struct fwd2 {
	be32 x;
};

void tu2_test(void)
{
	int (*p1)(void) = h_sig;

	(void)p1;
}

/*
 * check-name: inline-preamble-sig-typeof-incomplete
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-sig-typeof-incomplete.inc ./inline-preamble-sig-typeof-incomplete-tu1.inc $file
 *
 * check-error-start
./inline-preamble-sig-typeof-incomplete-tu1.inc: note: in included file (through builtin):
./inline-preamble-sig-typeof-incomplete.inc:6:40: error: using member 'x' in incomplete struct fwd2
./inline-preamble-sig-typeof-incomplete.inc:8:16: warning: incorrect type in return expression (invalid types)
./inline-preamble-sig-typeof-incomplete.inc:8:16:    expected bad type
./inline-preamble-sig-typeof-incomplete.inc:8:16:    got int
inline-preamble-sig-typeof-incomplete.c:7:27: warning: incorrect type in initializer (different base types)
inline-preamble-sig-typeof-incomplete.c:7:27:    expected int ( *p1 )( ... )
inline-preamble-sig-typeof-incomplete.c:7:27:    got restricted be32 ( * )( ... )
 * check-error-end
 */
