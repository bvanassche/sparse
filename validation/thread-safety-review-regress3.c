struct __attribute__((capability("mutex"))) mutex {
	int x;
};

struct __attribute__((capability("mutex"), reentrant_capability)) rmutex {
	int x;
};

static struct mutex mu1, mu2;
static struct rmutex rmu2;
static struct rmutex rmu1 __attribute__((acquired_before(rmu2)));
static int data __attribute__((guarded_by(mu1)));

void lock(struct mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct mutex *m) __attribute__((release_capability(m)));
int trylock(struct mutex *m) __attribute__((try_acquire_capability(1, m)));
int trylock_neg1(struct mutex *m) __attribute__((try_acquire_capability(-1, m)));
int trylock_12(struct mutex *m) __attribute__((try_acquire_capability_range(1, 2, m)));

void rlock(struct rmutex *m) __attribute__((acquire_capability(m)));
void runlock(struct rmutex *m) __attribute__((release_capability(m)));
int rtrylock(struct rmutex *m) __attribute__((try_acquire_capability(1, m)));

/* 1. New capability typedef must not inherit reentrant_capability from base */
typedef int __attribute__((capability("mutex"), reentrant_capability)) r1_t;
typedef r1_t __attribute__((capability("role"))) r2_t;
static r2_t r2_lock;
void lock_r2(r2_t *r) __attribute__((acquire_capability(r)));
void unlock_r2(r2_t *r) __attribute__((release_capability(r)));

void test_r2_non_reentrant(void)
{
	lock_r2(&r2_lock);
	lock_r2(&r2_lock);
	unlock_r2(&r2_lock);
	unlock_r2(&r2_lock);
}

/* 2. Re-acquiring held reentrant lock must not trigger acquired_before FP */
void test_reentrant_acquired_before_ok(void)
{
	rlock(&rmu1);
	rlock(&rmu2);
	rlock(&rmu1);
	runlock(&rmu1);
	runlock(&rmu2);
	runlock(&rmu1);
}

/* 3. Escaped pointer SSA def_ids: param, opaque, second clobber, (*pp)++ */
static struct mutex **g_pp;
void escape_pp(struct mutex **pp);
void mutate_world(void);

void test_param_escaped(struct mutex *p)
{
	g_pp = &p;
	lock(p);
	mutate_world();
	unlock(p);
}

void test_opaque_escaped(void)
{
	struct mutex *p = &mu1;
	escape_pp(&p);
	lock(p);
	mutate_world();
	unlock(p);
}

void test_second_clobber(void)
{
	struct mutex *p = &mu1;
	g_pp = &p;
	mutate_world();
	lock(p);
	mutate_world();
	unlock(p);
}

void test_indirect_inc(void)
{
	struct mutex *p = &mu1;
	struct mutex **pp = &p;
	*pp = &mu2;
	lock(p);
	(*pp)++;
	unlock(p);
}

/* 4. mark_all_stmt_locals() depth-overflow fallback must stay linear */
struct node {
	struct node *next;
	int v;
};

#define NEST8(x) { { { { { { { { x } } } } } } } }
#define NEST64(x) NEST8(NEST8(x))
#define NEST512(x) NEST64(NEST8(x))

int test_deep_fallback(struct node *p)
{
	int r = trylock(&mu1);
	int sum = 0;
	NEST512(
		sum = p->next->next->next->next->next->next->next->next
		       ->next->next->next->next->next->next->next->next
		       ->next->next->next->next->next->next->next->next
		       ->next->next->v;
	);
	if (r)
		unlock(&mu1);
	return sum;
}

/* 5. double return escape, mutable sibling out-param, inline &param */
double sneak_dbl(const int *p);
void leak_const_ptr(const int *p, int **out);
void clobber_const(const int *p);

static inline int sneaky_inline(int x)
{
	clobber_const(&x);
	return x;
}

void test_caller_escapes(void)
{
	int r1 = trylock(&mu1);
	int *q1 = (int *)0;
	double d = sneak_dbl(&r1);
	__builtin_memcpy(&q1, &d, sizeof(q1));
	*q1 = 1;
	if (r1) {
		data = 1;
		unlock(&mu1);
	}

	int r2 = trylock(&mu1);
	int *q2 = (int *)0;
	leak_const_ptr(&r2, &q2);
	*q2 = 1;
	if (r2) {
		data = 2;
		unlock(&mu1);
	}

	int r3 = trylock(&mu1);
	if (sneaky_inline(r3)) {
		data = 3;
		unlock(&mu1);
	}
}

/* 6. Premature unlock before first if (r), vs outer reentrant lock OK */
void test_unlock_before_first_if(void)
{
	int r = trylock(&mu1);
	unlock(&mu1);
	if (r) {
		data = 1;
		unlock(&mu1);
	}
}

void test_reentrant_outer_unlock_ok(void)
{
	rlock(&rmu1);
	int r = rtrylock(&rmu1);
	runlock(&rmu1);
	if (r)
		runlock(&rmu1);
}

/* 7. Mixed-LHS short-circuit without downstream refinement catches leak */
void test_mixed_lhs_leak(void)
{
	int r = trylock_12(&mu1);
	if ((r >= 0 && r <= 1) || r == 2) {
	}
}

/* 8. Signed float literals, (_Bool)+Inf, constexpr double, DAG, builtins, "hello"[0] */
constexpr double cd_val = 1.5;
constexpr double d0 = 1.0;
constexpr double d1 = d0 + d0;
constexpr double d2 = d1 + d1;
constexpr double d3 = d2 + d2;
constexpr double d4 = d3 + d3;
constexpr double d5 = d4 + d4;
constexpr double d6 = d5 + d5;
constexpr double d7 = d6 + d6;
constexpr double d8 = d7 + d7;
constexpr double d9 = d8 + d8;
constexpr double d10 = d9 + d9;

int ice_neg_float(void) __attribute__((try_acquire_capability((int)-1.5, mu1)));
int ice_pos_float(void) __attribute__((try_acquire_capability((int)+1.5, mu1)));
int ice_bool_inf(void) __attribute__((try_acquire_capability((_Bool)1e5000L, mu1)));
int ice_cd(void) __attribute__((try_acquire_capability((int)cd_val, mu1)));
int ice_dag(void) __attribute__((try_acquire_capability_range(1, __builtin_constant_p(d10), mu1)));
int ice_bswap(void) __attribute__((try_acquire_capability(0 && __builtin_bswap32(1 / 0), mu1)));
int ice_expect(void) __attribute__((try_acquire_capability(0 && __builtin_expect(1 / 0, 0), mu1)));
int ice_str_idx(void) __attribute__((try_acquire_capability_range(1, __builtin_constant_p("hello"[0]), mu1)));

void test_signed_float_cfg_ok(void)
{
	if (-1.5)
		lock(&mu1);
	unlock(&mu1);

	if ((int)-1.5)
		lock(&mu1);
	unlock(&mu1);

	switch (trylock_neg1(&mu1)) {
	case (int)-1.5:
		unlock(&mu1);
		break;
	}

	switch (trylock(&mu1)) {
	case (int)+1.5:
		unlock(&mu1);
		break;
	}

	(void)(-1.5 ?: (lock(&mu1), 0));
}

/*
 * check-name: thread-safety-review-regress3
 * check-command: sparse -std=gnu23 -Wno-decl -Wthread-safety -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-review-regress3.c:17:50: warning: 'try_acquire_capability' attribute success value -1 is treated as 'true'
thread-safety-review-regress3.c:198:40: warning: 'try_acquire_capability' attribute success value -1 is treated as 'true'
thread-safety-review-regress3.c:34:16: warning: acquiring role 'r2_lock' that is already held
thread-safety-review-regress3.c:33:16: note: role acquired here
thread-safety-review-regress3.c:36:18: warning: releasing role 'r2_lock' that was not held
thread-safety-review-regress3.c:35:18: note: role released here
thread-safety-review-regress3.c:60:15: warning: releasing mutex 'p' that was not held
thread-safety-review-regress3.c:61:1: warning: mutex 'p' is still held at the end of function
thread-safety-review-regress3.c:58:13: note: mutex acquired here
thread-safety-review-regress3.c:69:15: warning: releasing mutex 'p' that was not held
thread-safety-review-regress3.c:70:1: warning: mutex 'p' is still held at the end of function
thread-safety-review-regress3.c:67:13: note: mutex acquired here
thread-safety-review-regress3.c:79:15: warning: releasing mutex 'p' that was not held
thread-safety-review-regress3.c:80:1: warning: mutex 'p' is still held at the end of function
thread-safety-review-regress3.c:77:13: note: mutex acquired here
thread-safety-review-regress3.c:89:15: warning: releasing mutex 'p' that was not held
thread-safety-review-regress3.c:90:1: warning: mutex 'p' is still held at the end of function
thread-safety-review-regress3.c:87:13: note: mutex acquired here
thread-safety-review-regress3.c:136:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-review-regress3.c:137:23: warning: releasing mutex 'mu1' that was not held
thread-safety-review-regress3.c:145:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-review-regress3.c:146:23: warning: releasing mutex 'mu1' that was not held
thread-safety-review-regress3.c:151:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-review-regress3.c:152:23: warning: releasing mutex 'mu1' that was not held
thread-safety-review-regress3.c:160:15: warning: releasing mutex 'mu1' that was not held
thread-safety-review-regress3.c:162:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-review-regress3.c:163:23: warning: releasing mutex 'mu1' that was not held
thread-safety-review-regress3.c:182:1: warning: mutex 'mu1' is not held on every path through here
thread-safety-review-regress3.c:179:27: note: mutex acquired here
 * check-error-end
 */
