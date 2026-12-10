/*
 * Preamble static inline functions that only become needed during expansion
 * (address taken in an inlined caller or recursive call) must be re-uninlined,
 * evaluated, expanded, and checked in each subsequent translation unit without
 * leaking diagnostics from TU2 into TU3.
 */
static inline void tu_hook(void)
{
	__context__(1);
}

void f3(int n)
{
	caller_ctx();
	rec_ctx(n);
}

/*
 * check-name: inline-late-replay-tu
 * check-command: sparse -Wno-decl -Wcontext -include ./inline-late-replay-tu.inc ./inline-late-replay-tu-tu1.inc ./inline-late-replay-tu-tu2.inc $file
 *
 * check-error-start
./inline-late-replay-tu-tu2.inc:6:6: warning: context imbalance in 'f2' - different lock contexts for basic block
./inline-late-replay-tu-tu2.inc: note: in included file (through builtin):
./inline-late-replay-tu.inc:3:20: warning: context imbalance in 'leaf_ctx' - wrong count at exit
./inline-late-replay-tu.inc:18:9: warning: context imbalance in 'rec_ctx' - different lock contexts for basic block
 * check-error-end
 */
