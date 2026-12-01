/*
 * Regression tests for caller-side and callee-side trylock analysis
 * (Waves 6A & 6B).
 */

struct __attribute__((capability("mutex"))) Mutex {};
struct __attribute__((capability("mutex"), reentrant_capability)) RMutex {};
struct Mutex mu1, mu2, pm[33], m[10];
struct RMutex rmu1;
int data1 __attribute__((guarded_by(mu1)));
int data2 __attribute__((guarded_by(mu2)));

void lock(struct Mutex *m) __attribute__((acquire_capability(m)));
void lock_sh(struct Mutex *m) __attribute__((acquire_shared_capability(m)));
void unlock(struct Mutex *m) __attribute__((release_capability(m)));
void unlock_sh(struct Mutex *m) __attribute__((release_shared_capability(m)));
void assert_m(struct Mutex *m) __attribute__((assert_capability(m)));
int trylock(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));
int trylock_one(struct Mutex *m) __attribute__((try_acquire_capability_range(1, 1, m)));
int trylock_zero(struct Mutex *m) __attribute__((try_acquire_capability(0, m)));
int trylock_sh(struct Mutex *m) __attribute__((try_acquire_shared_capability(1, m)));
_Bool trylock_b(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));
void rlock(struct RMutex *m) __attribute__((acquire_capability(m)));
void runlock(struct RMutex *m) __attribute__((release_capability(m)));
int rtrylock(struct RMutex *m) __attribute__((try_acquire_capability(1, m)));
int range_trylock(void) __attribute__((try_acquire_capability_range(1, 2, mu1)));
int multi_overlap(void)
	__attribute__((try_acquire_capability_range(1, 1, mu1)))
	__attribute__((try_acquire_capability_range(2, 2, mu1, mu2)));
int multi_overlap_reent(void)
	__attribute__((try_acquire_capability_range(1, 1, rmu1)))
	__attribute__((try_acquire_capability_range(2, 2, rmu1, mu2)));
void *get_locked(void)
	__attribute__((try_acquire_capability_range(1, (unsigned long)-4096L, mu1)));
static inline int is_err(const void *p)
{
	return (unsigned long)p >= (unsigned long)-4095L;
}
void side_fx(void);

/* === Wave 6A: Caller-side & range tracking === */

/* 1a-c: same-block downgrade/upgrade and extra reentrant lock */
static void bug_downgrade_same_block(int a)
{
	int r = trylock(&mu1);
	if (a) {
		if (r) {
			unlock(&mu1);
			lock_sh(&mu1);
		}
	}
	if (r) {
		data1 = 1;
		unlock(&mu1);
	}
}

static void bug_upgrade_same_block(int a)
{
	int r = trylock_sh(&mu1);
	if (a) {
		if (r) {
			unlock_sh(&mu1);
			lock(&mu1);
		}
	}
	if (r)
		unlock_sh(&mu1);
}

static void bug_reentrant_extra_lock(int a)
{
	int r = rtrylock(&rmu1);
	if (a) {
		if (r)
			rlock(&rmu1);
	}
	if (r)
		runlock(&rmu1);
}

/* 2: drop_unheld must not inflate acquired and hide double-lock; overlapping caller attrs */
static void bug_drop_unheld_double_lock(void)
{
	int r = range_trylock();
	if (r == 1)
		data1 = 1;
	else
		lock(&mu1);
	if (r == 2)
		data1 = 2;
	unlock(&mu1);
}

static void valid_caller_multi_overlap(void)
{
	int r = multi_overlap();
	if (r >= 1 && r <= 2) {
		if (r == 2)
			unlock(&mu2);
		unlock(&mu1);
	}
}

static void bug_caller_multi_overlap_resurrect(void)
{
	int r = multi_overlap();
	if (r >= 1 && r <= 2) {
		unlock(&mu1);
		if (r == 2) {
			data1 = 1;
			unlock(&mu2);
		}
	}
}

/* 3: ERR_PTR wraparound on &p->field, p->arr, &p[-1] */
struct obj { int a; int b; int arr[4]; };

static int bug_err_ptr_member_addr(void) __attribute__((try_acquire_capability(1, mu1)))
{
	struct obj *p = (struct obj *)-4L;
	if (&p->b == (int *)0)
		return 1;
	lock(&mu1);
	return 1;
}

static int bug_err_ptr_array_decay(void) __attribute__((try_acquire_capability(1, mu1)))
{
	struct obj *p = (struct obj *)-8L;
	if (p->arr == (int *)0)
		return 1;
	lock(&mu1);
	return 1;
}

static int bug_neg_subscript_null(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int *p = (int *)4L;
	if (&p[-1] == (int *)0)
		return 1;
	lock(&mu1);
	return 1;
}

static int *bug_ret_member_of_err_ptr(struct obj *p) __attribute__((try_acquire_capability(1, mu1)))
{
	if (!p)
		return (int *)0;
	lock(&mu1);
	return &p->b;
}

static int *valid_ret_member_checked(struct obj *p) __attribute__((try_acquire_capability(1, mu1)))
{
	if (!p || is_err(p))
		return (int *)0;
	lock(&mu1);
	return &p->b;
}

/* 4: cross-operand / cross-argument modifications */
static int bug_cmp_mod(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int x = 0;
	if ((x == 0) == (x = 1))
		return 1;
	lock(&mu1);
	return 1;
}

static inline int first_arg(int a, int b) { (void)b; return a; }
static int bug_inline_arg_mod_callee(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int x = 1;
	if (first_arg(x, (x = 0)))
		return 1;
	lock(&mu1);
	return 1;
}

static void bug_caller_cmp_se_mod(void)
{
	int c = 0;
	if (c == ({ c = 1; trylock_one(&mu1); })) {
		data1 = 1;
		unlock(&mu1);
	}
}

static inline int eq_helper(int a, int b) { return a == b; }
static void bug_inline_arg_mod_caller(void)
{
	int k = 0;
	if (eq_helper(({ k = 1; trylock_one(&mu1); }), k)) {
		data1 = 1;
		unlock(&mu1);
	}
}

/* 5-6: short-circuit confluence & implied && */
static void valid_sc_and_or(int c, int d, int *out)
{
	int r = trylock_zero(&mu1);
	if (c && (r != 0))
		return;
	if (d)
		*out = 1;
	if (r == 0)
		unlock(&mu1);
}

static void valid_sc_or(int c, int d, int *out)
{
	int r = trylock_zero(&mu1);
	if (c || (r == 0)) {
		if (d)
			*out = 1;
	}
	if (r == 0)
		unlock(&mu1);
}

static void valid_implied_and(void)
{
	int r = trylock_one(&mu1);
	if ((r == 1) && (r > 0)) {
		data1 = 1;
		unlock(&mu1);
	}
}

/* 7: caller-side loop re-test after unlock */
static void bug_loop_retest_same_if(int n)
{
	int r = trylock(&mu1);
	for (int i = 0; i < n; i++) {
		if (r) {
			data1 = 1;
			unlock(&mu1);
		}
	}
}

static void valid_loop_if_break(int n)
{
	int r = trylock(&mu1);
	for (int i = 0; i < n; i++) {
		if (r) {
			data1 = 1;
			unlock(&mu1);
			break;
		}
	}
}

static void valid_loop_retry(int n)
{
	for (int i = 0; i < n; i++) {
		int r = trylock(&mu1);
		if (r) {
			data1 = 1;
			unlock(&mu1);
		}
	}
}

/* 8: comma & ternary < 0 helper + multi-param helper(r, r) + self-recursive inline */
static void valid_caller_comma(void)
{
	if ((side_fx(), trylock(&mu1))) {
		data1 = 1;
		unlock(&mu1);
	}
}

static inline int to_err_ternary(const void *ptr)
{
	return (!ptr || is_err(ptr)) ? -12 : 0;
}

static void valid_to_err_ternary_lt0(void)
{
	void *p = get_locked();
	if (to_err_ternary(p) < 0)
		return;
	data1 = 1;
	unlock(&mu1);
}

static inline int same_two_args(int a, int b) { return a == 1 && b == 1; }
static void valid_multi_param_same_var(void)
{
	int r = trylock_one(&mu1);
	if (same_two_args(r, r)) {
		data1 = 1;
		unlock(&mu1);
	}
}

static inline int self_rec_helper(int x) { return x > 0 ? 1 : self_rec_helper(x); }
static void test_self_rec_helper(void)
{
	int r = trylock_one(&mu1);
	if (self_rec_helper(r)) {
		data1 = 1;
		unlock(&mu1);
	}
}

/* === Wave 6B: Callee-side trylock verifier === */

/* 9: PHI unmat_def self-reassignment & derived variables */
static int phi_self_reassign_leak(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int r;
	if (c)
		r = trylock(&mu1);
	else
		r = trylock(&mu1);
	r = r + 1;
	return 0;
}

static int phi_derived_valid(int c) __attribute__((try_acquire_capability(0, mu1)))
{
	int r;
	if (c)
		r = trylock(&mu1);
	else
		r = 0;
	int s = !r;
	return s;
}

/* 10-11: __builtin_expect 2nd arg & VLA cast size */
static int leak_expect_arg2(void) __attribute__((try_acquire_capability(1, mu1)))
{
	return __builtin_expect(0, trylock(&mu1));
}

static int leak_vla_cast(void) __attribute__((try_acquire_capability(1, mu1)))
{
	return (int)(long)(int (*)[trylock(&mu1) + 1])0;
}

/* 12: post-trylock local pointer rebind */
static int seq_wrong_ctx_leak(void) __attribute__((try_acquire_capability(1, mu1)))
{
	struct Mutex *mp = &mu2;
	return (trylock_b(mp) & 1) ? (mp = &mu1, 1) : ({ return 0; 0; });
}

static int seq_wrong_ctx_valid(void) __attribute__((try_acquire_capability(1, mu1)))
{
	struct Mutex *mp = &mu1;
	return (trylock_b(mp) & 1) ? (mp = &mu2, 1) : (mp = &mu2, 0);
}

/* 13: overlapping multi-attr callee */
static int callee_multi_overlap_missing_mu1(void)
	__attribute__((try_acquire_capability_range(1, 1, mu1)))
	__attribute__((try_acquire_capability_range(2, 2, mu1, mu2)))
{
	int r = multi_overlap();
	if (r >= 1 && r <= 2) {
		unlock(&mu1);
		if (r == 1) {
			lock(&mu1);
			return 1;
		}
		return r;
	}
	return 0;
}

static int callee_multi_overlap_ok(void)
	__attribute__((try_acquire_capability_range(1, 1, mu1)))
	__attribute__((try_acquire_capability_range(2, 2, mu1, mu2)))
{
	int r = multi_overlap();
	if (r >= 1 && r <= 2)
		return r;
	return 0;
}

static int callee_multi_overlap_reent_ok(void)
	__attribute__((try_acquire_capability_range(1, 1, rmu1)))
	__attribute__((try_acquire_capability_range(2, 2, rmu1, mu2)))
{
	int r = multi_overlap_reent();
	if (r >= 1 && r <= 2)
		return r;
	return 0;
}

/* 14: >8 overlapping exit specs must not fail open on spec 10 */
static int ten_specs_overflow(int x)
	__attribute__((try_acquire_capability_range(0, 127, m[0])))
	__attribute__((try_acquire_capability_range(64, 191, m[1])))
	__attribute__((try_acquire_capability_range(32, 95, m[2])))
	__attribute__((try_acquire_capability_range(16, 47, m[3])))
	__attribute__((try_acquire_capability_range(8, 23, m[4])))
	__attribute__((try_acquire_capability_range(4, 11, m[5])))
	__attribute__((try_acquire_capability_range(2, 5, m[6])))
	__attribute__((try_acquire_capability_range(1, 2, m[7])))
	__attribute__((try_acquire_capability_range(256, 511, m[8])))
	__attribute__((try_acquire_capability_range(0, 0, m[9])))
{
	return x;
}

/* 15: overflowed pure join with assert_capability before lock() */
static int overflowed_assert_then_lock(int k) __attribute__((try_acquire_capability(0, mu1)))
{
	switch (k) {
	case 0: assert_m(&mu1); assert_m(&pm[0]); break;
	case 1: lock(&mu1); assert_m(&pm[1]); break;
	case 2: assert_m(&pm[2]); break;
	case 3: assert_m(&pm[3]); break;
	case 4: assert_m(&pm[4]); break;
	case 5: assert_m(&pm[5]); break;
	case 6: assert_m(&pm[6]); break;
	case 7: assert_m(&pm[7]); break;
	case 8: assert_m(&pm[8]); break;
	case 9: assert_m(&pm[9]); break;
	case 10: assert_m(&pm[10]); break;
	case 11: assert_m(&pm[11]); break;
	case 12: assert_m(&pm[12]); break;
	case 13: assert_m(&pm[13]); break;
	case 14: assert_m(&pm[14]); break;
	case 15: assert_m(&pm[15]); break;
	case 16: assert_m(&pm[16]); break;
	case 17: assert_m(&pm[17]); break;
	case 18: assert_m(&pm[18]); break;
	case 19: assert_m(&pm[19]); break;
	case 20: assert_m(&pm[20]); break;
	case 21: assert_m(&pm[21]); break;
	case 22: assert_m(&pm[22]); break;
	case 23: assert_m(&pm[23]); break;
	case 24: assert_m(&pm[24]); break;
	case 25: assert_m(&pm[25]); break;
	case 26: assert_m(&pm[26]); break;
	case 27: assert_m(&pm[27]); break;
	case 28: assert_m(&pm[28]); break;
	case 29: assert_m(&pm[29]); break;
	case 30: assert_m(&pm[30]); break;
	case 31: assert_m(&pm[31]); break;
	case 32: assert_m(&pm[32]); break;
	default: break;
	}
	return 1;
}

/* 16: _Bool compound assignment wrapping */
static int bool_u32_wrap(void) __attribute__((try_acquire_capability(1, mu1)))
{
	_Bool ok = 1;
	ok += 0xffffffffU;
	if (!ok)
		return 1;
	return 0;
}

/* 17: labeled statement expressions */
static int *labeled_se_ret_ptr(void) __attribute__((try_acquire_capability(1, mu2)))
{
	lock(&mu2);
	return ({ goto out; out: &data1; });
}

static int labeled_se_ret_0(void) __attribute__((try_acquire_capability(1, mu1)))
{
	return ({ goto L; L: 0; });
}

static int labeled_se_ret_trylock(void) __attribute__((try_acquire_capability(1, mu1)))
{
	return ({ goto L2; L2: trylock(&mu1); });
}

/* 18: discarded non-volatile derefs */
static int *void_deref_leak(int *p) __attribute__((try_acquire_capability(1, mu1)))
{
	(void)*p;
	lock(&mu1);
	return p;
}

struct S { int x; };
static struct S *void_arrow_leak(struct S *p) __attribute__((try_acquire_capability(1, mu1)))
{
	(void)p->x;
	lock(&mu1);
	return p;
}

/* 19: correlated infeasible bundle join & split retry loops */
static int correlated_infeasible_join(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int ok, x;
	if (c) {
		lock(&mu1);
		ok = 1;
		x = 0;
	} else {
		ok = 0;
		x = 1;
	}
	if (ok + x == 2) {
		data1 = 1;
		return 1;
	}
	return ok;
}

static int split_retry_loop_ok(int n) __attribute__((try_acquire_capability(1, mu1)))
{
	for (int i = 0; i < n; i++) {
		void *p = get_locked();
		if (!p)
			continue;
		if (is_err(p))
			continue;
		unlock(&mu1);
	}
	return 0;
}

static int split_retry_loop_bug(int n) __attribute__((try_acquire_capability(1, mu1)))
{
	for (int i = 0; i < n; i++) {
		void *p = get_locked();
		if (!p)
			continue;
		if (is_err(p))
			return 0;
	}
	return 0;
}

/*
 * check-name: thread-safety-trylock-regress
 * check-command: sparse -Wno-decl -Wno-vla -Wthread-safety -Wthread-safety-beta -Wthread-safety-pointer $file
 *
 * check-error-start
thread-safety-trylock-regress.c:53:13: warning: mutex 'mu1' is not held on every path through here
thread-safety-trylock-regress.c:50:32: note: mutex acquired here
thread-safety-trylock-regress.c:54:17: warning: writing variable 'data1' requires holding mutex 'mu1' exclusively
thread-safety-trylock-regress.c:55:23: warning: releasing mutex 'mu1' that was not held
thread-safety-trylock-regress.c:68:13: warning: mutex 'mu1' is not held on every path through here
thread-safety-trylock-regress.c:65:29: note: mutex acquired here
thread-safety-trylock-regress.c:69:26: warning: releasing mutex 'mu1' that was not held
thread-safety-trylock-regress.c:79:13: warning: mutex 'rmu1' is not held on every path through here
thread-safety-trylock-regress.c:74:25: note: mutex acquired here
thread-safety-trylock-regress.c:86:30: warning: acquiring mutex 'mu1' that is already held
thread-safety-trylock-regress.c:90:21: note: mutex acquired here
thread-safety-trylock-regress.c:112:25: warning: writing variable 'data1' requires holding mutex 'mu1' exclusively
thread-safety-trylock-regress.c:125:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock-regress.c:121:57: note: mutex acquired here
thread-safety-trylock-regress.c:134:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock-regress.c:130:57: note: mutex acquired here
thread-safety-trylock-regress.c:143:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock-regress.c:139:56: note: mutex acquired here
thread-safety-trylock-regress.c:153:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock-regress.c:152:13: note: mutex acquired here
thread-safety-trylock-regress.c:169:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock-regress.c:165:45: note: mutex acquired here
thread-safety-trylock-regress.c:179:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock-regress.c:175:59: note: mutex acquired here
thread-safety-trylock-regress.c:188:17: warning: writing variable 'data1' requires holding mutex 'mu1' exclusively
thread-safety-trylock-regress.c:189:23: warning: releasing mutex 'mu1' that was not held
thread-safety-trylock-regress.c:198:17: warning: writing variable 'data1' requires holding mutex 'mu1' exclusively
thread-safety-trylock-regress.c:199:23: warning: releasing mutex 'mu1' that was not held
thread-safety-trylock-regress.c:241:25: warning: writing variable 'data1' requires holding mutex 'mu1' exclusively
thread-safety-trylock-regress.c:242:31: warning: releasing mutex 'mu1' that was not held
thread-safety-trylock-regress.c:308:17: warning: writing variable 'data1' requires holding mutex 'mu1' exclusively
thread-safety-trylock-regress.c:309:23: warning: releasing mutex 'mu1' that was not held
thread-safety-trylock-regress.c:324:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock-regress.c:320:28: note: mutex acquired here
thread-safety-trylock-regress.c:341:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock-regress.c:341:43: note: mutex acquired here
thread-safety-trylock-regress.c:346:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock-regress.c:346:43: note: mutex acquired here
thread-safety-trylock-regress.c:353:9: warning: mutex 'mu2' is still held at the end of function
thread-safety-trylock-regress.c:353:26: note: mutex acquired here
thread-safety-trylock-regress.c:353:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock-regress.c:350:52: note: mutex acquired here
thread-safety-trylock-regress.c:374:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock-regress.c:364:24: note: mutex acquired here
thread-safety-trylock-regress.c:412:9: warning: expecting mutex 'm[0]' to be held at the end of function
thread-safety-trylock-regress.c:401:24: note: mutex acquired here
thread-safety-trylock-regress.c:412:9: warning: expecting mutex 'm[1]' to be held at the end of function
thread-safety-trylock-regress.c:402:24: note: mutex acquired here
thread-safety-trylock-regress.c:412:9: warning: expecting mutex 'm[2]' to be held at the end of function
thread-safety-trylock-regress.c:403:24: note: mutex acquired here
thread-safety-trylock-regress.c:412:9: warning: expecting mutex 'm[3]' to be held at the end of function
thread-safety-trylock-regress.c:404:24: note: mutex acquired here
thread-safety-trylock-regress.c:412:9: warning: expecting mutex 'm[4]' to be held at the end of function
thread-safety-trylock-regress.c:405:24: note: mutex acquired here
thread-safety-trylock-regress.c:412:9: warning: expecting mutex 'm[5]' to be held at the end of function
thread-safety-trylock-regress.c:406:24: note: mutex acquired here
thread-safety-trylock-regress.c:412:9: warning: expecting mutex 'm[6]' to be held at the end of function
thread-safety-trylock-regress.c:407:24: note: mutex acquired here
thread-safety-trylock-regress.c:412:9: warning: expecting mutex 'm[7]' to be held at the end of function
thread-safety-trylock-regress.c:408:24: note: mutex acquired here
thread-safety-trylock-regress.c:412:9: warning: expecting mutex 'm[9]' to be held at the end of function
thread-safety-trylock-regress.c:410:24: note: mutex acquired here
thread-safety-trylock-regress.c:412:9: warning: expecting mutex 'm[8]' to be held at the end of function
thread-safety-trylock-regress.c:409:24: note: mutex acquired here
thread-safety-trylock-regress.c:454:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock-regress.c:420:21: note: mutex acquired here
thread-safety-trylock-regress.c:463:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock-regress.c:458:47: note: mutex acquired here
thread-safety-trylock-regress.c:471:35: warning: returning pointer to variable 'data1' requires holding mutex 'mu1' exclusively
thread-safety-trylock-regress.c:489:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock-regress.c:488:13: note: mutex acquired here
thread-safety-trylock-regress.c:497:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock-regress.c:496:13: note: mutex acquired here
thread-safety-trylock-regress.c:534:27: warning: expecting mutex 'mu1' to be held at start of each loop
thread-safety-trylock-regress.c:535:37: note: mutex acquired here
thread-safety-trylock-regress.c:534:33: warning: expecting mutex 'mu1' to be held at start of each loop
thread-safety-trylock-regress.c:535:37: note: mutex acquired here
 * check-error-end
 */
