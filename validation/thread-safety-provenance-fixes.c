struct __attribute__((capability("mutex"))) Mutex { int x; };
static struct Mutex m;
static void lock(struct Mutex *mu) __attribute__((acquire_capability(mu)));
static void unlock(struct Mutex *mu) __attribute__((release_capability(mu)));

/* E2: capability return type preserved when -Wthread-safety-analysis is off */
typedef int __attribute__((capability("mutex"))) cap_int_t;
cap_int_t e2_get_mu(void);
static typeof(e2_get_mu()) e2_g_mu;
void e2_req_fn(void) __attribute__((requires_capability(e2_g_mu)));

/* E3: speculative expansion clones when ts_in_attr_eval() is true alone */
struct E3S { int idx; struct Mutex m[2]; };
static constexpr struct E3S e3_s = { 0, { { 0 }, { 0 } } };
int e3_conflict(void)
	__attribute__((try_acquire_capability(1, e3_s.idx ? e3_s.m[0] : e3_s.m[1])));
int e3_conflict(void)
	__attribute__((try_acquire_capability(1, 0 ? e3_s.m[0] : e3_s.m[1])));

#pragma clang diagnostic warning "-Wthread-safety"

static int g_x __attribute__((guarded_by(m)));
static const int c_n __attribute__((guarded_by(m))) = 4;
static constexpr int guarded_ce __attribute__((guarded_by(m))) = 4;
static constexpr int ce_zero __attribute__((guarded_by(m))) = 0;
static constexpr typeof(nullptr) ce_np __attribute__((guarded_by(m))) = nullptr;

/* E2 inside function body */
static void test_e2_auto_type(void)
{
	__auto_type local_m = e2_get_mu();
	static int guarded __attribute__((guarded_by(local_m)));
	(void)guarded;
}

/* E3: stack-allocated tmp in check_constexpr_scalar_init must not dangle */
static void test_e3_constexpr_tmp(void)
{
	lock(&m);
	constexpr void *p = (void *)ce_zero;
	constexpr int i = ce_zero ? 1 : 2;
	constexpr double d = ce_zero + 1.0;
	(void)p;
	(void)i;
	(void)d;
	unlock(&m);
}

/* C3: __get_expression_value() must not mutate non-ICE VLA dimension ASTs */
static inline int get_n(void) __attribute__((requires_capability(m)))
{
	return 4;
}

static inline int lock_and_size(struct Mutex *mu, int k)
	__attribute__((acquire_capability(mu), no_thread_safety_analysis))
{
	return k + 1;
}

static void test_c3_vla(int k)
{
	int a1[get_n()];
	int a2[(g_x + 1, 4)];
	int a3[c_n];
	int a4[2 + 3];
	int a5[lock_and_size(&m, k)];
	int a6[guarded_ce];

	_Static_assert(sizeof(a4) == 5 * sizeof(int), "ice array size");
	_Static_assert(sizeof(a6) == 4 * sizeof(int), "constexpr array size");
	(void)a1;
	(void)a2;
	(void)a3;
	(void)a4;
	(void)a5;
	(void)a6;
	unlock(&m);
}

/* C4: cloned speculative expansion must not mutate live sym->initializer */
struct C4Pair { int a; int b; };

static int test_c4_local_ce(void)
{
	constexpr int local_ce = guarded_ce;
	return local_ce ? 1 : 2;
}

static void *test_c4_zero_ce(void)
{
	constexpr int zero_ce = guarded_ce - 4;
	return (void *)zero_ce;
}

static int test_c4_compound_lit(void)
{
	return ((constexpr int){ guarded_ce }) ? 1 : 2;
}

static int test_c4_struct_pos_init(void)
{
	constexpr struct C4Pair cp = { .b = guarded_ce };
	return cp.b ? 1 : 2;
}

static int test_c4_dag(void)
{
	constexpr int v0 = 0;
	constexpr int v1 = v0 + v0;
	constexpr int v2 = v1 + v1;
	constexpr int v3 = v2 + v2;
	constexpr int v4 = v3 + v3;
	constexpr int v5 = v4 + v4;
	constexpr int v6 = v5 + v5;
	constexpr int v7 = v6 + v6;
	constexpr int v8 = v7 + v7;
	constexpr int v9 = v8 + v8;
	constexpr int v10 = v9 + v9;
	constexpr int v11 = v10 + v10;
	constexpr int v12 = v11 + v11;
	constexpr int v13 = v12 + v12;
	constexpr int v14 = v13 + v13;
	constexpr int v15 = v14 + v14;
	constexpr int v16 = v15 + v15;
	constexpr int v17 = v16 + v16;
	constexpr int v18 = v17 + v17;
	constexpr int v19 = v18 + v18;
	constexpr int v20 = v19 + v19;
	constexpr int v21 = v20 + v20;
	constexpr int v22 = v21 + v21;
	constexpr int v23 = v22 + v22;
	constexpr int v24 = v23 + v23;
	constexpr int v25 = v24 + v24;
	constexpr int v26 = v25 + v25;
	constexpr int v27 = v26 + v26;
	constexpr int v28 = v27 + v27;
	constexpr int v29 = v28 + v28;
	constexpr int v30 = v29 + v29;
	void *p = (void *)v30;
	return (v30 ? 1 : 2) + (p != (void *)0);
}

/* E1: local VLA typedef replacement in inline.c */
static inline void inline_vla_typedef(int n)
{
	int local = 1;
	lock(&m);
	typedef int vla_t[local + n + g_x];
	unlock(&m);
	vla_t a;
	(void)sizeof(vla_t);
	(void)a;
}

static inline void inline_vla_typedef_unlocked(int n)
{
	int local = 1;
	typedef int vla_bad_t[local + n + g_x];
	vla_bad_t a;
	(void)sizeof(vla_bad_t);
	(void)a;
}

static void test_e1_callers(void)
{
	inline_vla_typedef(2);
	inline_vla_typedef(3);
	inline_vla_typedef_unlocked(4);
}

/* E4: evaluate_ptr_add() and early_simplify_preop() preserve provenance */
static int test_e4_prov(int *p)
{
	int r = 0;
	r += p[(void *)ce_zero == (void *)0];
	p += ((void *)ce_zero == (void *)0);
	r += p[ce_np == nullptr];
	r += -((void *)ce_zero == (void *)0);
	r += ~((void *)ce_zero == (void *)0);
	r += !((void *)ce_zero == (void *)0);
	r += -~((void *)ce_zero == (void *)0);
	r += (int)(-(unsigned _BitInt(128))((void *)ce_zero == (void *)0));
	return r;
}

/* E1: non-ICE constant array bounds preserve sizeof/_Static_assert while keeping provenance */
static const int e1_n = 4;
struct E1Struct {
	int a[e1_n];
};
_Static_assert(sizeof(struct E1Struct) == 4 * sizeof(int), "const array field");

static void test_e1_stmt_expr_array(void)
{
	int a[({ 4; })];
	_Static_assert(sizeof(a) == 4 * sizeof(int), "stmt expr array");
	(void)a;
}

/*
 * check-name: thread-safety-provenance-fixes
 * check-command: sparse -std=c23 -Wno-decl -Wno-vla -Wthread-safety-attributes $file
 *
 * check-error-start
thread-safety-provenance-fixes.c:18:24: warning: 'try_acquire_capability' attribute on redeclaration conflicts with previous declaration; ignoring the attribute
thread-safety-provenance-fixes.c:16:24: note: previous attribute is here
thread-safety-provenance-fixes.c:33:15: warning: reading variable 'guarded' requires holding mutex 'local_m'
thread-safety-provenance-fixes.c:63:21: warning: calling function 'get_n' requires holding mutex 'm' exclusively
thread-safety-provenance-fixes.c:64:17: warning: reading variable 'g_x' requires holding mutex 'm'
thread-safety-provenance-fixes.c:65:16: warning: reading variable 'c_n' requires holding mutex 'm'
thread-safety-provenance-fixes.c:86:34: warning: reading variable 'guarded_ce' requires holding mutex 'm'
thread-safety-provenance-fixes.c:92:33: warning: reading variable 'guarded_ce' requires holding mutex 'm'
thread-safety-provenance-fixes.c:98:34: warning: reading variable 'guarded_ce' requires holding mutex 'm'
thread-safety-provenance-fixes.c:103:45: warning: reading variable 'guarded_ce' requires holding mutex 'm'
thread-safety-provenance-fixes.c:176:24: warning: reading variable 'ce_zero' requires holding mutex 'm'
thread-safety-provenance-fixes.c:177:23: warning: reading variable 'ce_zero' requires holding mutex 'm'
thread-safety-provenance-fixes.c:178:16: warning: reading variable 'ce_np' requires holding mutex 'm'
thread-safety-provenance-fixes.c:179:24: warning: reading variable 'ce_zero' requires holding mutex 'm'
thread-safety-provenance-fixes.c:180:24: warning: reading variable 'ce_zero' requires holding mutex 'm'
thread-safety-provenance-fixes.c:181:24: warning: reading variable 'ce_zero' requires holding mutex 'm'
thread-safety-provenance-fixes.c:182:25: warning: reading variable 'ce_zero' requires holding mutex 'm'
thread-safety-provenance-fixes.c:183:53: warning: reading variable 'ce_zero' requires holding mutex 'm'
thread-safety-provenance-fixes.c:159:43: warning: reading variable 'g_x' requires holding mutex 'm'
 * check-error-end
 */
