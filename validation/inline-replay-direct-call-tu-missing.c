/*
 * Replaying an address-taken preamble inline wrapper in TU2 when its direct
 * preamble-declared inline callee has no definition in TU2 must still diagnose
 * "marked inline, but without a definition".
 */
int (*fp2)(int) = wrap_si;

/*
 * check-name: inline-replay-direct-call-tu-missing
 * check-command: sparse -std=gnu11 -Wno-decl -include inline-replay-direct-call-tu-missing.inc inline-replay-direct-call-tu-missing-tu1.inc $file
 *
 * check-error-start
inline-replay-direct-call-tu-missing.c: note: in included file (through builtin):
inline-replay-direct-call-tu-missing.inc:4:20: error: marked inline, but without a definition
 * check-error-end
 */
