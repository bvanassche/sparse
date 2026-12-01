/*
 * Branch-order symmetry for -Wcontext under -Wsparse-error when one branch
 * uses #pragma GCC diagnostic warning "-Wcontext" and another uses DIAG_DEFAULT.
 */
static int try_warn_then_default(int a, int b) __attribute__((context(cl, 0, -1)))
{
	if (a) {
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
		return b;
#pragma GCC diagnostic pop
	}
	return b;
}

static int try_default_then_warn(int a, int b) __attribute__((context(cl, 0, -1)))
{
	if (a)
		return b;
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
	return b;
#pragma GCC diagnostic pop
}

static void ctx_lock(void) __attribute__((context(cl, 0, 1)));

static int nontry_warn_then_default(int c)
{
	ctx_lock();
	if (c) {
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
		return 1;
#pragma GCC diagnostic pop
	}
	return 0;
}

static int nontry_default_then_warn(int c)
{
	ctx_lock();
	if (c)
		return 1;
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
	return 0;
#pragma GCC diagnostic pop
}

/*
 * check-name: pragma-diagnostic-sparse-error-ctx
 * check-command: sparse -Wcontext -Wsparse-error $file
 * check-exit-value: 1
 *
 * check-error-start
pragma-diagnostic-sparse-error-ctx.c:5:12: error: context imbalance in 'try_warn_then_default' - wrong count at exit
pragma-diagnostic-sparse-error-ctx.c:16:12: error: context imbalance in 'try_default_then_warn' - wrong count at exit
pragma-diagnostic-sparse-error-ctx.c:28:12: error: context imbalance in 'nontry_warn_then_default' - wrong count at exit
pragma-diagnostic-sparse-error-ctx.c:40:12: error: context imbalance in 'nontry_default_then_warn' - wrong count at exit
 * check-error-end
 */
