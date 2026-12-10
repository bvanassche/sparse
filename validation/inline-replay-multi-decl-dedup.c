/*
 * Replaying a preamble static inline function referenced via both a forward
 * declaration and its definition in TU2 must re-uninline it at most once per
 * TU without duplicating -Wcontext warnings or IR.
 */
static inline int h_si(void)
{
	__context__(1);
	return 2;
}
void *p2a = &get_wrap_early;
void *p2b = &wrap;

/*
 * check-name: inline-replay-multi-decl-dedup
 * check-command: sparse -Wcontext -Wno-decl -include inline-replay-multi-decl-dedup.inc inline-replay-multi-decl-dedup-tu1.inc $file
 *
 * check-error-start
inline-replay-multi-decl-dedup.c: note: in included file (through builtin):
inline-replay-multi-decl-dedup.inc:7:19: warning: context imbalance in 'wrap' - wrong count at exit
 * check-error-end
 */
