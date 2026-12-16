/*
 * refresh_preamble_fn_sig() must probe block-scope externs of TU0 definitions
 * under suspended TU0 state for functions, typeof(fn) decls, and plain
 * non-TU-dependent TU0 definitions without overwriting a mismatching extern's
 * signature with its definition's signature.
 */
enum __attribute__((aligned(8), bitwise)) E : unsigned short;

int test_tu1(void)
{
	return call_mismatch(0) + call_typeof() +
	       (int)call_plain_obj() + call_plain_fn();
}

/*
 * check-name: preamble-block-extern-tu0-fn-and-plain
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-block-extern-tu0-fn-and-plain.inc preamble-block-extern-tu0-fn-and-plain-tu0.inc $file
 *
 * check-error-start
preamble-block-extern-tu0-fn-and-plain.c: note: in included file (through builtin):
preamble-block-extern-tu0-fn-and-plain.inc:11:17: error: symbol 'f_mismatch' redeclared with different type (different base types):
preamble-block-extern-tu0-fn-and-plain.inc:11:17:    double extern f_mismatch( ... )
preamble-block-extern-tu0-fn-and-plain.inc:3:7: note: previously declared as:
preamble-block-extern-tu0-fn-and-plain.inc:3:7:    short extern [addressable] [signed] [toplevel] f_mismatch( ... )
 * check-error-end
 */
