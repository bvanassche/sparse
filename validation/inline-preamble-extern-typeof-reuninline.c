/*
 * Preamble non-static inline functions that are only inline-checked in TU1
 * must still be promotable to external definitions in TU2, while preamble
 * external definitions already emitted in TU1 must not be re-emitted in TU2
 * even when their signature is refreshed for TU2's typeof types.
 */
struct sf6b {
	int a;
} __attribute__((designated_init));

extern int promo6(be32 p);
extern int once6(long p);

int tu2_use(long v)
{
	return once6(v);
}

/*
 * check-name: inline-preamble-extern-typeof-reuninline
 * check-command: test-linearize -Wbitwise -Wno-decl -include ./inline-preamble-extern-typeof-reuninline.inc ./inline-preamble-extern-typeof-reuninline-tu1.inc $file
 *
 * check-error-start
./inline-preamble-extern-typeof-reuninline-tu1.inc: note: in included file (through builtin):
./inline-preamble-extern-typeof-reuninline.inc:9:17: warning: cast from restricted be32
inline-preamble-extern-typeof-reuninline.c: note: in included file (through builtin):
./inline-preamble-extern-typeof-reuninline.inc:9:17: warning: cast from restricted be32
 * check-error-end
 *
 * check-output-ignore
 * check-output-pattern(2): promo6:
 * check-output-pattern(1): once6:
 */
