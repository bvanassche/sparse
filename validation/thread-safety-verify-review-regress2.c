typedef struct __attribute__((capability("mutex"))) mutex {
	int dummy;
} mutex_t;

typedef struct __attribute__((capability("mutex"), reentrant_capability)) rmutex {
	int dummy;
} rmutex_t;

static mutex_t mu1, mu2;
static rmutex_t rmu;

static void lock(mutex_t *m) __attribute__((acquire_capability(m)));
static void unlock(mutex_t *m) __attribute__((release_capability(m)));
static int try_lock(mutex_t *m) __attribute__((try_acquire_capability(1, m)));
static int try_lock_zero(mutex_t *m) __attribute__((try_acquire_capability(0, m)));
static int try_lock2(mutex_t *a, mutex_t *b)
	__attribute__((try_acquire_capability(1, a, b)));

static void runlock(rmutex_t *m) __attribute__((release_capability(m)));
static int rtry_lock(rmutex_t *m) __attribute__((try_acquire_capability(1, m)));

static void auto_runlock(rmutex_t **mp) __attribute__((release_capability(**mp)))
{
	runlock(*mp);
}

static void cleanup_excl(int *p) __attribute__((locks_excluded(&mu1)))
{
	(void)p;
}

/* 1. from_earlier_iter loop trylocks must not be masked by current-iter state */
static int f1_loop_earlier_iter_r0(void)
	__attribute__((try_acquire_capability(1, &mu1)))
{
	for (int i = 0; ; i++) {
		int r = try_lock(&mu1);
		if (i == 0)
			continue;
		if (r == 0)
			return 0;
		return 1;
	}
}

static int f1_loop_earlier_iter_unlock(void)
	__attribute__((try_acquire_capability(1, &mu1)))
{
	for (int i = 0; ; i++) {
		int r = try_lock(&mu1);
		if (i == 0)
			continue;
		if (r) {
			unlock(&mu1);
			return 0;
		} else {
			return 0;
		}
	}
}

static int f1_loop_earlier_iter_intervening_lock(void)
	__attribute__((try_acquire_capability(1, &mu1)))
{
	for (int i = 0; ; i++) {
		int r = try_lock(&mu1);
		if (i == 0)
			continue;
		if (r == 0) {
			lock(&mu1);
			return 1;
		}
		return 1;
	}
}

/* 2. Collapsed pure-exit bundle remap with incompatible failed trylocks */
static int f2_collapsed_remap_incompatible_failed(int x)
	__attribute__((try_acquire_capability(1, &mu1)))
{
	int r = 0;
	switch (x) {
	case 0:
		r = try_lock(&mu1);
		if (r)
			return 1;
		goto out;
	case 1:
		r = try_lock_zero(&mu1);
		if (!r) {
			unlock(&mu1);
			return 0;
		}
		if (r != 1)
			return 0;
		goto out;
#define MK_UNMAT(N) \
	case N: \
		r = try_lock(&mu1); \
		if (r) return 1; \
		goto out;
	MK_UNMAT(2)  MK_UNMAT(3)  MK_UNMAT(4)  MK_UNMAT(5)  MK_UNMAT(6)
	MK_UNMAT(7)  MK_UNMAT(8)  MK_UNMAT(9)  MK_UNMAT(10) MK_UNMAT(11)
	MK_UNMAT(12) MK_UNMAT(13) MK_UNMAT(14) MK_UNMAT(15) MK_UNMAT(16)
	MK_UNMAT(17) MK_UNMAT(18) MK_UNMAT(19) MK_UNMAT(20) MK_UNMAT(21)
	MK_UNMAT(22) MK_UNMAT(23) MK_UNMAT(24) MK_UNMAT(25) MK_UNMAT(26)
	MK_UNMAT(27) MK_UNMAT(28) MK_UNMAT(29) MK_UNMAT(30) MK_UNMAT(31)
	MK_UNMAT(32) MK_UNMAT(33) MK_UNMAT(34) MK_UNMAT(35) MK_UNMAT(36)
	MK_UNMAT(37) MK_UNMAT(38) MK_UNMAT(39) MK_UNMAT(40) MK_UNMAT(41)
	MK_UNMAT(42) MK_UNMAT(43) MK_UNMAT(44) MK_UNMAT(45) MK_UNMAT(46)
	MK_UNMAT(47) MK_UNMAT(48) MK_UNMAT(49) MK_UNMAT(50) MK_UNMAT(51)
	MK_UNMAT(52) MK_UNMAT(53) MK_UNMAT(54) MK_UNMAT(55) MK_UNMAT(56)
	MK_UNMAT(57) MK_UNMAT(58) MK_UNMAT(59) MK_UNMAT(60) MK_UNMAT(61)
	MK_UNMAT(62) MK_UNMAT(63) MK_UNMAT(64) MK_UNMAT(65) MK_UNMAT(66)
#undef MK_UNMAT
	default:
		return 0;
	}
out:
	return r;
}

/* 3. Existential &Owner::field wildcard matching via ts_cap_matches */
struct holder {
	mutex_t m;
	void (*excl)(void) __attribute__((locks_excluded(&m)));
	void (*rel)(void) __attribute__((release_capability(&m)));
	void (*acq)(void) __attribute__((acquire_capability(&m)));
};

static int f3_wildcard_intervening_excl(struct holder *h)
	__attribute__((try_acquire_capability(1, &h->m)))
{
	int r = try_lock(&h->m);
	h->excl();
	return r;
}

static int f3_wildcard_intervening_rel(struct holder *h)
	__attribute__((try_acquire_capability(1, &h->m)))
{
	int r = try_lock(&h->m);
	h->rel();
	return r;
}

static int f3_wildcard_acq_then_rel(struct holder *h)
	__attribute__((try_acquire_capability(1, &h->m)))
{
	int r = try_lock(&h->m);
	h->acq();
	h->rel();
	return r;
}

static int f3_wildcard_pure_exit(struct holder *h, int c)
	__attribute__((try_acquire_capability(1, &h->m)))
{
	int r = 0;
	if (c) {
		lock(&h->m);
		r = 1;
	}
	h->rel();
	return r;
}

/* 4. Nested pointer subtraction avoids O(2^N) walk; folded compare checks orig_index */
typedef __typeof__((void *)0) null_t;

static int f4_nested_ptrsub(int *p, int *q)
	__attribute__((try_acquire_capability(1, &mu1)))
{
	int r = try_lock(&mu1);
	return (int)(((p + ((p + ((p + ((p + ((p + ((p + ((p + ((p + ((p + ((p + ((p + ((p + ((p + ((p + ((p + ((p + ((p + ((p + ((p + (p - q)) - q)) - q)) - q)) - q)) - q)) - q)) - q)) - q)) - q)) - q)) - q)) - q)) - q)) - q)) - q)) - q)) - q)) - q)) - q)) ? r : r;
}

static int f4_folded_compare_orig_index(void)
	__attribute__((try_acquire_capability(1, &mu1)))
{
	return (void *)0 != (null_t)(try_lock(&mu1), (void *)0);
}

/* 5. Pre-return cleanup sees live lockset (locks_excluded & reentrant stmt-expr) */
static int f5_preret_cleanup_locks_excluded(void)
	__attribute__((try_acquire_capability(1, &mu1)))
{
	int r;
	{
		int g __attribute__((cleanup(cleanup_excl))) = 0;
		(void)g;
		r = try_lock(&mu1);
	}
	return r;
}

static int f5_reentrant_stmt_expr_cleanup(void)
	__attribute__((try_acquire_capability(1, &rmu)))
{
	return ({
		rmutex_t *g __attribute__((cleanup(auto_runlock))) = &rmu;
		rtry_lock(&rmu);
	});
}

/* 6. Pre-loop trylock copied inside a loop is not treated as from_earlier_iter */
static int f6_loop_copy_preloop_trylock(void)
	__attribute__((try_acquire_capability(1, &mu1)))
{
	int r = try_lock(&mu1);
	for (int i = 0; i < 2; i++) {
		int r2 = r;
		(void)r2;
	}
	return r;
}

/* 7. Partial consumption of multi-capability try_acquire_capability attributes */
static int f7_multicap_intervening_unlock(void)
	__attribute__((try_acquire_capability(1, &mu1, &mu2)))
{
	int r = try_lock2(&mu1, &mu2);
	unlock(&mu1);
	return r;
}

static int f7_multicap_unlock_nonexit(void)
	__attribute__((try_acquire_capability(1, &mu2)))
{
	int r = try_lock2(&mu1, &mu2);
	unlock(&mu1);
	return r;
}

static int f7_multicap_partial_then_branch(void)
	__attribute__((try_acquire_capability(1, &mu2)))
{
	int r = try_lock2(&mu1, &mu2);
	unlock(&mu1);
	if (r)
		return 1;
	return 0;
}

/* 8. Overflowed pure-exit block replay applies intervening release consumption */
static int f8_overflow_replay_unlock(int x)
	__attribute__((try_acquire_capability(1, &mu1)))
{
	int r = 0;
	if (x < 40) {
		switch (x) {
#define MK_Q1(N) \
		case N: { \
			int t##N = try_lock(&mu2); \
			t##N = 0; \
			(void)t##N; \
			r = 0; \
			goto q1; \
		}
		MK_Q1(0)  MK_Q1(1)  MK_Q1(2)  MK_Q1(3)  MK_Q1(4)
		MK_Q1(5)  MK_Q1(6)  MK_Q1(7)  MK_Q1(8)  MK_Q1(9)
		MK_Q1(10) MK_Q1(11) MK_Q1(12) MK_Q1(13) MK_Q1(14)
		MK_Q1(15) MK_Q1(16) MK_Q1(17) MK_Q1(18) MK_Q1(19)
		MK_Q1(20) MK_Q1(21) MK_Q1(22) MK_Q1(23) MK_Q1(24)
		MK_Q1(25) MK_Q1(26) MK_Q1(27) MK_Q1(28) MK_Q1(29)
		MK_Q1(30) MK_Q1(31) MK_Q1(32)
#undef MK_Q1
		default:
			return 0;
		}
q1:
		goto out;
	} else {
		switch (x) {
#define MK_Q2(N) \
		case N: { \
			int s##N = try_lock(&mu2); \
			s##N = 0; \
			(void)s##N; \
			r = 0; \
			goto q2; \
		}
		MK_Q2(40) MK_Q2(41) MK_Q2(42) MK_Q2(43) MK_Q2(44)
		MK_Q2(45) MK_Q2(46) MK_Q2(47) MK_Q2(48) MK_Q2(49)
		MK_Q2(50) MK_Q2(51) MK_Q2(52) MK_Q2(53) MK_Q2(54)
		MK_Q2(55) MK_Q2(56) MK_Q2(57) MK_Q2(58) MK_Q2(59)
		MK_Q2(60) MK_Q2(61) MK_Q2(62) MK_Q2(63) MK_Q2(64)
		MK_Q2(65) MK_Q2(66) MK_Q2(67) MK_Q2(68) MK_Q2(69)
		MK_Q2(70) MK_Q2(71) MK_Q2(72)
#undef MK_Q2
		default:
			return 0;
		}
q2:
		goto out;
	}
out:
	unlock(&mu2);
	return r;
}

/* 9. Unmodeled try_acquire still verifies unconditional acquire/requires locks */
static float f9_unmodeled_hides_acquire(void)
	__attribute__((acquire_capability(&mu1), try_acquire_capability(1, &mu2)))
{
	return 0.0f;
}

static float f9_unmodeled_conditional_ok(int c)
	__attribute__((try_acquire_capability(1, &mu2)))
{
	if (c) {
		lock(&mu2);
		return 1.0f;
	}
	return 0.0f;
}

static float f9_unmodeled_wildcard_skip(void)
	__attribute__((acquire_capability(&mu1), try_acquire_capability(1, "*")))
{
	return 0.0f;
}

/* 10. Folded null-pointer comparison with side effects is not pure */
static int f10_folded_null_se(void)
	__attribute__((try_acquire_capability(1, &mu1)))
{
	if (try_lock(&mu1) ? ((void *)0 == (null_t)(unlock(&mu1), (void *)0)) : 0)
		return 1;
	return 0;
}

/*
 * check-name: thread-safety-verify-review-regress2
 * check-command: sparse -Wno-decl -Wthread-safety -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-verify-review-regress2.c:37:33: warning: acquiring mutex 'mu1' that is already held
thread-safety-verify-review-regress2.c:37:33: note: mutex acquired here
thread-safety-verify-review-regress2.c:41:25: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-review-regress2.c:37:33: note: mutex acquired here
thread-safety-verify-review-regress2.c:50:33: warning: acquiring mutex 'mu1' that is already held
thread-safety-verify-review-regress2.c:50:33: note: mutex acquired here
thread-safety-verify-review-regress2.c:55:25: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-review-regress2.c:50:33: note: mutex acquired here
thread-safety-verify-review-regress2.c:57:25: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-review-regress2.c:50:33: note: mutex acquired here
thread-safety-verify-review-regress2.c:66:33: warning: acquiring mutex 'mu1' that is already held
thread-safety-verify-review-regress2.c:70:29: note: mutex acquired here
thread-safety-verify-review-regress2.c:66:33: warning: acquiring mutex 'mu1' that is already held
thread-safety-verify-review-regress2.c:66:33: note: mutex acquired here
thread-safety-verify-review-regress2.c:70:29: warning: acquiring mutex 'mu1' that is already held
thread-safety-verify-review-regress2.c:66:33: note: mutex acquired here
thread-safety-verify-review-regress2.c:120:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-review-regress2.c:79:24: note: mutex acquired here
thread-safety-verify-review-regress2.c:135:16: warning: cannot call function 'excl' while mutex '&holder::m' is held
thread-safety-verify-review-regress2.c:143:15: warning: releasing mutex '&holder::m' that was not held
thread-safety-verify-review-regress2.c:144:9: warning: expecting mutex 'h->m' to be held at the end of function
thread-safety-verify-review-regress2.c:140:24: note: mutex acquired here
thread-safety-verify-review-regress2.c:151:15: warning: acquiring mutex '&holder::m' that is already held
thread-safety-verify-review-regress2.c:150:25: note: mutex acquired here
thread-safety-verify-review-regress2.c:153:9: warning: expecting mutex 'h->m' to be held at the end of function
thread-safety-verify-review-regress2.c:148:24: note: mutex acquired here
thread-safety-verify-review-regress2.c:164:9: warning: mutex 'h->m' is not held on every path through here
thread-safety-verify-review-regress2.c:161:21: note: mutex acquired here
thread-safety-verify-review-regress2.c:164:15: warning: releasing mutex '&holder::m' that was not held
thread-safety-verify-review-regress2.c:165:9: warning: expecting mutex 'h->m' to be held at the end of function
thread-safety-verify-review-regress2.c:157:24: note: mutex acquired here
thread-safety-verify-review-regress2.c:181:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-review-regress2.c:181:46: note: mutex acquired here
thread-safety-verify-review-regress2.c:190:21: warning: cannot call function 'cleanup_excl' while mutex 'mu1' is held
thread-safety-verify-review-regress2.c:200:9: warning: expecting mutex 'rmu' to be held at the end of function
thread-safety-verify-review-regress2.c:198:24: note: mutex acquired here
thread-safety-verify-review-regress2.c:201:26: warning: releasing mutex 'rmu' that was not held
thread-safety-verify-review-regress2.c:223:15: warning: releasing mutex 'mu1' that was not held
thread-safety-verify-review-regress2.c:224:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-review-regress2.c:220:24: note: mutex acquired here
thread-safety-verify-review-regress2.c:231:15: warning: releasing mutex 'mu1' that was not held
thread-safety-verify-review-regress2.c:239:15: warning: releasing mutex 'mu1' that was not held
thread-safety-verify-review-regress2.c:298:15: warning: releasing mutex 'mu2' that was not held
thread-safety-verify-review-regress2.c:307:1: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-review-regress2.c:303:14: note: mutex acquired here
thread-safety-verify-review-regress2.c:329:59: warning: releasing mutex 'mu1' that was not held
thread-safety-verify-review-regress2.c:330:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-review-regress2.c:327:24: note: mutex acquired here
 * check-error-end
 */
