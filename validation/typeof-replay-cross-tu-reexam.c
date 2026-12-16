/*
 * Recursive replay_suppressed_type_warnings() must not wipe a member array's
 * pending warning when the enclosing struct has needs_reexam == 0 and will
 * not be re-examined.
 */
struct Fwd {
	int x;
};

int live_fn(void)
{
	struct Outer o;

	return (int)sizeof(o);
}

/*
 * check-name: typeof-replay-cross-tu-reexam
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wno-decl -include typeof-replay-cross-tu-reexam.inc typeof-replay-cross-tu-reexam-tu1.inc $file
 *
 * check-error-start
typeof-replay-cross-tu-reexam-tu1.inc:3:15: error: undefined identifier 'undef_tu1'
typeof-replay-cross-tu-reexam-tu1.inc: note: in included file (through builtin):
typeof-replay-cross-tu-reexam.inc:4:20: error: flexible array member 'a' is not last
typeof-replay-cross-tu-reexam.c: note: in included file (through builtin):
typeof-replay-cross-tu-reexam.inc:4:24: warning: restricted be32 degrades to integer
 * check-error-end
 */
