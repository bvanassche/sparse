struct __attribute__((capability("mutex"))) inc_mu { int d; };
extern struct inc_mu g_inc_mu;
extern int g_inc_val __attribute__((guarded_by(g_inc_mu)));

static int read_inc_val(void)
{
	return g_inc_val;
}

/* Popping past the -include stack in TU 1 must not corrupt TU 2's inherited state */
#pragma GCC diagnostic pop
#pragma GCC diagnostic pop
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wthread-safety"

/*
 * check-name: pragma-diagnostic-include-multi-tu
 * check-command: sparse -Wno-decl -Wthread-safety -include ./pragma-diagnostic-include.h $file $file
 */
