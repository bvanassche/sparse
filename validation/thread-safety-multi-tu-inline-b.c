/* Companion TU 2: must NOT expand TU 1's C99 inline body */
struct __attribute__((capability("mutex"))) CrossMu { int x; };
static struct CrossMu cross_mu;
static int cross_data __attribute__((guarded_by(cross_mu)));
int cross_trylock_zero(struct CrossMu *m) __attribute__((try_acquire_capability(0, m)));
void cross_unlock(struct CrossMu *m) __attribute__((release_capability(m)));

extern int cross_tu_c99_inline(int x);

static void test_cross_tu_inline(void)
{
	int r = cross_trylock_zero(&cross_mu);
	if (cross_tu_c99_inline(r) == 0) {
		cross_data = 1;
		cross_unlock(&cross_mu);
	}
}

/*
 * check-name: thread-safety-multi-tu-inline-b
 * check-command: sparse -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-multi-tu-inline-b.c:14:17: warning: writing variable 'cross_data' requires holding mutex 'cross_mu' exclusively
thread-safety-multi-tu-inline-b.c:15:29: warning: releasing mutex 'cross_mu' that was not held
 * check-error-end
 */
