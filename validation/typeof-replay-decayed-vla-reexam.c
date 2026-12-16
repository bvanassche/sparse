/*
 * Replaying suppressed warnings on a function whose decayed array parameter
 * becomes a constant-size array after tag completion must clear stale VLA
 * pending warnings before re-examining the parameter, while still warning
 * once on parameters that remain VLAs.
 */
enum e_v : unsigned char { EV = 1 } __attribute__((aligned(16)));

int live_use(void)
{
	fn_proto((int *)0);
	fn_still_vla((int *)0);
	return 0;
}

/*
 * check-name: typeof-replay-decayed-vla-reexam
 * check-command: sparse -m64 -std=gnu23 -Wvla -Wno-decl -include typeof-replay-decayed-vla-reexam.inc typeof-replay-decayed-vla-reexam-tu1.inc $file
 *
 * check-error-start
typeof-replay-decayed-vla-reexam-tu1.inc:3:15: error: undefined identifier 'undef_vla'
typeof-replay-decayed-vla-reexam.c: note: in included file (through builtin):
typeof-replay-decayed-vla-reexam.inc:9:58: warning: Variable length array is used.
 * check-error-end
 */
