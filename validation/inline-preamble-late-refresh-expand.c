/*
 * Late-evaluated preamble inline functions with TU-dependent typeof
 * signatures must reload base_type in expand_symbol() so their refreshed body
 * and -Wbitwise diagnostics are emitted in every translation unit.
 */
int tu2_late(void)
{
	return callee5(0, 1);
}

/*
 * check-name: inline-preamble-late-refresh-expand
 * check-command: sparse -Wbitwise -Wno-decl -include ./inline-preamble-late-refresh-expand.inc ./inline-preamble-late-refresh-expand-tu1.inc $file
 *
 * check-error-start
./inline-preamble-late-refresh-expand-tu1.inc: note: in included file (through builtin):
./inline-preamble-late-refresh-expand.inc:13:24: warning: restricted be32 degrades to integer
./inline-preamble-late-refresh-expand.inc:13:24: warning: restricted be32 degrades to integer
inline-preamble-late-refresh-expand.c: note: in included file (through builtin):
./inline-preamble-late-refresh-expand.inc:13:24: warning: restricted be32 degrades to integer
./inline-preamble-late-refresh-expand.inc:13:24: warning: restricted be32 degrades to integer
 * check-error-end
 */
