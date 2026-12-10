/*
 * evaluate_late_replayed_symbols() runs at the end of top-level
 * expand_symbol(), before linearize_symbol() and check_context() for the
 * same symbol. It must save and restore has_error so late replay neither
 * clears an expand error's ERROR_CURR_PHASE (Case A: bad_with_ctx must
 * keep its context warning suppressed) nor leaks a replayed inline's
 * ERROR_CURR_PHASE into a clean caller (Case B: good_ctx must keep its
 * context imbalance warning).
 */

void bad_with_ctx(int c, int x, int y)
{
	if (c)
		__context__(1);
	switch (x) {
	case y:
		break;
	}
	(void)call_pre_rec(x);
	if (c)
		__context__(0);
}

void good_ctx(int c)
{
	if (c)
		__context__(1);
	(void)get_pre_rec_err();
	if (c)
		__context__(0);
}

/*
 * check-name: error-suppress-late-replay
 * check-command: sparse -Wno-decl -include error-suppress-late-replay.inc error-suppress-late-replay-tu1.inc $file
 *
 * check-error-start
error-suppress-late-replay-tu1.inc: note: in included file (through builtin):
error-suppress-late-replay.inc:13:22: error: incompatible types in conditional expression (different types):
error-suppress-late-replay.inc:13:22:    int
error-suppress-late-replay.inc:13:22:    void *
error-suppress-late-replay.c:16:14: error: Expected constant expression in case statement
error-suppress-late-replay.c: note: in included file (through builtin):
error-suppress-late-replay.inc:13:22: error: incompatible types in conditional expression (different types):
error-suppress-late-replay.inc:13:22:    int
error-suppress-late-replay.inc:13:22:    void *
error-suppress-late-replay.c:29:9: warning: context imbalance in 'good_ctx' - wrong count at exit
 * check-error-end
 */
