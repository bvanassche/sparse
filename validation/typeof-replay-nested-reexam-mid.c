/*
 * Verify replay_suppressed_type_warnings_rec() does not propagate
 * root_will_reexam through an intermediate struct (Mid) that has
 * needs_reexam == 0 and will not be re-examined when Outer re-examines.
 */
struct Fwd {
	int x;
};

int f1(void)
{
	return (int)sizeof(struct Outer) + (int)sizeof(struct Mid);
}

/*
 * check-name: typeof-replay-nested-reexam-mid
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wno-decl -include typeof-replay-nested-reexam-mid.inc typeof-replay-nested-reexam-mid-tu1.inc $file
 *
 * check-error-start
typeof-replay-nested-reexam-mid-tu1.inc:3:15: error: undefined identifier 'undef_s43'
typeof-replay-nested-reexam-mid-tu1.inc: note: in included file (through builtin):
typeof-replay-nested-reexam-mid.inc:4:20: error: flexible array member 'a' is not last
typeof-replay-nested-reexam-mid.c: note: in included file (through builtin):
typeof-replay-nested-reexam-mid.inc:4:24: warning: restricted be32 degrades to integer
 * check-error-end
 */
