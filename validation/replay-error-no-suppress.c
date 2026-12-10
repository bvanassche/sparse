/*
 * An error reported while evaluate_replayed_symbols() evaluates a replayed
 * -include preamble symbol must not leave has_error set and suppress
 * expand-time or linearize-time warnings in other functions.
 */
static void lock(void) __attribute__((context(x, 0, 1)));

int deref(struct s __rcu *rp)
{
	return rp->v;
}

int imbalance(int c)
{
	if (c)
		lock();
	return 0;
}

void *tu2(void)
{
	return (void *)&bad_cmp;
}

/*
 * check-name: replay-error-no-suppress
 * check-command: sparse -Wno-decl -include ./replay-error-no-suppress.inc ./replay-error-no-suppress-tu1.inc $file
 *
 * check-error-start
replay-error-no-suppress.c: note: in included file (through builtin):
./replay-error-no-suppress.inc:9:18: error: incompatible types in comparison expression (different address spaces):
./replay-error-no-suppress.inc:9:18:    struct s [noderef] __rcu *
./replay-error-no-suppress.inc:9:18:    struct s *
replay-error-no-suppress.c:10:16: warning: dereference of noderef expression
replay-error-no-suppress.c:17:9: warning: context imbalance in 'imbalance' - wrong count at exit
 * check-error-end
 */
