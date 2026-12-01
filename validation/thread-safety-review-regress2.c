struct __attribute__((capability("mutex"))) Mutex { int x; };
struct __attribute__((capability("mutex"), reentrant_capability)) RMutex { int x; };

static struct Mutex mu1, mu2, m_arr[8];
static struct RMutex rmu1;
static int data1 __attribute__((guarded_by(mu1)));

void lock(struct Mutex *m) __attribute__((acquire_capability(m)));
void lock_sh(struct Mutex *m) __attribute__((acquire_shared_capability(m)));
void unlock(struct Mutex *m) __attribute__((release_capability(m)));
void rlock(struct RMutex *m) __attribute__((acquire_capability(m)));
void runlock(struct RMutex *m) __attribute__((release_capability(m)));
int trylock(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));
int trylock_zero(struct Mutex *m) __attribute__((try_acquire_capability(0, m)));
int trylock_r02(struct Mutex *m) __attribute__((try_acquire_capability_range(0, 2, m)));
int trylock_two(void) __attribute__((try_acquire_capability(0, mu1, mu2)));
int rtrylock(struct RMutex *m) __attribute__((try_acquire_capability(1, m)));
unsigned char try_always(struct Mutex *m)
	__attribute__((try_acquire_capability_range(0, 255, m)));
unsigned char rtry_always(struct RMutex *m)
	__attribute__((try_acquire_capability_range(0, 255, m)));
double ftrylock(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));
int ext_cond(void);
int get_err(void);

/* 1. Narrow constant switch promotion */
static void test_narrow_const_switch(void)
{
	switch ((signed char)-1) {
	case -1:
		data1 = 1;
		break;
	default:
		break;
	}
	switch ((unsigned char)255) {
	case 255:
		data1 = 2;
		break;
	default:
		break;
	}
}

/* 2. Union offset-0 member disambiguation & explicit casts in capability attrs */
union UMu { struct Mutex a; struct Mutex b; };
static struct Mutex *id_mu(struct Mutex *m) __attribute__((lock_returned(m)));
static int u_conflict(union UMu *u)
	__attribute__((try_acquire_capability(1, id_mu(&u->a))))
	__attribute__((try_acquire_capability(0, id_mu(&u->b))));
extern int g_cast_dup __attribute__((guarded_by((struct Mutex *)(void *)&mu1)));
extern int g_cast_dup __attribute__((guarded_by(&mu1)));

static void test_cast_dup_and_cond_cap(int c)
{
	(void)u_conflict;
	g_cast_dup = 1;
	struct Mutex *m = c ? &mu1 : &mu2;
	(void)m;
}

/* 3. C23 [[clang::...]] in type positions and enum : _Bool range bounds */
static int *[[clang::guarded_by(mu1)]] c23_ptr_type_pos;
static int c23_arr_type_pos[4][[clang::guarded_by(mu1)]];
enum BoolEnum : _Bool { BE_FALSE = 0, BE_TRUE = 1 };
static int c23_enum_bool_range(void)
	__attribute__((try_acquire_capability_range(BE_FALSE, BE_TRUE, mu1)));

/* 4. _Bool cast, ptr-sub, and 128-bit literal SExpr provenance */
static void test_sexpr_provenance(int i, int *p1, int *p2)
{
	lock(&m_arr[(_Bool)i]);
	unlock(&m_arr[i != 0]);

	lock(&m_arr[p1 - p2]);
	unlock(&m_arr[p1 - p2]);

	lock(&m_arr[0]);
	unlock(&m_arr[(unsigned __int128)1 << 64]);
}

/* 5. Escaped pointer alias via indirect init_and_lock(pp) and *pp after reassignment */
void init_and_lock(struct Mutex **out) __attribute__((acquire_capability(*out)));
static void test_escaped_alias(void)
{
	struct Mutex *p = &mu1;
	struct Mutex **pp = &p;
	init_and_lock(pp);
	unlock(p);

	struct Mutex *q = &mu1;
	struct Mutex **qp = &q;
	q = &mu2;
	lock(*qp);
	unlock(&mu2);
}

/* 6. Pointer-width integer return can alias const-pointer argument */
typedef __SIZE_TYPE__ my_uintptr_t;
my_uintptr_t sneak_ptr(const int *p);
static int test_uintptr_escape(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	int *q = (int *)sneak_ptr(&r);
	*q = 0;
	return r;
}

/* 7. Multi-cap partial unlock, partial-acq & loop-header double-lock, 2-backedge loop */
static void test_caller_multicap_ok(void)
{
	int r = trylock_two();
	if (r == 0)
		unlock(&mu1);
	if (r == 0)
		unlock(&mu2);
}

static void test_caller_partial_acq_loop(void)
{
	int r2 = trylock_r02(&mu1);
	if (r2 == 0) {
		/* mu1 acquired on {0} */
	} else {
		lock(&mu1);
	}
	while (ext_cond()) {
		if (r2 == 1)
			data1 = 3;
	}
	unlock(&mu1);
}

static void test_caller_two_backedges(void)
{
	int r3 = trylock_r02(&mu1);
	while (ext_cond()) {
		if (r3 == 0) {
			unlock(&mu1);
			continue;
		}
		if (r3 == 1) {
			unlock(&mu1);
			continue;
		}
	}
}

/* 8. __builtin_expect sibling side effect, __builtin_constant_p strict ICE, ordered bool cmp */
static void test_expect_and_ordered_bool(void)
{
	int r = trylock(&mu1);
	if (__builtin_expect(r, (r = 0, 1)))
		unlock(&mu1);

	int r2 = trylock_zero(&mu1);
	if ((r2 == 0) > 0)
		unlock(&mu1);
	int r3 = trylock_zero(&mu1);
	if (0 < (r3 == 0))
		unlock(&mu1);
}

static int test_bcp_const_var(void) __attribute__((try_acquire_capability(1, mu1)))
{
	const int k = 1;
	if (__builtin_constant_p(k))
		return 0;
	return 1;
}

/* 9. &arr[idx] non-null monotonicity with unknown signed idx */
static int test_arr_idx_signed(int idx) __attribute__((try_acquire_capability(1, mu1)))
{
	int arr[4];
	if (&arr[idx] == (void *)0)
		return 1;
	lock(&mu1);
	return 1;
}

/* 10. Non-pure join FN & FP (direct, alias, switch, inner scope) */
static int test_nonpure_fn(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	if (r)
		unlock(&mu1);
	lock(&mu2);
	unlock(&mu2);
	return r;
}

static int test_nonpure_fp_ok(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	if (r)
		unlock(&mu1);
	lock(&mu2);
	unlock(&mu2);
	return r ? 0 : 0;
}

static int test_nonpure_scoped_fn(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int s;
	{
		int r = trylock(&mu1);
		s = r;
		if (r)
			unlock(&mu1);
	}
	lock(&mu2);
	unlock(&mu2);
	return s;
}

/* 11. Float/double conditions and discarded/unused float trylock calls */
static int test_float_cond_and_trylock(double d) __attribute__((try_acquire_capability(1, mu1)))
{
	int x = d ? 0 : trylock(&mu1);
	(void)x;
	(void)ftrylock(&mu2);
	return 0;
}

/* 12. Same-pos macro and loop double acquisitions */
#define MACRO_DBL(m) (try_always(m), try_always(m), 1)
static int test_macro_double_acq(void) __attribute__((try_acquire_capability(1, mu1)))
{
	return MACRO_DBL(&mu1);
}

static int test_loop_discarded_reent(void) __attribute__((try_acquire_capability(1, rmu1)))
{
	for (int i = 0; i < 2; i++)
		(void)rtry_always(&rmu1);
	return 1;
}

/* 13. Conservative may_only fallback when cap is already held */
static int test_exhaust_reent_already_held(void) __attribute__((try_acquire_capability(1, rmu1)))
{
	rlock(&rmu1);
	int r = rtrylock(&rmu1)
		+ trylock(&m_arr[0]) + trylock(&m_arr[1]) + trylock(&m_arr[2])
		+ trylock(&m_arr[3]) + trylock(&m_arr[4]) + trylock(&m_arr[5])
		+ trylock(&m_arr[6]);
	(void)r;
	return 1;
}

/* 14. Promoted bitwise _Bool (SYM_FOULED) and >32-bit bitfield _Bool += */
#define __force __attribute__((force))
typedef _Bool __attribute__((bitwise)) bw_bool;
static int test_fouled_bool(void) __attribute__((try_acquire_capability(1, mu1)))
{
	bw_bool x = (__force bw_bool)0;
	if ((~x) < 0)
		return 1;
	lock(&mu1);
	return 1;
}

struct Bf40 { unsigned long long x : 40; };
static int test_bool_add_bf40(struct Bf40 *s) __attribute__((try_acquire_capability(1, mu1)))
{
	_Bool ok = 1;
	ok += (s->x = (1ULL << 40) - 1);
	if (ok)
		return 1;
	lock(&mu1);
	return 1;
}

/* 15. Cleanup unheld-release on failed trylock var and dead ternary */
static void cl_unlock_mu1(int *p) __attribute__((release_capability(mu1)))
{
	(void)p;
	unlock(&mu1);
}

static int test_cleanup_failed_and_dead(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	if (!r) {
		int x __attribute__((cleanup(cl_unlock_mu1))) = 0;
		return r;
	}
	if (c) {
		unlock(&mu1);
		int y __attribute__((cleanup(cl_unlock_mu1))) = 0;
		return 0 ? trylock(&mu1) : 0;
	}
	return r;
}

/* 16. Kernel IS_ERR_OR_NULL ternary and Elvis operator returns (no FP) */
#define MAX_ERRNO 4095
static inline long PTR_ERR(const void *p) { return (long)p; }
static inline _Bool IS_ERR(const void *p)
{
	return (unsigned long)p >= (unsigned long)-MAX_ERRNO;
}
static inline _Bool IS_ERR_OR_NULL(const void *p) { return !p || IS_ERR(p); }
struct Item *get_item_locked(void)
	__attribute__((try_acquire_capability_range(1, (unsigned long)-MAX_ERRNO - 1, mu1)));

static int test_kernel_is_err_or_null_ok(void) __attribute__((try_acquire_capability(0, mu1)))
{
	struct Item *it = get_item_locked();
	if (IS_ERR_OR_NULL(it))
		return it ? (int)PTR_ERR(it) : -12;
	return 0;
}

static int test_elvis_nontrylock_ok(void) __attribute__((try_acquire_capability(0, mu1)))
{
	int err = get_err();
	return err ?: -12;
}

/* 17. Discarded &&/|| with RHS unlock before non-pure block (no FP) */
static int test_discarded_logical_nonpure_ok(void) __attribute__((try_acquire_capability(1, mu1)))
{
	trylock(&mu1) && (unlock(&mu1), 1);
	!trylock(&mu1) || (unlock(&mu1), 1);
	lock(&mu2);
	unlock(&mu2);
	return 0;
}

/* 18. GNU statement expression inside || RHS preserving outer nr_sc_ops (no FP) */
static int test_stmt_expr_sc_ok(int a) __attribute__((try_acquire_capability(1, mu1)))
{
	return (a && (lock(&mu1), 1)) || ({ int t = (a = 1); (void)t; 0; });
}

/* 19. PHI ternary narrowed then overwritten (no FP) */
static int test_phi_ternary_overwrite_ok(int a, int c)
	__attribute__((try_acquire_capability(1, mu1)))
{
	int r = 0;
	if (a)
		r = trylock(&mu1);
	int s = (c ? r : 0);
	if (s) {
		s = 0;
		return 1;
	}
	return r;
}

/* 20. Aliased trylock variables (no FP) */
static int test_aliased_trylock_ok(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	int s = r;
	if (c) {
		if (r)
			return s;
		return 0;
	}
	if (s)
		return r;
	return 0;
}

/* 21. Wildcard and negative callees in check_callee_disjoint */
void req_wild(void) __attribute__((requires_capability("*")));
void req_not_mu1(void) __attribute__((requires_capability(!mu1)));
static int test_callee_disjoint_wild_neg(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	if (c) {
		lock(&mu1);
		req_not_mu1();
		return 1;
	}
	req_wild();
	return 0;
}

/*
 * check-name: thread-safety review regressions batch 2
 * check-command: sparse -std=c23 -Wno-decl -Wthread-safety -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-review-regress2.c:63:22: warning: 'guarded_by' attribute ignored
thread-safety-review-regress2.c:64:40: warning: 'guarded_by' attribute ignored
thread-safety-review-regress2.c:31:17: warning: writing variable 'data1' requires holding mutex 'mu1' exclusively
thread-safety-review-regress2.c:38:17: warning: writing variable 'data1' requires holding mutex 'mu1' exclusively
thread-safety-review-regress2.c:57:9: warning: writing variable 'g_cast_dup' requires holding mutex 'mu1' exclusively
thread-safety-review-regress2.c:57:9: warning: writing variable 'g_cast_dup' requires holding mutex 'mu1' exclusively
thread-safety-review-regress2.c:73:15: warning: releasing mutex 'm_arr[i != 0]' that was not held
thread-safety-review-regress2.c:79:15: warning: releasing mutex 'm_arr[1 << 64]' that was not held
thread-safety-review-regress2.c:80:1: warning: mutex 'm_arr[i]' is still held at the end of function
thread-safety-review-regress2.c:72:13: note: mutex acquired here
thread-safety-review-regress2.c:80:1: warning: mutex 'm_arr[0]' is still held at the end of function
thread-safety-review-regress2.c:78:13: note: mutex acquired here
thread-safety-review-regress2.c:106:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-review-regress2.c:103:24: note: mutex acquired here
thread-safety-review-regress2.c:106:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-review-regress2.c:101:53: note: mutex acquired here
thread-safety-review-regress2.c:121:29: warning: acquiring mutex 'mu1' that is already held
thread-safety-review-regress2.c:125:21: note: mutex acquired here
thread-safety-review-regress2.c:139:31: warning: releasing mutex 'mu1' that was not held
thread-safety-review-regress2.c:143:31: warning: releasing mutex 'mu1' that was not held
thread-safety-review-regress2.c:154:23: warning: releasing mutex 'mu1' that was not held
thread-safety-review-regress2.c:169:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-review-regress2.c:164:52: note: mutex acquired here
thread-safety-review-regress2.c:177:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-review-regress2.c:173:56: note: mutex acquired here
thread-safety-review-regress2.c:190:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-review-regress2.c:183:49: note: mutex acquired here
thread-safety-review-regress2.c:214:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-review-regress2.c:203:56: note: mutex acquired here
thread-safety-review-regress2.c:223:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-review-regress2.c:220:32: note: mutex acquired here
thread-safety-review-regress2.c:223:9: warning: mutex 'mu2' is still held at the end of function
thread-safety-review-regress2.c:222:23: note: mutex acquired here
thread-safety-review-regress2.c:230:16: warning: acquiring mutex 'mu1' that is already held
thread-safety-review-regress2.c:230:16: note: mutex acquired here
thread-safety-review-regress2.c:237:9: warning: mutex 'rmu1' is still held at the end of function
thread-safety-review-regress2.c:236:34: note: mutex acquired here
thread-safety-review-regress2.c:249:9: warning: mutex 'rmu1' is still held at the end of function
thread-safety-review-regress2.c:243:14: note: mutex acquired here
thread-safety-review-regress2.c:249:9: warning: mutex 'm_arr[6]' is still held at the end of function
thread-safety-review-regress2.c:247:26: note: mutex acquired here
thread-safety-review-regress2.c:249:9: warning: mutex 'm_arr[5]' is still held at the end of function
thread-safety-review-regress2.c:246:68: note: mutex acquired here
thread-safety-review-regress2.c:249:9: warning: mutex 'm_arr[4]' is still held at the end of function
thread-safety-review-regress2.c:246:47: note: mutex acquired here
thread-safety-review-regress2.c:249:9: warning: mutex 'm_arr[3]' is still held at the end of function
thread-safety-review-regress2.c:246:26: note: mutex acquired here
thread-safety-review-regress2.c:249:9: warning: mutex 'm_arr[2]' is still held at the end of function
thread-safety-review-regress2.c:245:68: note: mutex acquired here
thread-safety-review-regress2.c:249:9: warning: mutex 'm_arr[1]' is still held at the end of function
thread-safety-review-regress2.c:245:47: note: mutex acquired here
thread-safety-review-regress2.c:249:9: warning: mutex 'm_arr[0]' is still held at the end of function
thread-safety-review-regress2.c:245:26: note: mutex acquired here
thread-safety-review-regress2.c:259:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-review-regress2.c:255:50: note: mutex acquired here
thread-safety-review-regress2.c:270:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-review-regress2.c:265:62: note: mutex acquired here
thread-safety-review-regress2.c:286:21: warning: releasing mutex 'mu1' that was not held
thread-safety-review-regress2.c:291:21: warning: releasing mutex 'mu1' that was not held
thread-safety-review-regress2.c:290:23: note: mutex released here
thread-safety-review-regress2.c:375:28: warning: cannot call function 'req_not_mu1' while mutex 'mu1' is held
thread-safety-review-regress2.c:378:17: warning: calling function 'req_wild' requires holding wildcard '*' exclusively
 * check-error-end
 */
