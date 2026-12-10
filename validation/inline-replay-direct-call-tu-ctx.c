/*
 * Replaying preamble inline wrappers with per-TU inline callees must check
 * -Wcontext on the wrapper with TU2's callee (not spuriously on the standalone
 * callee, and without dropping imbalance checks on TU2's definition).
 */
static inline void h_ctx_ok(void)
{
	__context__(1);
}

static inline void h_ctx_bad(void)
{
	__context__(2);
}

void (*fp2_ok)(void) = wrap_ctx_ok;
void (*fp2_bad)(void) = wrap_ctx_bad;

/*
 * check-name: inline-replay-direct-call-tu-ctx
 * check-command: sparse -std=gnu11 -Wno-decl -include inline-replay-direct-call-tu-ctx.inc inline-replay-direct-call-tu-ctx-tu1.inc $file
 *
 * check-error-start
inline-replay-direct-call-tu-ctx.c: note: in included file (through builtin):
inline-replay-direct-call-tu-ctx.inc:9:20: warning: context imbalance in 'wrap_ctx_bad' - wrong count at exit
 * check-error-end
 */
