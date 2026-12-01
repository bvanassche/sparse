/*
 * Regression tests for thread-safety core integration, attributes, ranges,
 * CFG lowering, and core analysis engine (Waves 3, 4, 5).
 */

struct __attribute__((capability("mutex"))) Mutex {};
struct Mutex mu1, mu2;
int data1 __attribute__((guarded_by(mu1)));
int data2 __attribute__((guarded_by(mu2)));
int *pt_data __attribute__((pt_guarded_by(mu1)));

void lock(struct Mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct Mutex *m) __attribute__((release_capability(m)));
int trylock(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));

/* 1. Guarded constexpr folded into (void *)0 and comparison */
static constexpr int g_zero __attribute__((guarded_by(mu1))) = 0;
static void test_guarded_constexpr(void)
{
	void *p = (void *)g_zero;
	int c = (g_zero == 0);
	(void)p; (void)c;
}

/* 2. Attribute validation: invalid cap arg kept like Clang, _Thread_local, lockable typedef,
 *    numeric param index on fn ptr */
int non_cap;
void bad_cap_arg(void) __attribute__((acquire_capability(non_cap, mu1)));
_Thread_local int tls_bad __attribute__((guarded_by(mu1)));
typedef struct Mutex bad_lockable_td __attribute__((lockable));
void (*bad_fnptr_idx)(struct Mutex *m) __attribute__((acquire_capability(1)));

static void test_bad_cap_not_appended(void)
{
	bad_cap_arg();
	data1 = 1;
	unlock(&mu1);
}

/* 3. Typedef redeclaration cap inheritance & C23 auto & array decay */
struct RawLock;
typedef struct RawLock td_lock_t;
typedef struct __attribute__((capability("mutex"))) RawLock { int v; } td_lock_t;
static td_lock_t td_mu_arr[2];
static void td_lock(td_lock_t *m) __attribute__((acquire_capability(m)));
static void td_unlock(td_lock_t *m) __attribute__((release_capability(m)));
static int td_data __attribute__((guarded_by(td_mu_arr[0])));

static void test_cap_inheritance(void)
{
	auto p = td_mu_arr;
	td_lock(&p[0]);
	td_data = 1;
	td_unlock(&td_mu_arr[0]);

	td_lock(p);
	td_unlock(td_mu_arr);
}

/* 4. __builtin_types_compatible_p & __builtin_dynamic_object_size */
static int test_builtins_range_and_uneval(void)
{
	int sz = __builtin_dynamic_object_size(&data1, 0);
	int tc = __builtin_types_compatible_p(int, int);
	return sz + tc;
}

/* 5. continue inside for-increment & computed goto *&&L */
static void test_cfg_targets_and_computed_goto(int n)
{
	for (int i = 0; i < n; i += ({ if (i == 2) continue; 1; })) {
		lock(&mu1);
		data1 = i;
		unlock(&mu1);
	}
	lock(&mu1);
	goto *&&done_lbl;
done_lbl:
	data1 = 3;
	unlock(&mu1);
}

/* 6. Flow-sensitive escape tracking: pre-escape alias preserved, post-escape clobbered */
static void take_const(struct Mutex *const *pp);
static void take_const_inner(const struct Mutex **pp);
static void take_mut(struct Mutex **pp);

static void test_flow_sensitive_escape(void)
{
	struct Mutex *m = &mu1;
	take_const(&m);
	lock(m);
	data1 = 1;
	unlock(&mu1);

	lock(m);
	take_mut(&m);
	unlock(m);
}

static void test_const_inner_escapes(void)
{
	struct Mutex *m = &mu1;
	take_const_inner((const struct Mutex **)&m);
	lock(m);
	data1 = 1;
	unlock(&mu1);
}

/* 7. Narrow signed constant sign-extension in SExpr */
struct Mutex mu_arr[4];
static void test_narrow_signed_sexpr(void)
{
	struct Mutex *base = &mu_arr[2];
	lock(&base[(signed char)-1]);
	unlock(&base[-1]);

	lock(&base[(signed char)-1]);
	unlock(&base[255]);
}

/* 8. Comma and ternary in check_access & ts_check_pt_access */
static void test_comma_ternary_access(int c)
{
	int v1 = (0, data1);
	int v2 = c ? data1 : data2;
	int v3 = *(c ? pt_data : pt_data);
	(void)v1; (void)v2; (void)v3;
}

/* 9. do-while continue must warn on lock mismatch */
static void test_dowhile_continue_mismatch(int c)
{
	do {
		if (c) {
			lock(&mu1);
			continue;
		}
	} while (c);
}

/* 10. Macro-shared trylock call positions (two distinct trylock calls on same line) */
#define TWO_TRYLOCKS(a, b) do { \
	if (trylock(&(a))) { data1 = 1; unlock(&(a)); } \
	if (trylock(&(b))) { data2 = 1; unlock(&(b)); } \
} while (0)

static void test_macro_same_pos_trylocks(void)
{
	TWO_TRYLOCKS(mu1, mu2);
}

/* 11. Universal lock "*" asymmetric matching */
static void req_univ(void) __attribute__((requires_capability("*")));
static void acq_univ(void) __attribute__((acquire_capability("*")));
static void rel_univ(void) __attribute__((release_capability("*")));
static void req_neg_mu1(void) __attribute__((requires_capability(!mu1)));

static void test_univ_req_not_satisfied_by_mu1(void)
{
	/* Holding mu1 must NOT satisfy requires("*") */
	lock(&mu1);
	req_univ();
	unlock(&mu1);
}

static void test_univ_held_not_neg_mu1(void)
{
	/* Holding "*" satisfies mu1, but must NOT satisfy !mu1 */
	acq_univ();
	data1 = 1;
	req_neg_mu1();
	rel_univ();
}

/* Forward-declared struct in guarded_by must not poison later sizeof() */
struct FwdMutex;
extern struct FwdMutex fwd_mu;
static int fwd_guarded __attribute__((guarded_by(&fwd_mu)));
struct FwdMutex { int a, b, c; };
static_assert(sizeof(fwd_mu) == 12);

/* Missing 3rd operand of conditional must not crash CFG builder */
static void test_missing_cond_false(int x)
{
	x ? 1 : ;
}

/* Constant switch, !__builtin_expect, and static const trylock comparisons */
static const int ts_const_one = 1;
static void ts_side_effect(void);
static inline int ts_lead_helper(int x) { ts_side_effect(); return x != 0; }
static int test_const_prune_and_helpers(void)
{
	char buf8[8];
	switch (sizeof(buf8)) {
	case 4: data1 = 1; break;
	case 8: break;
	}
	if (!__builtin_expect(!!(1), 1))
		data1 = 2;
	if (trylock(&mu1) == ts_const_one) {
		data1 = 3;
		unlock(&mu1);
	}
	if (ts_lead_helper(trylock(&mu1))) {
		data1 = 4;
		unlock(&mu1);
	}
	return fwd_guarded;
}

/* Retroactive guarded_by on a later redeclaration must not warn on earlier use */
extern int late_gb_var;
static int test_before_late_gb(void) { return late_gb_var; }
extern int late_gb_var __attribute__((guarded_by(&mu1)));
static int test_after_late_gb(void) { return late_gb_var; }

/* Function in scope inside its own lock_returned attribute */
extern struct Mutex *self_lr(int i) __attribute__((lock_returned(self_lr(i))));

static void use_all(void)
{
	test_guarded_constexpr();
	test_bad_cap_not_appended();
	test_cap_inheritance();
	(void)test_builtins_range_and_uneval();
	test_cfg_targets_and_computed_goto(1);
	test_flow_sensitive_escape();
	test_const_inner_escapes();
	test_narrow_signed_sexpr();
	test_comma_ternary_access(1);
	test_dowhile_continue_mismatch(1);
	test_macro_same_pos_trylocks();
	test_univ_req_not_satisfied_by_mu1();
	test_univ_held_not_neg_mu1();
	test_missing_cond_false(1);
	(void)test_const_prune_and_helpers();
	(void)test_before_late_gb();
	(void)test_after_late_gb();
}

/*
 * check-name: thread-safety-regress
 * check-command: sparse -std=c23 -Wno-decl -Wthread-safety -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-regress.c:28:39: warning: 'acquire_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-regress.c:29:42: warning: 'guarded_by' attribute only applies to non-static data members and global variables
thread-safety-regress.c:30:53: warning: 'lockable' attribute only applies to structs and unions
thread-safety-regress.c:31:55: warning: 'acquire_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-regress.c:20:27: warning: reading variable 'g_zero' requires holding mutex 'mu1'
thread-safety-regress.c:21:18: warning: reading variable 'g_zero' requires holding mutex 'mu1'
thread-safety-regress.c:38:1: warning: mutex 'non_cap' is still held at the end of function
thread-safety-regress.c:35:20: note: mutex acquired here
thread-safety-regress.c:98:15: warning: releasing mutex 'm' that was not held
thread-safety-regress.c:99:1: warning: mutex 'mu1' is still held at the end of function
thread-safety-regress.c:96:13: note: mutex acquired here
thread-safety-regress.c:106:9: warning: writing variable 'data1' requires holding mutex 'mu1' exclusively
thread-safety-regress.c:107:15: warning: releasing mutex 'mu1' that was not held
thread-safety-regress.c:108:1: warning: mutex 'm' is still held at the end of function
thread-safety-regress.c:105:13: note: mutex acquired here
thread-safety-regress.c:119:15: warning: releasing mutex 'mu_arr[2][255]' that was not held
thread-safety-regress.c:120:1: warning: mutex 'mu_arr[2][-1]' is still held at the end of function
thread-safety-regress.c:118:13: note: mutex acquired here
thread-safety-regress.c:125:22: warning: reading variable 'data1' requires holding mutex 'mu1'
thread-safety-regress.c:126:22: warning: reading variable 'data1' requires holding mutex 'mu1'
thread-safety-regress.c:126:30: warning: reading variable 'data2' requires holding mutex 'mu2'
thread-safety-regress.c:127:24: warning: reading the value pointed to by 'pt_data' requires holding mutex 'mu1'
thread-safety-regress.c:127:34: warning: reading the value pointed to by 'pt_data' requires holding mutex 'mu1'
thread-safety-regress.c:139:18: warning: mutex 'mu1' is not held on every path through here
thread-safety-regress.c:136:29: note: mutex acquired here
thread-safety-regress.c:163:17: warning: calling function 'req_univ' requires holding wildcard '*' exclusively
thread-safety-regress.c:172:20: warning: calling function 'req_neg_mu1' requires negative capability '!mu1'
thread-safety-regress.c:210:16: warning: reading variable 'fwd_guarded' requires holding mutex 'fwd_mu'
thread-safety-regress.c:217:46: warning: reading variable 'late_gb_var' requires holding mutex 'mu1'
 * check-error-end
 */
