struct __attribute__((capability("mutex"))) mutex {
	int x;
};

static struct mutex mu1, mu2, mu3;
static struct mutex cyc_b;
static struct mutex cyc_a __attribute__((acquired_before(cyc_b)));
static struct mutex cyc_b __attribute__((acquired_before(cyc_a)));
static struct mutex dm[6];

void lock(struct mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct mutex *m) __attribute__((release_capability(m)));
int trylock(struct mutex *m) __attribute__((try_acquire_capability(1, m)));
int trylock_zero(struct mutex *m) __attribute__((try_acquire_capability(0, m)));
int trylock_overlap(void)
	__attribute__((try_acquire_capability_range(1, 2, mu1)))
	__attribute__((try_acquire_capability_range(2, 2, mu2)));
void excluded_mu1(void) __attribute__((locks_excluded(mu1)));
void side_effect(void);
void noop_cleanup(int *p);
void cl_excl_mu1(int *p) __attribute__((locks_excluded(mu1)));
void cl_acq_mu1(int *p) __attribute__((acquire_capability(mu1)));
double sneak_dbl(const int *p);
void leak_const_ptr(const int *p, int **out);

/* C1: conditional alias c ? r : 0 retired must not consume r's trylock */
int c1_scope_exit(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	{
		int s = c ? r : 0;
		if (s != 0)
			return 1;
	}
	return 0;
}

int c1_reassign(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	int s = c ? r : 0;
	if (s != 0)
		return 1;
	s = 1;
	(void)s;
	return 0;
}

/* C2: stale fk->def_vars after reassigning r */
int c2_leak(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	int a = r + 1;
	r = 0;
	(void)r;
	return a ? 0 : 0;
}

int c2_unheld_zero(void) __attribute__((try_acquire_capability(0, mu1)))
{
	int r = trylock_zero(&mu1);
	int a = r + 1;
	r = 0;
	(void)r;
	return a ? 0 : 0;
}

int c2_unheld_one(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	int a = r + 1;
	r = 1;
	(void)r;
	return (a + c) ? 1 : 1;
}

/* C3: non-pure join with unrelated lock(&mu1) + terminator testing r */
int c3_nonpure_join(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	if (c)
		lock(&mu1);
	if (r)
		return 1;
	lock(&mu2);
	unlock(&mu2);
	return 0;
}

/* C4: irreducible cycle must not free external entry pred early */
int c4_irred_cycle(int c1, int c2, int c3) __attribute__((try_acquire_capability(1, mu3)))
{
	int r = trylock_overlap();
	if (c1) {
		if (r < 1 || r > 2)
			return 0;
		side_effect();
		goto L1;
	} else {
		if (r < 1 || r > 2)
			return 0;
		side_effect();
		goto L2;
	}
L1:
	if (c2)
		goto L3;
	unlock(&mu1);
	return 0;
L2:
	if (c3)
		goto L3;
	unlock(&mu1);
	return 0;
L3:
	if (c1)
		goto L1;
	goto L2;
}

/* C5: inner cleanup block must not prune outer variable ranges */
int c5_cleanup_rep_ok(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = 0;
	{
		int g __attribute__((cleanup(noop_cleanup))) = 0;
		(void)g;
		if (c)
			(void)0;
	}
	return r;
}

/* C14: lock-order cycle warning emitted once across trylock callees */
int c14_try1(void) __attribute__((try_acquire_capability(1, cyc_a)))
{
	return trylock(&cyc_a);
}

int c14_try2(void) __attribute__((try_acquire_capability(1, cyc_a)))
{
	return trylock(&cyc_a);
}

void c14_normal(void)
{
	lock(&cyc_a);
	unlock(&cyc_a);
}

/* E1: intervening lock/unlock/locks_excluded vs unmaterialized trylock */
int e1_lock_try_unlock(void) __attribute__((try_acquire_capability(1, mu1)))
{
	lock(&mu1);
	int r = trylock(&mu1);
	unlock(&mu1);
	return r;
}

int e1_try_lock_unlock(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	lock(&mu1);
	unlock(&mu1);
	return r;
}

int e1_try_excluded(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	excluded_mu1();
	return r;
}

/* E2: post-return cleanup locks_excluded & double-acquire on has_may */
int e2_may_excluded(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int g __attribute__((cleanup(cl_excl_mu1))) = 0;
	(void)g;
	return trylock(&mu1) + trylock(&dm[0]) + trylock(&dm[1]) +
	       trylock(&dm[2]) + trylock(&dm[3]) + trylock(&dm[4]) +
	       trylock(&dm[5]);
}

int e2_may_double_lock(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int g __attribute__((cleanup(cl_acq_mu1))) = 0;
	(void)g;
	return trylock(&mu1) + trylock(&dm[0]) + trylock(&dm[1]) +
	       trylock(&dm[2]) + trylock(&dm[3]) + trylock(&dm[4]) +
	       trylock(&dm[5]);
}

/* Callee-side double return and mutable out-param escapes */
int callee_dbl_escape(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	double d = sneak_dbl(&r);
	int *q = (int *)0;
	__builtin_memcpy(&q, &d, sizeof(q));
	*q = 0;
	return r;
}

int callee_out_escape(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	int *q = (int *)0;
	leak_const_ptr(&r, &q);
	*q = 0;
	return r;
}

/*
 * check-name: thread-safety-verify-review-regress
 * check-command: sparse -std=gnu23 -Wno-decl -Wthread-safety -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-verify-review-regress.c:35:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-review-regress.c:29:24: note: mutex acquired here
thread-safety-verify-review-regress.c:46:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-review-regress.c:40:24: note: mutex acquired here
thread-safety-verify-review-regress.c:56:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-review-regress.c:52:24: note: mutex acquired here
thread-safety-verify-review-regress.c:65:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-review-regress.c:59:41: note: mutex acquired here
thread-safety-verify-review-regress.c:74:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-review-regress.c:68:41: note: mutex acquired here
thread-safety-verify-review-regress.c:82:21: warning: acquiring mutex 'mu1' that is already held
thread-safety-verify-review-regress.c:80:24: note: mutex acquired here
thread-safety-verify-review-regress.c:83:13: warning: mutex 'mu1' is not held on every path through here
thread-safety-verify-review-regress.c:82:21: note: mutex acquired here
thread-safety-verify-review-regress.c:109:9: warning: mutex 'mu2' is still held at the end of function
thread-safety-verify-review-regress.c:93:32: note: mutex acquired here
thread-safety-verify-review-regress.c:114:9: warning: mutex 'mu2' is still held at the end of function
thread-safety-verify-review-regress.c:93:32: note: mutex acquired here
thread-safety-verify-review-regress.c:6:21: warning: cycle in acquired_before/after dependencies, starting with 'cyc_b'
thread-safety-verify-review-regress.c:155:24: warning: acquiring mutex 'mu1' that is already held
thread-safety-verify-review-regress.c:154:13: note: mutex acquired here
thread-safety-verify-review-regress.c:157:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-review-regress.c:152:45: note: mutex acquired here
thread-safety-verify-review-regress.c:163:13: warning: acquiring mutex 'mu1' that is already held
thread-safety-verify-review-regress.c:162:24: note: mutex acquired here
thread-safety-verify-review-regress.c:165:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-review-regress.c:160:45: note: mutex acquired here
thread-safety-verify-review-regress.c:171:21: warning: cannot call function 'excluded_mu1' while mutex 'mu1' is held
thread-safety-verify-review-regress.c:178:13: warning: cannot call function 'cl_excl_mu1' while mutex 'mu1' is held
thread-safety-verify-review-regress.c:180:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-review-regress.c:176:42: note: mutex acquired here
thread-safety-verify-review-regress.c:180:9: warning: mutex 'dm[5]' is still held at the end of function
thread-safety-verify-review-regress.c:182:23: note: mutex acquired here
thread-safety-verify-review-regress.c:180:9: warning: mutex 'dm[4]' is still held at the end of function
thread-safety-verify-review-regress.c:181:59: note: mutex acquired here
thread-safety-verify-review-regress.c:180:9: warning: mutex 'dm[3]' is still held at the end of function
thread-safety-verify-review-regress.c:181:41: note: mutex acquired here
thread-safety-verify-review-regress.c:180:9: warning: mutex 'dm[2]' is still held at the end of function
thread-safety-verify-review-regress.c:181:23: note: mutex acquired here
thread-safety-verify-review-regress.c:180:9: warning: mutex 'dm[1]' is still held at the end of function
thread-safety-verify-review-regress.c:180:57: note: mutex acquired here
thread-safety-verify-review-regress.c:180:9: warning: mutex 'dm[0]' is still held at the end of function
thread-safety-verify-review-regress.c:180:39: note: mutex acquired here
thread-safety-verify-review-regress.c:180:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-review-regress.c:180:23: note: mutex acquired here
thread-safety-verify-review-regress.c:187:13: warning: acquiring mutex 'mu1' that is already held
thread-safety-verify-review-regress.c:189:23: note: mutex acquired here
thread-safety-verify-review-regress.c:189:9: warning: mutex 'dm[5]' is still held at the end of function
thread-safety-verify-review-regress.c:191:23: note: mutex acquired here
thread-safety-verify-review-regress.c:189:9: warning: mutex 'dm[4]' is still held at the end of function
thread-safety-verify-review-regress.c:190:59: note: mutex acquired here
thread-safety-verify-review-regress.c:189:9: warning: mutex 'dm[3]' is still held at the end of function
thread-safety-verify-review-regress.c:190:41: note: mutex acquired here
thread-safety-verify-review-regress.c:189:9: warning: mutex 'dm[2]' is still held at the end of function
thread-safety-verify-review-regress.c:190:23: note: mutex acquired here
thread-safety-verify-review-regress.c:189:9: warning: mutex 'dm[1]' is still held at the end of function
thread-safety-verify-review-regress.c:189:57: note: mutex acquired here
thread-safety-verify-review-regress.c:189:9: warning: mutex 'dm[0]' is still held at the end of function
thread-safety-verify-review-regress.c:189:39: note: mutex acquired here
thread-safety-verify-review-regress.c:189:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-review-regress.c:189:23: note: mutex acquired here
thread-safety-verify-review-regress.c:202:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-review-regress.c:197:24: note: mutex acquired here
thread-safety-verify-review-regress.c:202:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-review-regress.c:195:44: note: mutex acquired here
thread-safety-verify-review-regress.c:211:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-review-regress.c:207:24: note: mutex acquired here
thread-safety-verify-review-regress.c:211:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-review-regress.c:205:44: note: mutex acquired here
 * check-error-end
 */
