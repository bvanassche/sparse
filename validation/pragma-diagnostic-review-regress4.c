struct __attribute__((capability("mutex"))) M {
	int x;
};
static struct M g_m;
static int g_data __attribute__((guarded_by(g_m)));
static void lock_m(struct M *m) __attribute__((acquire_capability(m)));
static void unlock_m(struct M *m) __attribute__((release_capability(m)));
static void lock_out(struct M **pp) __attribute__((acquire_capability(*pp)));

/* 1. diag_push() must not drop DIAG_ERROR after DIAG_WARNING at the same macro position */
#define TWO_RETURNS_WE(c) \
	if (c) { \
		_Pragma("clang diagnostic push") \
		_Pragma("clang diagnostic warning \"-Wthread-safety\"") \
		return 1; \
		_Pragma("clang diagnostic pop") \
	} \
	_Pragma("clang diagnostic push") \
	_Pragma("clang diagnostic error \"-Wthread-safety\"") \
	return 1; \
	_Pragma("clang diagnostic pop")

#define TWO_RETURNS_EW(c) \
	if (c) { \
		_Pragma("clang diagnostic push") \
		_Pragma("clang diagnostic error \"-Wthread-safety\"") \
		return 1; \
		_Pragma("clang diagnostic pop") \
	} \
	_Pragma("clang diagnostic push") \
	_Pragma("clang diagnostic warning \"-Wthread-safety\"") \
	return 1; \
	_Pragma("clang diagnostic pop")

static int dedup_we(int c) __attribute__((try_acquire_capability(1, g_m))) { TWO_RETURNS_WE(c) }
static int dedup_ew(int c) __attribute__((try_acquire_capability(1, g_m))) { TWO_RETURNS_EW(c) }

/* 2. warn_invalid_lock() must not drop DIAG_ERROR after DIAG_WARNING at the same macro position */
#define INV_WARN_THEN_ERR(pp, tmp) \
	_Pragma("clang diagnostic push") \
	_Pragma("clang diagnostic warning \"-Wthread-safety\"") \
	lock_out(tmp = pp); \
	_Pragma("clang diagnostic error \"-Wthread-safety\"") \
	lock_out(tmp = pp); \
	_Pragma("clang diagnostic pop")

#define INV_ERR_THEN_WARN(pp, tmp) \
	_Pragma("clang diagnostic push") \
	_Pragma("clang diagnostic error \"-Wthread-safety\"") \
	lock_out(tmp = pp); \
	_Pragma("clang diagnostic warning \"-Wthread-safety\"") \
	lock_out(tmp = pp); \
	_Pragma("clang diagnostic pop")

static void inv_warn_first(struct M **pp)
{
	struct M **tmp;
	INV_WARN_THEN_ERR(pp, tmp)
}

static void inv_err_first(struct M **pp)
{
	struct M **tmp;
	INV_ERR_THEN_WARN(pp, tmp)
}

/* 3. Non-trylock -Wcontext exit edges branch-order symmetry between warning and error */
static void ctx_lock(void) __attribute__((context(cl, 0, 1)));
static void ctx_unlock(void) __attribute__((context(cl, 1, 0)));

static int nontry_warn_first(int c)
{
	ctx_lock();
	if (c) {
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
		return 1;
#pragma GCC diagnostic pop
	}
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Wcontext"
	return 0;
#pragma GCC diagnostic pop
}

static int nontry_err_first(int c)
{
	ctx_lock();
	if (c) {
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Wcontext"
		return 1;
#pragma GCC diagnostic pop
	}
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
	return 0;
#pragma GCC diagnostic pop
}

static int nontry_warn_only(int c)
{
	ctx_lock();
	if (c) {
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
		return 1;
#pragma GCC diagnostic pop
	}
	ctx_unlock();
	return 0;
}

/* 4. Unevaluated static inline with SYM_STRUCT / SYM_UNION member typeof/VLA */
static inline int inline_struct_typeof(void)
{
	struct local_s {
		struct local_s *self;
		typeof(*(int (*)[
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wthread-safety"
			g_data + 1
#pragma clang diagnostic pop
		])0) *p;
	} ls = { 0 };
	return (int)sizeof(*ls.p);
}

static inline int inline_union_typeof(void)
{
	union local_u {
		typeof(*(int (*)[
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wthread-safety"
			g_data + 1
#pragma clang diagnostic pop
		])0) *p;
	} lu = { 0 };
	return (int)sizeof(*lu.p);
}

/* 5. acquired_before cycle when pragma is only on the lock declarations */
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wthread-safety"
static struct M cyc_b;
static struct M cyc_a __attribute__((acquired_before(cyc_b)));
static struct M cyc_b __attribute__((acquired_before(cyc_a)));
static struct M cyc_d;
static struct M cyc_c __attribute__((acquired_before(cyc_d)));
static struct M cyc_d __attribute__((acquired_before(cyc_c)));
#pragma clang diagnostic pop

static void use_cycle_direct(void)
{
	lock_m(&cyc_a);
	unlock_m(&cyc_a);
}

static void lock_cyc_c(void) __attribute__((acquire_capability(cyc_c)));
static void unlock_cyc_c(void) __attribute__((release_capability(cyc_c)));

static void use_cycle_wrapper(void)
{
	lock_cyc_c();
	unlock_cyc_c();
}

/* 6. -Wall pragma must not suppress non--Wall DIAG_GENERAL warnings (-Wundef, -Wbitwise) */
typedef unsigned int __attribute__((bitwise)) be32;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
void wall_suppresses_decl_ok(void) {}
#if SOME_UNDEF_IDENT_R4
#endif
static be32 bad_bitwise_under_wall(unsigned int x)
{
	return x;
}
#pragma GCC diagnostic pop

/* 7. #pragma clang diagnostic fatal maps to error */
#pragma clang diagnostic push
#pragma clang diagnostic fatal "-Wdecl"
int fatal_decl_pragma(void) { return 0; }
#pragma clang diagnostic pop

_Pragma("clang diagnostic push")
_Pragma("clang diagnostic fatal \"-Wdecl\"")
int fatal_decl_op(void) { return 0; }
_Pragma("clang diagnostic pop")

/* 8. Basic-source-character UCNs rejected in diagnostic pragma option strings */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\u002dWdecl"
int ucn_decl_u16(void) { return 0; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\U0000002dWdecl"
int ucn_decl_u32(void) { return 0; }
#pragma GCC diagnostic pop

/*
 * check-name: pragma-diagnostic-review-regress4
 * check-command: sparse -Wdecl -Wundef -Wbitwise -Wthread-safety-beta $file
 *
 * check-error-start
pragma-diagnostic-review-regress4.c:173:5: warning: undefined preprocessor identifier 'SOME_UNDEF_IDENT_R4'
pragma-diagnostic-review-regress4.c:177:16: warning: incorrect type in return expression (different base types)
pragma-diagnostic-review-regress4.c:177:16:    expected restricted be32
pragma-diagnostic-review-regress4.c:177:16:    got unsigned int x
pragma-diagnostic-review-regress4.c:184:5: error: symbol 'fatal_decl_pragma' was not declared. Should it be static?
pragma-diagnostic-review-regress4.c:189:5: error: symbol 'fatal_decl_op' was not declared. Should it be static?
pragma-diagnostic-review-regress4.c:195:5: warning: symbol 'ucn_decl_u16' was not declared. Should it be static?
pragma-diagnostic-review-regress4.c:200:5: warning: symbol 'ucn_decl_u32' was not declared. Should it be static?
pragma-diagnostic-review-regress4.c:35:78: warning: expecting mutex 'g_m' to be held at the end of function
pragma-diagnostic-review-regress4.c:35:43: note: mutex acquired here
pragma-diagnostic-review-regress4.c:35:78: error: expecting mutex 'g_m' to be held at the end of function
pragma-diagnostic-review-regress4.c:35:43: note: mutex acquired here
pragma-diagnostic-review-regress4.c:36:78: error: expecting mutex 'g_m' to be held at the end of function
pragma-diagnostic-review-regress4.c:36:43: note: mutex acquired here
pragma-diagnostic-review-regress4.c:36:78: warning: expecting mutex 'g_m' to be held at the end of function
pragma-diagnostic-review-regress4.c:36:43: note: mutex acquired here
pragma-diagnostic-review-regress4.c:58:9: warning: cannot resolve lock expression
pragma-diagnostic-review-regress4.c:58:9: error: cannot resolve lock expression
pragma-diagnostic-review-regress4.c:64:9: error: cannot resolve lock expression
pragma-diagnostic-review-regress4.c:64:9: warning: cannot resolve lock expression
pragma-diagnostic-review-regress4.c:145:17: warning: cycle in acquired_before/after dependencies, starting with 'cyc_b'
pragma-diagnostic-review-regress4.c:148:17: warning: cycle in acquired_before/after dependencies, starting with 'cyc_d'
pragma-diagnostic-review-regress4.c:122:25: warning: reading variable 'g_data' requires holding mutex 'g_m'
pragma-diagnostic-review-regress4.c:135:25: warning: reading variable 'g_data' requires holding mutex 'g_m'
pragma-diagnostic-review-regress4.c:71:12: error: context imbalance in 'nontry_warn_first' - wrong count at exit
pragma-diagnostic-review-regress4.c:86:12: error: context imbalance in 'nontry_err_first' - wrong count at exit
pragma-diagnostic-review-regress4.c:101:12: warning: context imbalance in 'nontry_warn_only' - wrong count at exit
 * check-error-end
 */
