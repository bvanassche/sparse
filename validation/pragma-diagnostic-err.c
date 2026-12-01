struct __attribute__((capability("mutex"))) mutex { int dummy; };

struct state {
	struct mutex mu;
	int counter __attribute__((guarded_by(&mu)));
};

/* Thread-safety is OFF on command line; enable via pragma warning & error */
static void test_pragma_enable_and_error(struct state *s)
{
	s->counter = 1;					/* ok: off on CLI */

#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wthread-safety"
	s->counter = 2;					/* warning: enabled by pragma */
#pragma GCC diagnostic error "-Wthread-safety"
	s->counter = 3;					/* error: promoted by pragma */
#pragma GCC diagnostic warning "-Wthread-safety"
	s->counter = 4;					/* warning: NOT silenced after pragma error */
#pragma GCC diagnostic pop

	s->counter = 5;					/* ok: restored off */
}

static void test_next_fn_after_pragma_error(struct state *s)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wthread-safety"
	s->counter = 6;					/* warning: NOT silenced in next function */
#pragma GCC diagnostic pop
}

/*
 * check-name: pragma-diagnostic-err
 * check-command: sparse -fexperimental-late-parse-attributes $file
 *
 * check-error-start
pragma-diagnostic-err.c:15:10: warning: writing variable 'counter' requires holding mutex '&state::mu' exclusively
pragma-diagnostic-err.c:17:10: error: writing variable 'counter' requires holding mutex '&state::mu' exclusively
pragma-diagnostic-err.c:19:10: warning: writing variable 'counter' requires holding mutex '&state::mu' exclusively
pragma-diagnostic-err.c:29:10: warning: writing variable 'counter' requires holding mutex '&state::mu' exclusively
 * check-error-end
 */
