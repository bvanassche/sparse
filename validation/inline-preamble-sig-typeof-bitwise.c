struct fwd_sig {
	be32 x;
};
struct fwd_stat {
	be32 x;
};
struct fwd_attr __attribute__((designated_init));
struct fwd_wrap {
	be32 x;
};

void tu2_test(int plain)
{
	void (*psig_bad)(int) = h_sig;
	int (*pret_bad)(void) = h_ret;
	int (*pstat)(void) = h_stat;
	int (*pattr)(void) = h_has_attr;
	int (*pasig_bad)(void) = h_attr_sig;
	void (*pwrap)(int) = h_wrapper;

	h_sig(plain);
	(void)h_has_attr();
	_Static_assert(__builtin_has_attribute(struct fwd_attr, designated_init) == 1, "attr");
	(void)psig_bad;
	(void)pret_bad;
	(void)pstat;
	(void)pattr;
	(void)pasig_bad;
	(void)pwrap;
}

/*
 * check-name: inline-preamble-sig-typeof-bitwise
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-sig-typeof-bitwise.inc ./inline-preamble-sig-typeof-bitwise-tu1.inc $file
 *
 * check-error-start
inline-preamble-sig-typeof-bitwise.c:14:33: warning: incorrect type in initializer (incompatible argument 1 (different base types))
inline-preamble-sig-typeof-bitwise.c:14:33:    expected void ( *psig_bad )( ... )
inline-preamble-sig-typeof-bitwise.c:14:33:    got void ( * )( ... )
inline-preamble-sig-typeof-bitwise.c:15:33: warning: incorrect type in initializer (different base types)
inline-preamble-sig-typeof-bitwise.c:15:33:    expected int ( *pret_bad )( ... )
inline-preamble-sig-typeof-bitwise.c:15:33:    got restricted be32 ( * )( ... )
inline-preamble-sig-typeof-bitwise.c:18:34: warning: incorrect type in initializer (different base types)
inline-preamble-sig-typeof-bitwise.c:18:34:    expected int ( *pasig_bad )( ... )
inline-preamble-sig-typeof-bitwise.c:18:34:    got restricted be32 ( * )( ... )
inline-preamble-sig-typeof-bitwise.c:21:15: warning: incorrect type in argument 1 (different base types)
inline-preamble-sig-typeof-bitwise.c:21:15:    expected restricted be32 p
inline-preamble-sig-typeof-bitwise.c:21:15:    got int plain
inline-preamble-sig-typeof-bitwise.c: note: in included file (through builtin):
./inline-preamble-sig-typeof-bitwise.inc:23:12: warning: incorrect type in assignment (different base types)
./inline-preamble-sig-typeof-bitwise.inc:23:12:    expected restricted be32 static sx
./inline-preamble-sig-typeof-bitwise.inc:23:12:    got int
 * check-error-end
 */
