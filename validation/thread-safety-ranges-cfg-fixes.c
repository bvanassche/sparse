typedef __SIZE_TYPE__ size_t;

struct __attribute__((capability("mutex"))) mutex {
	int dummy;
};

static struct mutex mu1;
static int g_a __attribute__((guarded_by(mu1)));

static void lock(struct mutex *m) __attribute__((acquire_capability(m)));
static void unlock(struct mutex *m) __attribute__((release_capability(m)));
static void cleanup_unlock(struct mutex **mp) __attribute__((release_capability(*mp)));
static int side_effect(void);

static int rt_var;
static double rt_dbl;
static const char *rt_ptr;
static const int g_const_k = 1;

#define __force     __attribute__((force))
#define likely(x)   __builtin_expect(!!(x), 1)
#define unlikely(x) __builtin_expect(!!(x), 0)

/* ========================================================================
 * C10: is_const_float_expr() strictness in __builtin_constant_p()
 * ======================================================================== */

static int test_c10_const_var_float_cast(void) __attribute__((try_acquire_capability(1, mu1)))
{
	const int k = 1;
	if (__builtin_constant_p((double)k))
		return 0;
	return 1;
}

static int test_c10_const_var_float_add(void) __attribute__((try_acquire_capability(1, mu1)))
{
	const int k = 1;
	if (__builtin_constant_p(0.0 + k))
		return 0;
	return 1;
}

static int test_c10_const_var_int_double_cast(void) __attribute__((try_acquire_capability(1, mu1)))
{
	const int k = 1;
	if (__builtin_constant_p((int)(double)k))
		return 0;
	return 1;
}

static int test_c10_const_var_paren(void) __attribute__((try_acquire_capability(1, mu1)))
{
	const int k = 1;
	if (__builtin_constant_p((k)))
		return 0;
	return 1;
}

static int test_c10_const_var_ptr_cast(void) __attribute__((try_acquire_capability(1, mu1)))
{
	const int k = 1;
	if (__builtin_constant_p((void *)(long)k))
		return 0;
	return 1;
}

static int test_c10_float_overflow_int_cast(void) __attribute__((try_acquire_capability(1, mu1)))
{
	if (__builtin_constant_p((int)1e100))
		return 0;
	return 1;
}

static int test_c10_float_neg_uint_cast(void) __attribute__((try_acquire_capability(1, mu1)))
{
	if (__builtin_constant_p((unsigned int)-1.5))
		return 0;
	return 1;
}

static int test_c10_const_var_cond_float(void) __attribute__((try_acquire_capability(1, mu1)))
{
	const int k = 1;
	if (__builtin_constant_p(1 ? (double)k : rt_dbl))
		return 0;
	return 1;
}

/* Positive C10 cases: valid constant float/int casts and C23 constexpr */
static int test_c10_valid_casts_and_constexpr(void) __attribute__((try_acquire_capability(1, mu1)))
{
	constexpr int ck = 1;
	constexpr double cd = 1.5;
	enum { EK = 2 };

	if (!__builtin_constant_p((int)3.5))
		return 1;
	if (!__builtin_constant_p((_Bool)1e100))
		return 1;
	if (!__builtin_constant_p((double)ck))
		return 1;
	if (!__builtin_constant_p(cd + 0.5))
		return 1;
	if (!__builtin_constant_p((double)EK))
		return 1;
	if (!__builtin_constant_p((const void *)"hi"))
		return 1;
	return 0;
}

/* ========================================================================
 * E14: ts_switch_promoted_domain() for _BitInt bit-fields
 * ======================================================================== */

struct bf_bitint {
	unsigned _BitInt(5) u5 : 5;
	unsigned _BitInt(5) u5_3 : 3;
	signed _BitInt(5) s5_3 : 3;
	unsigned _BitInt(40) u40_5 : 5;
};

static int test_e14_u5_wrap_missing_lock(struct bf_bitint s)
	__attribute__((try_acquire_capability(1, mu1)))
{
	switch (s.u5) {
	case 33:
		/* 33 wraps mod 32 to 1 in unsigned _BitInt(5): reachable, missing lock! */
		return 1;
	default:
		return 0;
	}
}

static int test_e14_u5_3_wrap_leak(struct bf_bitint s)
	__attribute__((try_acquire_capability(1, mu1)))
{
	switch (s.u5_3) {
	case 33:
		/* 33 wraps to 1 in unsigned _BitInt(5), inside 3-bit [0, 7]: reachable leak! */
		lock(&mu1);
		return 0;
	default:
		return 0;
	}
}

static int test_e14_u5_3_oob_ok(struct bf_bitint s)
	__attribute__((try_acquire_capability(1, mu1)))
{
	switch (s.u5_3) {
	case 9:
		/* 9 stays 9 in unsigned _BitInt(5), outside 3-bit [0, 7]: unreachable */
		return 1;
	default:
		return 0;
	}
}

static int test_e14_s5_3_wrap_missing_lock(struct bf_bitint s)
	__attribute__((try_acquire_capability(1, mu1)))
{
	switch (s.s5_3) {
	case 31:
		/* 31 wraps to -1 in signed _BitInt(5), inside 3-bit [-4, 3]: reachable! */
		return 1;
	default:
		return 0;
	}
}

static int test_e14_s5_3_oob_ok(struct bf_bitint s)
	__attribute__((try_acquire_capability(1, mu1)))
{
	switch (s.s5_3) {
	case 7:
		/* 7 stays 7 in signed _BitInt(5), outside 3-bit [-4, 3]: unreachable */
		return 1;
	default:
		return 0;
	}
}

static int test_e14_u40_5_wrap_and_oob(struct bf_bitint s)
	__attribute__((try_acquire_capability(1, mu1)))
{
	switch (s.u40_5) {
	case (1ULL << 40) + 1:
		/* Wraps to 1 in unsigned _BitInt(40), inside [0, 31]: reachable! */
		return 1;
	case (1ULL << 32) + 1:
		/* Does NOT wrap to 1 in unsigned _BitInt(40), outside [0, 31]: unreachable */
		lock(&mu1);
		return 0;
	default:
		return 0;
	}
}

static int test_e14_u5_3_wrap_locked_ok(struct bf_bitint s)
	__attribute__((try_acquire_capability(1, mu1)))
{
	switch (s.u5_3) {
	case 33:
		lock(&mu1);
		return 1;
	default:
		return 0;
	}
}

/* ========================================================================
 * E15: ts_domain_for_type() for SYM_FOULED _BitInt bitwise types
 * ======================================================================== */

typedef unsigned _BitInt(3) __attribute__((bitwise)) bw_u3;
typedef unsigned _BitInt(4) raw_u4;
typedef raw_u4 __attribute__((bitwise)) bw_u4;
typedef signed _BitInt(4) __attribute__((bitwise)) bw_s4;
typedef unsigned short __attribute__((bitwise)) bw_u16;

_Static_assert((__force int)~((bw_u3)0) == 7, "bw_u3 complement");
_Static_assert((__force int)~((bw_u4)0) == 15, "bw_u4 complement");
_Static_assert((__force int)~((bw_s4)0) == -1, "bw_s4 complement");

static int try_bw_u3_range(void)
	__attribute__((try_acquire_capability_range(7, (__force int)~((bw_u3)0), mu1)));
static int try_bw_u4_range(void)
	__attribute__((try_acquire_capability_range(15, (__force int)~((bw_u4)0), mu1)));

static void test_e15_fouled_bitint_ok(void)
{
	lock(&mu1);
	if ((__force int)~((bw_u3)0) == 7)
		unlock(&mu1);

	lock(&mu1);
	if ((__force int)~((bw_u4)0) == 15)
		unlock(&mu1);

	lock(&mu1);
	if ((__force int)~((bw_s4)0) == -1)
		unlock(&mu1);

	lock(&mu1);
	if ((__force int)~((bw_u16)0) == -1)
		unlock(&mu1);

	if (try_bw_u3_range() == 7)
		unlock(&mu1);
	if (try_bw_u4_range() == 15)
		unlock(&mu1);
}

static void test_e15_fouled_bitint_leak(void)
{
	lock(&mu1);
	if ((__force int)~((bw_u3)0) == -1)
		unlock(&mu1);
}

static void test_e15_fouled_bitint_typedef_leak(void)
{
	lock(&mu1);
	if ((__force int)~((bw_u4)0) == -1)
		unlock(&mu1);
}

/* ========================================================================
 * E16: __builtin_constant_p() for (void *)0, nullptr, and short-circuiting
 * ======================================================================== */

static int try_e16_null(void)
	__attribute__((try_acquire_capability_range(1, __builtin_constant_p((void *)0), mu1)));
static int try_e16_nullptr(void)
	__attribute__((try_acquire_capability_range(1, __builtin_constant_p(nullptr), mu1)));
static int try_e16_and(void)
	__attribute__((try_acquire_capability_range(1, __builtin_constant_p(0 && rt_var), mu1)));
static int try_e16_or(void)
	__attribute__((try_acquire_capability_range(1, __builtin_constant_p(1 || rt_var), mu1)));
static int try_e16_cond_int(void)
	__attribute__((try_acquire_capability_range(1, __builtin_constant_p(1 ? 42 : rt_var), mu1)));
static int try_e16_cond_flt(void)
	__attribute__((try_acquire_capability_range(1, __builtin_constant_p(1 ? 1.0 : rt_dbl), mu1)));
static int try_e16_cond_str(void)
	__attribute__((try_acquire_capability_range(1, __builtin_constant_p(1 ? "a" : rt_ptr), mu1)));

static void test_e16_bcp_folds_ok(void)
{
	constexpr void *cp = nullptr;

	lock(&mu1);
	if (__builtin_constant_p((void *)0))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(nullptr))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(cp))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p((void *)0 == (void *)0))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(nullptr == nullptr))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p((void *)0 == nullptr))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(0 && rt_var))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(1 || rt_var))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p((void *)0 && rt_var))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(nullptr && rt_var))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(1 ? 42 : rt_var))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(0 ? rt_var : 42))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(1 ?: rt_var))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(0 ?: 42))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(1 ? 1.0 : rt_dbl))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(0 ? rt_dbl : 1.0))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(1.0 ? 2.0 : rt_dbl))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(0.0 ? rt_dbl : 2.0))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(1 ? "a" : rt_ptr))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(0 ? rt_ptr : "a"))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p((const void *)(1 ? "a" : rt_ptr)))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p("a" ?: rt_ptr))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(1 ? (void *)0 : (void *)&rt_var))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(0 ? (void *)&rt_var : nullptr))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(0.0 && rt_var))
		unlock(&mu1);

	lock(&mu1);
	if (__builtin_constant_p(1.0 || rt_var))
		unlock(&mu1);
}

static int test_e16_bcp_nonconst_and(void) __attribute__((try_acquire_capability(1, mu1)))
{
	if (__builtin_constant_p(1 && rt_var))
		return 0;
	return 1;
}

static int test_e16_bcp_nonconst_or(void) __attribute__((try_acquire_capability(1, mu1)))
{
	if (__builtin_constant_p(0 || rt_var))
		return 0;
	return 1;
}

static int test_e16_bcp_nonconst_cond_str(void) __attribute__((try_acquire_capability(1, mu1)))
{
	if (__builtin_constant_p(1 ? rt_ptr : "a"))
		return 0;
	return 1;
}

static int test_e16_bcp_comma_not_folded(void) __attribute__((try_acquire_capability(1, mu1)))
{
	if (__builtin_constant_p((1, 2)))
		return 0;
	return 1;
}

/* Verify distinct cache modes when mixing runtime const & __builtin_constant_p on same DAG */
static int test_e16_bcp_dag_cache_mode_isolation(void)
	__attribute__((try_acquire_capability(1, mu1)))
{
	const unsigned int c0 = 1;
	const unsigned int c1 = ((c0 ^ c0) + (c0 ^ c0)) + ((c0 ^ c0) + (c0 & c0));
	const unsigned int c2 = ((c1 ^ c1) + (c1 ^ c1)) + ((c1 ^ c1) + (c1 & c1));
	const unsigned int c3 = ((c2 ^ c2) + (c2 ^ c2)) + ((c2 ^ c2) + (c2 & c2));
	const unsigned int c4 = ((c3 ^ c3) + (c3 ^ c3)) + ((c3 ^ c3) + (c3 & c3));
	const unsigned int c5 = ((c4 ^ c4) + (c4 ^ c4)) + ((c4 ^ c4) + (c4 & c4));
	const unsigned int c6 = ((c5 ^ c5) + (c5 ^ c5)) + ((c5 ^ c5) + (c5 & c5));
	const unsigned int c7 = ((c6 ^ c6) + (c6 ^ c6)) + ((c6 ^ c6) + (c6 & c6));
	const unsigned int c8 = ((c7 ^ c7) + (c7 ^ c7)) + ((c7 ^ c7) + (c7 & c7));

	/* c8 evaluates in TS_EVAL_RUNTIME_CONST first, then __builtin_constant_p(c8)
	 * must NOT reuse TS_CC_RUNTIME cache entry and falsely fold to 1. */
	if (c8 == 1 && __builtin_constant_p(c8))
		return 0;
	return 1;
}

static void test_e16_bcp_constexpr_dag_ok(void)
{
	constexpr unsigned int e0 = 1;
	constexpr unsigned int e1 = ((e0 ^ e0) + (e0 ^ e0)) + ((e0 ^ e0) + (e0 & e0));
	constexpr unsigned int e2 = ((e1 ^ e1) + (e1 ^ e1)) + ((e1 ^ e1) + (e1 & e1));
	constexpr unsigned int e3 = ((e2 ^ e2) + (e2 ^ e2)) + ((e2 ^ e2) + (e2 & e2));
	constexpr unsigned int e4 = ((e3 ^ e3) + (e3 ^ e3)) + ((e3 ^ e3) + (e3 & e3));
	constexpr unsigned int e5 = ((e4 ^ e4) + (e4 ^ e4)) + ((e4 ^ e4) + (e4 & e4));
	constexpr unsigned int e6 = ((e5 ^ e5) + (e5 ^ e5)) + ((e5 ^ e5) + (e5 & e5));
	constexpr unsigned int e7 = ((e6 ^ e6) + (e6 ^ e6)) + ((e6 ^ e6) + (e6 & e6));
	constexpr unsigned int e8 = ((e7 ^ e7) + (e7 ^ e7)) + ((e7 ^ e7) + (e7 & e7));

	lock(&mu1);
	if (__builtin_constant_p(e8))
		unlock(&mu1);
}

/* ========================================================================
 * E17: Short-circuiting in expr_has_side_effects(), ts_static_bool_value(),
 *      and constant switch folding
 * ======================================================================== */

static void test_e17_short_circuit_ok(void)
{
	if (likely(0 && side_effect()))
		lock(&mu1);

	if (__builtin_expect(0 && side_effect(), 1))
		lock(&mu1);

	if (unlikely(1 || side_effect()))
		lock(&mu1);
	unlock(&mu1);

	if (!(0 && side_effect()))
		lock(&mu1);
	unlock(&mu1);

	if (!(1 || side_effect()))
		lock(&mu1);

	if (0 ? side_effect() : 0)
		lock(&mu1);

	if (1 ? 1 : side_effect())
		lock(&mu1);
	unlock(&mu1);

	if (1 ?: side_effect())
		lock(&mu1);
	unlock(&mu1);

	if (0 ?: (0 && side_effect()))
		lock(&mu1);

	if ((_Bool)(0 && side_effect()))
		lock(&mu1);

	if ((_Bool)(1 || side_effect()))
		lock(&mu1);
	unlock(&mu1);

	switch (0 && side_effect()) {
	case 0:
		lock(&mu1);
		break;
	case 1:
		break;
	}
	unlock(&mu1);

	switch (1 || side_effect()) {
	case 1:
		lock(&mu1);
		break;
	default:
		break;
	}
	unlock(&mu1);

	switch (1 ? 2 : side_effect()) {
	case 2:
		lock(&mu1);
		break;
	default:
		break;
	}
	unlock(&mu1);

	switch (2 ?: side_effect()) {
	case 2:
		lock(&mu1);
		break;
	default:
		break;
	}
	unlock(&mu1);

	switch ("a" || side_effect()) {
	case 1:
		lock(&mu1);
		break;
	default:
		break;
	}
	unlock(&mu1);

	switch (likely(0 && side_effect())) {
	case 0:
		lock(&mu1);
		break;
	default:
		break;
	}
	unlock(&mu1);
}

static void test_e17_non_short_circuit_warns(void)
{
	if (likely(1 && side_effect()))
		lock(&mu1);
}

static void test_e17_elvis_non_short_circuit_warns(void)
{
	if (0 ?: side_effect())
		lock(&mu1);
}

static void test_e17_switch_non_short_circuit_warns(void)
{
	switch (1 && side_effect()) {
	case 0:
		lock(&mu1);
		break;
	default:
		break;
	}
	unlock(&mu1);
}

/* ========================================================================
 * E18: VLA size expressions on compound literals
 * ======================================================================== */

static void test_e18_compound_lit_vla_read_ptr(void)
{
	(void)(int (*)[g_a]){ (void *)0 };
}

static void test_e18_compound_lit_vla_read_empty(void)
{
	(void)(int[g_a]){};
}

static void test_e18_compound_lit_vla_read_decay(void)
{
	int *p = (int[g_a]){ 0 };
	(void)p;
}

static void test_e18_compound_lit_vla_lock_leak(void)
{
	(void)(int (*)[(lock(&mu1), 4)]){ (void *)0 };
}

static void test_e18_compound_lit_vla_ok(int c)
{
	lock(&mu1);
	(void)(int (*)[g_a]){ (void *)0 };
	(void)(int[g_a]){};
	typedef int vla_t[g_a];
	unlock(&mu1);
	/* Reusing typedef VLA must not re-evaluate g_a */
	(void)(vla_t){ 0 };

	/* VLA size evaluated before initializer */
	(void)(int[(lock(&mu1), 2)]){ g_a };
	unlock(&mu1);

	/* Statement-expression goto & label inside compound literal VLA */
	{
		struct mutex *p __attribute__((cleanup(cleanup_unlock))) = &mu1;
		lock(&mu1);
		(void)(int (*)[({ if (c) goto out; 4; })]){ (void *)0 };
		(void)(int (*)[({ __label__ l; goto l; l: 4; })]){ (void *)0 };
	}
out:
	return;
}

/* ========================================================================
 * E19: Function parameter VLA size expressions
 * ======================================================================== */

static void test_e19_param_vla_unused(int (*a)[g_a])
{
	(void)a;
}

static void test_e19_param_vla_2d(int a[][g_a])
{
	(void)a;
}

static size_t test_e19_param_vla_branch(int (*a)[g_a], int c)
{
	if (c) {
		lock(&mu1);
		size_t s = sizeof(*a);
		unlock(&mu1);
		return s;
	}
	return sizeof(*a);
}

static size_t test_e19_param_vla_bcp(int (*a)[g_a])
{
	(void)__builtin_constant_p(sizeof(*a));
	return sizeof(*a);
}

static void test_e19_param_vla_req_ok(int (*a)[g_a])
	__attribute__((requires_capability(mu1)))
{
	(void)a;
}

static void test_e19_param_vla_lock_ok(int (*a)[(lock(&mu1), 4)])
{
	(void)a;
	g_a = 1;
	unlock(&mu1);
}

static void test_e19_proto_param_vla_not_eval(void)
{
	extern void proto_param_vla(int (*a)[g_a]);
	(void)proto_param_vla;
}

/* ========================================================================
 * E20: __builtin_infer_alloc_token() is unevaluated
 * ======================================================================== */

static size_t test_e20_infer_alloc_token_ok(void)
{
	size_t t1 = __builtin_infer_alloc_token(g_a);
	size_t t2 = __builtin_infer_alloc_token((lock(&mu1), g_a));

	lock(&mu1);
	size_t t3 = __builtin_infer_alloc_token((unlock(&mu1), g_a));
	g_a = 1;
	unlock(&mu1);

	return t1 + t2 + t3;
}

/* E9: float ternary condition in switch and dead if (0) cleanup */
static void e9_cu_unlock(struct mutex **mp) __attribute__((release_capability(*mp)))
{
	unlock(*mp);
}

static void test_e9_float_switch_and_dead_cleanup(void)
{
	switch (1.5 ? 1 : 2) {
	case 1:
		lock(&mu1);
		break;
	case 2:
		break;
	}
	unlock(&mu1);

	if (0) {
		struct mutex *g __attribute__((cleanup(e9_cu_unlock))) = &mu1;
		(void)g;
	}
}

/* C5: deep nested ((x && 1) + 0) must not hit exponential side-effect scanning */
#define C5_SE_STEP(e) (((e) && 1) + 0)
#define C5_SE_5(e) C5_SE_STEP(C5_SE_STEP(C5_SE_STEP(C5_SE_STEP(C5_SE_STEP(e)))))
#define C5_SE_25(e) C5_SE_5(C5_SE_5(C5_SE_5(C5_SE_5(C5_SE_5(e)))))

static int test_c5_deep_se(int x)
{
	if (C5_SE_25(x))
		return 1;
	return 0;
}

/*
 * Attribute error declarations placed after all function definitions so
 * has_error does not suppress thread-safety analysis on later functions.
 */
static int test_c10_attr_overflow_empty(void)
	__attribute__((try_acquire_capability_range(1, __builtin_constant_p((int)1e100), mu1)));
static int test_c10_attr_const_float_empty(void)
	__attribute__((try_acquire_capability_range(1, __builtin_constant_p((double)g_const_k), mu1)));
static int bad_e16_strict_ice_null(void)
	__attribute__((try_acquire_capability((void *)0, mu1)));
static int bad_e16_strict_ice_sc(void)
	__attribute__((try_acquire_capability(0 && rt_var, mu1)));

/*
 * check-name: thread-safety ranges and CFG fixes (C10, E14-E20)
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla -Wthread-safety -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-ranges-cfg-fixes.c:744:24: error: 'try_acquire_capability_range' attribute range [1, 0] is empty
thread-safety-ranges-cfg-fixes.c:746:24: error: 'try_acquire_capability_range' attribute range [1, 0] is empty
thread-safety-ranges-cfg-fixes.c:748:24: error: 'try_acquire_capability' attribute requires parameter 1 to be int or bool
thread-safety-ranges-cfg-fixes.c:750:24: warning: 'try_acquire_capability' attribute success value is not a constant expression; ignoring the attribute
thread-safety-ranges-cfg-fixes.c:33:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:28:63: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:41:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:36:62: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:49:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:44:68: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:57:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:52:58: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:65:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:60:61: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:72:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:68:66: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:79:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:75:62: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:87:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:82:63: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:129:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:124:24: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:142:17: warning: mutex 'mu1' is still held at the end of function
thread-safety-ranges-cfg-fixes.c:141:21: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:166:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:161:24: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:190:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:185:24: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:260:1: warning: mutex 'mu1' is still held at the end of function
thread-safety-ranges-cfg-fixes.c:257:13: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:267:1: warning: mutex 'mu1' is still held at the end of function
thread-safety-ranges-cfg-fixes.c:264:13: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:401:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:397:59: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:408:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:404:58: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:415:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:411:64: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:422:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:418:63: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:443:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-ranges-cfg-fixes.c:427:24: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:567:1: warning: mutex 'mu1' is not held on every path through here
thread-safety-ranges-cfg-fixes.c:566:21: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:573:1: warning: mutex 'mu1' is not held on every path through here
thread-safety-ranges-cfg-fixes.c:572:21: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:584:9: warning: mutex 'mu1' is not held on every path through here
thread-safety-ranges-cfg-fixes.c:579:21: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:584:15: warning: releasing mutex 'mu1' that was not held
thread-safety-ranges-cfg-fixes.c:593:24: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-ranges-cfg-fixes.c:598:20: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-ranges-cfg-fixes.c:603:23: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-ranges-cfg-fixes.c:610:1: warning: mutex 'mu1' is still held at the end of function
thread-safety-ranges-cfg-fixes.c:609:29: note: mutex acquired here
thread-safety-ranges-cfg-fixes.c:641:48: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-ranges-cfg-fixes.c:646:43: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-ranges-cfg-fixes.c:651:50: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-ranges-cfg-fixes.c:662:47: warning: reading variable 'g_a' requires holding mutex 'mu1'
 * check-error-end
 */
