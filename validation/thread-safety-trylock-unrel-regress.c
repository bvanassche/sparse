struct __attribute__((capability("mutex"))) mutex { int x; };
static struct mutex mu;
static int g1 __attribute__((guarded_by(&mu)));

int try_lock(struct mutex *m) __attribute__((try_acquire_capability(1, m)));
void unlock(struct mutex *m) __attribute__((release_capability(m)));

/* F1: part_cons path must keep unconsumed/unacquired values in pend_unrel */
static void f1_part_cons_leak(void)
{
	int r = try_lock(&mu);
	if (r == 1)
		unlock(&mu);
	if (r != 0) {
		/* leaks &mu whenever r != 0 && r != 1 */
	}
}

/* F1 companion: subsequent branch unlocking remaining values must not warn */
static void f1_part_cons_ok(void)
{
	int r = try_lock(&mu);
	if (r == 1)
		unlock(&mu);
	if (r != 0) {
		if (r != 1)
			unlock(&mu);
	}
}

/* F2: unreleased pending trylocks must warn on loop back-edges */
static void f2_loop_unrel_leak(int cond, int stop)
{
	for (;;) {
		int r = try_lock(&mu);
		if (stop) {
			if (r)
				unlock(&mu);
			break;
		}
		if (cond && r)
			unlock(&mu);
		if (r) {
			/* leaks &mu when !cond && r != 0 */
		}
	}
}

/* F7 (caller): folded null-pointer compare with side effects is not pure */
typedef __typeof__((void *)0) null_t;

static void f7_caller_folded_null_se(void)
{
	int r = try_lock(&mu);
	if (r ? ((void *)0 == (null_t)(unlock(&mu), (void *)0)) : 0)
		g1 = 1;
}

/*
 * check-name: thread-safety-trylock-unrel-regress
 * check-command: sparse -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-trylock-unrel-regress.c:17:1: warning: mutex 'mu' is still held at the end of function
thread-safety-trylock-unrel-regress.c:11:25: note: mutex acquired here
thread-safety-trylock-unrel-regress.c:34:18: warning: expecting mutex 'mu' to be held at start of each loop
thread-safety-trylock-unrel-regress.c:35:33: note: mutex acquired here
thread-safety-trylock-unrel-regress.c:55:46: warning: releasing mutex 'mu' that was not held
thread-safety-trylock-unrel-regress.c:56:17: warning: writing variable 'g1' requires holding mutex 'mu' exclusively
 * check-error-end
 */
