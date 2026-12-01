/*
 * Regression tests for lockset analysis and caller-side trylock value tracking.
 */
struct __attribute__((capability("mutex"))) Mutex { int x; };

static struct Mutex m1, m2, arr[4];
static int g1 __attribute__((guarded_by(m1)));

void lock(struct Mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct Mutex *m) __attribute__((release_capability(m)));
int trylock_one(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));
int trylock_zero(struct Mutex *m) __attribute__((try_acquire_capability(0, m)));
int trylock_r(struct Mutex *m) __attribute__((try_acquire_capability_range(1, 2, m)));
void save_pp(struct Mutex **pp);
void clobber_1(void);
void clobber_2(void);
void clobber_const(const int *p);
void cl_acq(struct Mutex **pp) __attribute__((acquire_capability(*pp)));
void cl_assert(struct Mutex **pp) __attribute__((assert_capability(*pp)));

/* 1. __attribute__((cleanup(fn))) invalidates cleaned-up pointer for acquire/assert */
static void test_cleanup_acq_reassigned(void)
{
	{
		struct Mutex *p __attribute__((cleanup(cl_acq))) = &m1;
		save_pp(&p);
		p = &m1;
	}
	unlock(&m1);
}

static void test_cleanup_assert(void)
{
	{
		struct Mutex *p __attribute__((cleanup(cl_assert))) = &m1;
		(void)p;
	}
	g1 = 1;
}

/* 2. Function-pointer and block-scope extern capability ops do not clobber escaped alias */
struct LockOps {
	void (*lock)(struct Mutex *m) __attribute__((acquire_capability(m)));
	void (*unlock)(struct Mutex *m) __attribute__((release_capability(m)));
};

static void test_fnptr_cap_op_escaped(struct LockOps *ops)
{
	struct Mutex *p = &m1;
	save_pp(&p);
	ops->lock(p);
	ops->unlock(p);
}

static void test_block_extern_cap_op(void)
{
	extern void lock(struct Mutex *m);
	struct Mutex *p = &m1;
	save_pp(&p);
	lock(p);
	unlock(p);
}

/* 3. Unsigned vs signed relational operators stay distinct in SExprs */
static void test_unsigned_cmp_distinct(int x, int y)
{
	lock(&arr[(unsigned)x < (unsigned)y]);
	unlock(&arr[(int)x < (int)y]);
}

/* 4. Symmetric clobber join in vmap_intersect_ctxs() */
static void test_clobber_order_a(int c)
{
	int r;
	struct Mutex *p = &m1;
	save_pp(&p);
	p = &m1;
	if (c) {
		clobber_1();
		r = trylock_one(p);
	} else {
		clobber_2();
		r = 0;
	}
	if (r)
		unlock(p);
}

static void test_clobber_order_b(int c)
{
	int r;
	struct Mutex *p = &m1;
	save_pp(&p);
	p = &m1;
	if (c) {
		clobber_2();
		r = 0;
	} else {
		clobber_1();
		r = trylock_one(p);
	}
	if (r)
		unlock(p);
}

/* 5. ts_vmap_clear_def_if_set() uses fresh opaque def rather than param def 0 */
static inline int id_int(int x) { return x; }
static void test_clear_def_no_collision(struct Mutex *p)
{
	struct Mutex *orig_p = p;
	p = &m1;
	if (id_int(trylock_one(p) && ((p = &m2), 1)))
		unlock(orig_p);
}

/* 6. Folded null-pointer comparisons preserve orig_base/orig_index provenance */
typedef __typeof__((void *)0) null_t;

static inline int h_null_mod_rhs(int x)
{
	(void)((void *)0 == (null_t)(x = 0, (void *)0));
	return x;
}

static inline int h_null_mod_lhs(int x)
{
	(void)((null_t)(x = 0, (void *)0) == (void *)0);
	return x;
}

static inline int h_null_early_ret(int x)
{
	(void)((void *)0 == (null_t)({ return 0; (void *)0; }));
	return x;
}

static inline int h_null_unlock(int x)
{
	(void)((void *)0 == (null_t)(unlock(&m1), (void *)0));
	return x;
}

static void test_folded_null_provenance(void)
{
	int r = trylock_zero(&m1);
	if (h_null_mod_rhs(r) == 0) {
		g1 = 1;
		unlock(&m1);
	}
	r = trylock_zero(&m1);
	if (h_null_mod_lhs(r) == 0) {
		g1 = 1;
		unlock(&m1);
	}
	r = trylock_zero(&m1);
	if (h_null_early_ret(r) == 0) {
		g1 = 1;
		unlock(&m1);
	}
	r = trylock_zero(&m1);
	if (h_null_unlock(r) == 0) {
		g1 = 1;
		unlock(&m1);
	}
	r = trylock_zero(&m1);
	int *p = (void *)0;
	(void)((void *)0 == (null_t)(p = &r, (void *)0));
	*p = 0;
	if (r == 0) {
		g1 = 1;
		unlock(&m1);
	}
}

/* 7. downstream_refines_trylock_call() must not defer on partial/unrelated checks */
static void test_sc_defer_unrelated(void)
{
	int r = trylock_r(&m1);
	if (r <= 1 || r == 2) {
	}
	if (r == 999) {
	}
}

static void test_sc_defer_partial(void)
{
	int r = trylock_r(&m1);
	if (r <= 1 || r == 2) {
		if (r == 1)
			unlock(&m1);
	}
}

static void test_sc_defer_valid(void)
{
	int r = trylock_r(&m1);
	if (r <= 1 || r == 2) {
		if (r >= 1)
			unlock(&m1);
	}
}

/* 8. ts_extract_pure_stmt_expr() rejects const-pointer address escape */
static inline int sneaky_inline_se(int x)
{
	return ({ int t = x; clobber_const(&t); t; });
}

static void test_sneaky_inline_se(void)
{
	int r = trylock_zero(&m1);
	if (sneaky_inline_se(r) == 0) {
		g1 = 1;
		unlock(&m1);
	}
}

/* 9. Conditional pending unlock tracks must_consumed separately from may_consumed */
static void test_pending_consumed_join_leak(int cond)
{
	int r = trylock_zero(&m1);
	if (cond) {
		if (r == 0)
			unlock(&m1);
	}
	if (r == 0) {
	}
}

static void test_pending_consumed_join_double_unlock(int cond)
{
	int r = trylock_zero(&m1);
	if (cond) {
		if (r == 0)
			unlock(&m1);
	}
	if (r == 0)
		unlock(&m1);
}

static void test_pending_consumed_join_valid(int cond)
{
	int r = trylock_zero(&m1);
	if (cond) {
		if (r == 0)
			unlock(&m1);
	} else {
		if (r == 0)
			unlock(&m1);
	}
	if (r == 0) {
	}
}

/*
 * check-name: thread-safety-review-regress4
 * check-command: sparse -Wno-decl -Wthread-safety -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-review-regress4.c:29:15: warning: releasing mutex 'm1' that was not held
thread-safety-review-regress4.c:30:1: warning: mutex 'p' is still held at the end of function
thread-safety-review-regress4.c:25:30: note: mutex acquired here
thread-safety-review-regress4.c:38:9: warning: writing variable 'g1' requires holding mutex 'm1' exclusively
thread-safety-review-regress4.c:68:15: warning: releasing mutex 'arr[x < y]' that was not held
thread-safety-review-regress4.c:69:1: warning: mutex 'arr[x < y]' is still held at the end of function
thread-safety-review-regress4.c:67:13: note: mutex acquired here
thread-safety-review-regress4.c:86:23: warning: releasing mutex 'p' that was not held
thread-safety-review-regress4.c:103:23: warning: releasing mutex 'p' that was not held
thread-safety-review-regress4.c:112:35: warning: mutex 'p' is not held on every path through here
thread-safety-review-regress4.c:112:31: note: mutex acquired here
thread-safety-review-regress4.c:113:23: warning: releasing mutex 'p' that was not held
thread-safety-review-regress4.c:114:1: warning: mutex 'p' is not held on every path through here
thread-safety-review-regress4.c:112:31: note: mutex acquired here
thread-safety-review-regress4.c:147:17: warning: writing variable 'g1' requires holding mutex 'm1' exclusively
thread-safety-review-regress4.c:148:23: warning: releasing mutex 'm1' that was not held
thread-safety-review-regress4.c:152:17: warning: writing variable 'g1' requires holding mutex 'm1' exclusively
thread-safety-review-regress4.c:153:23: warning: releasing mutex 'm1' that was not held
thread-safety-review-regress4.c:157:17: warning: writing variable 'g1' requires holding mutex 'm1' exclusively
thread-safety-review-regress4.c:158:23: warning: releasing mutex 'm1' that was not held
thread-safety-review-regress4.c:162:17: warning: writing variable 'g1' requires holding mutex 'm1' exclusively
thread-safety-review-regress4.c:163:23: warning: releasing mutex 'm1' that was not held
thread-safety-review-regress4.c:170:17: warning: writing variable 'g1' requires holding mutex 'm1' exclusively
thread-safety-review-regress4.c:171:23: warning: releasing mutex 'm1' that was not held
thread-safety-review-regress4.c:181:13: warning: mutex 'm1' is not held on every path through here
thread-safety-review-regress4.c:178:26: note: mutex acquired here
thread-safety-review-regress4.c:188:31: warning: mutex 'm1' is not held on every path through here
thread-safety-review-regress4.c:187:26: note: mutex acquired here
thread-safety-review-regress4.c:213:17: warning: writing variable 'g1' requires holding mutex 'm1' exclusively
thread-safety-review-regress4.c:214:23: warning: releasing mutex 'm1' that was not held
thread-safety-review-regress4.c:228:1: warning: mutex 'm1' is still held at the end of function
thread-safety-review-regress4.c:221:29: note: mutex acquired here
thread-safety-review-regress4.c:238:23: warning: releasing mutex 'm1' that was not held
thread-safety-review-regress4.c:139:44: warning: releasing mutex 'm1' that was not held
 * check-error-end
 */
