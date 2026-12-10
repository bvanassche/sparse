/*
 * Replaying a preamble inline function across translation units must not call
 * access_symbol() on preamble-defined direct callees (which were never
 * address-taken), otherwise they are spuriously uninlined and linearized
 * standalone (triggering false __builtin_constant_p() warnings), and must
 * re-uninline wrappers calling non-preamble inline callees so TU2 sees its
 * own definition.
 */
inline int ext_h(void)
{
	return 200;
}

static int (*p2_rc)(void) = &wrapper_rc;
static int (*p2_chain)(void) = &wrapper_chain;
static int (*p2_ext)(int) = &wrap_ext;

/*
 * check-name: inline-replay-direct-call-tu
 * check-command: test-linearize -Wno-decl -include inline-replay-direct-call-tu.inc inline-replay-direct-call-tu-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ^wrapper_rc:
 * check-output-contains: ^wrapper_chain:
 * check-output-pattern(2): ^wrap_ext:
 * check-output-contains: add\\.32.*\\$200
 * check-output-excludes: ^require_const:
 * check-output-excludes: ^chain_mid:
 * check-output-excludes: ^chain_leaf:
 * check-output-excludes: ^ext_h:
 *
 * check-error-start
inline-replay-direct-call-tu-tu1.inc: note: in included file (through builtin):
inline-replay-direct-call-tu.inc:27:17: error: marked inline, but without a definition
 * check-error-end
 */
