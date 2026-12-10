/*
 * Late-replayed preamble static inline functions (leaf via caller and
 * recursive rec) must still diagnose a missing TU-defined inline callee in
 * TU2 without poisoning TU3 where the callee is defined.
 */
static inline int tu_hook(int x)
{
	return x + 1000;
}

int f3(int x)
{
	return caller(x) + rec(x);
}

/*
 * check-name: inline-late-replay-tu-missing
 * check-command: sparse -Wno-decl -include ./inline-late-replay-tu-missing.inc ./inline-late-replay-tu-missing-tu1.inc ./inline-late-replay-tu-missing-tu2.inc $file
 *
 * check-error-start
./inline-late-replay-tu-missing-tu2.inc: note: in included file (through builtin):
./inline-late-replay-tu-missing.inc:17:48: error: marked inline, but without a definition
./inline-late-replay-tu-missing.inc:5:23: error: marked inline, but without a definition
./inline-late-replay-tu-missing.inc:17:48: error: marked inline, but without a definition
 * check-error-end
 */
