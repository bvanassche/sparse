/*
 * Replaying an address-taken preamble inline wrapper in TU2 when TU2 provides
 * a different definition for its direct inline callee must re-uninline and
 * expand the wrapper with TU2's callee without spuriously uninlining the
 * callee standalone.
 */
static inline int h_si(int x)
{
	return x + 200;
}

int (*fp2)(int) = wrap_si;

/*
 * check-name: inline-replay-direct-call-tu-body
 * check-command: test-linearize -std=gnu11 -Wno-decl -include inline-replay-direct-call-tu-missing.inc inline-replay-direct-call-tu-missing-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): ^wrap_si:
 * check-output-contains: add\\.32.*\\$1
 * check-output-contains: add\\.32.*\\$200
 * check-output-excludes: ^h_si:
 */
