struct __attribute__((capability("mutex"))) Mutex { int x; };
struct Mutex mu1, mu2;
int data __attribute__((guarded_by(mu1)));

void lock(struct Mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct Mutex *m) __attribute__((release_capability(m)));
int trylock(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));
int trylock_zero(struct Mutex *m) __attribute__((try_acquire_capability(0, m)));
int trylock_sh(struct Mutex *m) __attribute__((try_acquire_shared_capability(1, m)));
void unlock_cleanup(int *p) __attribute__((release_capability(mu1)));
int cond(void);

#define MAX_ERRNO 4095
static inline int is_err_value(unsigned long x)
{
	return x >= (unsigned long)-MAX_ERRNO;
}
static inline int is_err(const void *ptr)
{
	return is_err_value((unsigned long)ptr);
}
static inline int is_ok(const void *ptr)
{
	return !is_err(ptr);
}

void *get_locked(void)
    __attribute__((try_acquire_capability_range(1, -(unsigned long)MAX_ERRNO - 1, mu1)));

/* Caller-side split checks + nested inline helpers */
void test_caller_split_inline(void)
{
	void *p = get_locked();
	if (!p || !is_ok(p))
		return;
	data = 1;
	unlock(&mu1);
}

/* Caller-side switch on range trylock */
int range_trylock(void) __attribute__((try_acquire_capability_range(1, 2, mu1)));
void test_caller_switch(void)
{
	switch (range_trylock()) {
	case 1:
	case 2:
		data = 1;
		unlock(&mu1);
		break;
	default:
		break;
	}
}

/* Callee-side trylock body verification (beta) */
int callee_valid(int c) __attribute__((try_acquire_capability_range(0, 0, mu1)))
{
	void *p = get_locked();
	if (!p)
		return -12;
	if (is_err(p))
		return -14;
	if (!c) {
		unlock(&mu1);
		return -16;
	}
	return 0;
}

int callee_missing_acquire(void) __attribute__((try_acquire_capability(1, mu1)))
{
	return 1;
}

int callee_leak_on_fail(void) __attribute__((try_acquire_capability(1, mu1)))
{
	lock(&mu1);
	return 0;
}

int callee_cleanup_releases_returned_trylock(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int x __attribute__((cleanup(unlock_cleanup))) = 0;
	return trylock(&mu1);
}

int callee_bool_increment(void) __attribute__((try_acquire_capability(1, mu1)))
{
	_Bool ok = 1;
	ok++;
	if (ok)
		return 1;
	lock(&mu1);
	return 1;
}

int *callee_null_ptr_return(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	if (!c)
		return (void *)0;
	lock(&mu1);
	return &data;
}

unsigned int callee_bswap_valid(int st) __attribute__((try_acquire_capability(0, mu1)))
{
	lock(&mu1);
	unsigned int ret = st ? __builtin_bswap32(1U) : __builtin_bswap32(0U);
	if (ret != __builtin_bswap32(0U))
		unlock(&mu1);
	return ret;
}

int callee_loop_leak(void) __attribute__((try_acquire_capability(1, mu1)))
{
	while (cond()) {
		(void)trylock(&mu1);
	}
	return 0;
}

int callee_short_circuit_ref_leak(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	return (0 && r == 1) ? 1 : 0;
}

int callee_exclusive_vs_shared(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	return c ? trylock(&mu1) : trylock_sh(&mu1);
}

/* Typedef bool local variables & __builtin_unreachable() narrowing */
typedef _Bool my_bool;
int range_nonneg(void) __attribute__((try_acquire_capability_range(0, 2147483647, mu1)));

static inline my_bool callee_typedef_bool_ok(void)
	__attribute__((try_acquire_capability(1, mu1)))
{
	my_bool ok = trylock(&mu1) != 0;
	if (__builtin_expect(!!(ok), 1))
		data = 1;
	return ok;
}

static void caller_typedef_bool_ok(void)
{
	my_bool got;
	got = !range_nonneg();
	if (got) {
		data = 1;
		unlock(&mu1);
	}
}

static inline int callee_unreachable_ok(void)
	__attribute__((try_acquire_capability(0, mu1)))
{
	int ret = range_nonneg();
	if (ret > 0)
		__builtin_unreachable();
	return ret;
}

/* Nested if-merge followed immediately by re-branching on trylock result */
static void caller_nested_if_rebranch(int a, int b)
{
	my_bool got = trylock(&mu1) != 0;
	if (a) {
		if (!got) {
		} else if (b) {
			data = 1;
		} else {
			data = 2;
		}
	}
	if (got)
		unlock(&mu1);
}

/* Empty infinite loop cycle must not hang CFG empty-block collapsing */
static void caller_empty_infinite_loop(int a)
{
	if (a) {
		for (;;) {
		}
	}
}

/* Zero-escaped-var &&, ?:, a ?: b, &, and side-effect safety */
static inline int helper_no_esc_and(int x)
{
	return (x == 0) && (x != 0);
}
static inline int helper_no_esc_ternary(int x)
{
	return (x == 0) ? 1 : x;
}
static inline int helper_no_esc_bco(int x)
{
	return x ?: (x == 0 ? 1 : 0);
}

int callee_no_escape_pure_eval_ok(int c)
	__attribute__((try_acquire_capability(1, mu1)))
{
	int x = c ? 1 : 2;
	int r = x & x;
	int r_and = helper_no_esc_and(c);
	int r_tern = helper_no_esc_ternary(c);
	int r_bco = helper_no_esc_bco(c ? 0 : 2);
	if (r_and)
		return 1;
	if (!r_tern)
		return 1;
	if (!r_bco)
		return 1;
	if (r == 0)
		return 1;
	return 0;
}

int callee_no_escape_binop_mod(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int x = 0;
	if ((x == 0) + (x = 1) == 1)
		return 0;
	return 1;
}

/* Widened bijective cast must not wrap out-of-domain values */
static void test_caller_widened_bijective_ok(void)
{
	int r = trylock_zero(&mu1);
	if ((long long)(unsigned int)r == 0x100000000LL)
		return;
	if (r == 0) {
		data = 1;
		unlock(&mu1);
	}
}

int callee_widened_bijective_bug(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock_zero(&mu1);
	if ((long long)(unsigned int)r == 0x100000000LL)
		return 1;
	return 0;
}

/* Switch case conversion to promoted controlling type */
unsigned int trylock_umax(void)
	__attribute__((try_acquire_capability_range(0xffffffffU, 0xffffffffU, mu1)));
unsigned int trylock_u3(void)
	__attribute__((try_acquire_capability_range(3, 3, mu1)));

static void test_switch_case_neg1_unsigned(void)
{
	switch (trylock_umax()) {
	case -1:
		data = 1;
		unlock(&mu1);
		break;
	default:
		break;
	}
}

static void test_switch_case_trunc_int(void)
{
	switch (trylock_zero(&mu1)) {
	case 0x100000000LL:
		data = 1;
		unlock(&mu1);
		break;
	default:
		break;
	}
}

int callee_switch_unsigned_case_range(void) __attribute__((try_acquire_capability(1, mu1)))
{
	unsigned int r = trylock_u3();
	switch (r) {
	case -5 ... 5:
		return 1;
	default:
		return 0;
	}
}

/* Self-referential trylock reassignment */
int callee_self_reassign_ok(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	r = r + 0;
	r = -r;
	return -r;
}

int callee_self_reassign_cond_and(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	r = (c && r);
	return r;
}

int callee_self_reassign_ternary(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	r = (c ? r : 0);
	return r;
}

int callee_self_reassign_false_ternary(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	r = (0 ? r : 0);
	return r;
}

int callee_self_reassign_comma(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	r = (r, 0);
	return r;
}

int callee_self_reassign_stmt_expr(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	r = ({ (void)r; 0; });
	return r;
}

int callee_self_reassign_false_and(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	r = (0 && r);
	return r;
}

/* Sneaky inline helpers with statement-expression return or loop lock/unlock */
static inline int sneaky_ret_helper(int x)
{
	return ({ (void)({ if (cond()) return 1; 0; }); x; });
}

int callee_sneaky_inline_ret(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = sneaky_ret_helper(0);
	if (r)
		return 1;
	return 0;
}

static inline int sneaky_loop_unlock_helper(int x)
{
	for (int i = 0; i < 1; i++) {
		lock(&mu1);
		unlock(&mu1);
	}
	return x;
}

int callee_sneaky_inline_loop_unlock(void) __attribute__((try_acquire_capability(1, mu1)))
{
	if (sneaky_loop_unlock_helper(0))
		return 1;
	return 0;
}

static inline int benign_two_stmt_helper(int x, int unused)
{
	(void)unused;
	return x;
}

int callee_benign_two_stmt_ok(void) __attribute__((try_acquire_capability(1, mu1)))
{
	if (benign_two_stmt_helper(0, 1))
		return 1;
	return 0;
}

/* Multi-attribute trylock in loop */
int multi_trylock(void)
	__attribute__((try_acquire_capability_range(1, 1, mu1)))
	__attribute__((try_acquire_capability_range(2, 2, mu2)));

int callee_loop_multi_attr_ok(void) __attribute__((try_acquire_capability(1, mu1)))
{
	while (cond()) {
		int r = multi_trylock();
		switch (r) {
		case 1:
			unlock(&mu1);
			break;
		case 2:
			unlock(&mu2);
			break;
		default:
			break;
		}
	}
	return 0;
}

int callee_loop_multi_attr_leak(void) __attribute__((try_acquire_capability(1, mu1)))
{
	while (cond()) {
		int r = multi_trylock();
		if (r == 1)
			unlock(&mu1);
	}
	return 0;
}

/* Infeasible self-loop must not lose block exit state */
int callee_infeasible_self_loop(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int x = 0;
	int done = 0;
	lock(&mu1);
outer:
	if (done)
		return 1;
	done = 1;
	unlock(&mu1);
inner:
	lock(&mu1);
	if (x != 0)
		goto inner;
	goto outer;
}

/* Inline-helper-wrapped trylock in if condition */
static inline int is_valid_locked(const void *ptr)
{
	return ptr != (const void *)0 && !is_err(ptr);
}

int callee_inline_wrapped_trylock_if(void) __attribute__((try_acquire_capability(1, mu1)))
{
	if (is_valid_locked(get_locked()))
		return 1;
	return 0;
}

/* Re-testing trylock result after acquire / unlock+relock */
int callee_retest_after_acquire_and_relock(int c)
	__attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	if (r) {
		if (c) {
			unlock(&mu1);
			lock(&mu1);
		}
		if (r)
			return 1;
	}
	return 0;
}

/* Multi-hop &p->sub.x and array decay p->sub.arr do not dereference p */
struct inner_obj { int x; int arr[4]; };
struct outer_obj { struct inner_obj sub; };

struct outer_obj *callee_addrof_nested_member_null(struct outer_obj *p)
	__attribute__((try_acquire_capability(1, mu1)))
{
	int *px = &p->sub.x;
	(void)px;
	lock(&mu1);
	return p;
}

struct outer_obj *callee_array_decay_member_null(struct outer_obj *p)
	__attribute__((try_acquire_capability(1, mu1)))
{
	int *pa = p->sub.arr;
	(void)pa;
	lock(&mu1);
	return p;
}

struct outer_obj *callee_real_deref_nested_member_ok(struct outer_obj *p)
	__attribute__((try_acquire_capability(1, mu1)))
{
	int v = p->sub.x;
	(void)v;
	lock(&mu1);
	return p;
}

/* ERR_PTR merged with locked pt_guarded_by pointer under -Wthread-safety-pointer */
int *pt_data __attribute__((pt_guarded_by(mu1)));

static inline void *err_ptr(long err)
{
	return (void *)err;
}

int *callee_err_ptr_pt_guarded_merged(int c)
	__attribute__((try_acquire_capability_range(1, -(unsigned long)MAX_ERRNO - 1, mu1)))
{
	int *p;
	if (c) {
		lock(&mu1);
		p = pt_data;
		if (!p || is_err(p)) {
			unlock(&mu1);
			return err_ptr(-12);
		}
	} else {
		p = err_ptr(-12);
	}
	return p;
}

/* Value-yielding ?: with &&/|| trylock conditions (Clang parity) */
static int ternary_and_trylock_ok(void)
{
	return (trylock(&mu1) && (data = 1, 1)) ? (unlock(&mu1), 1) : 0;
}

static int ternary_and_trylock_var_ok(int a)
{
	int r = (a && trylock(&mu1)) ? 1 : 0;
	if (r) {
		data = 1;
		unlock(&mu1);
	}
	return r;
}

static int ternary_and_trylock_var_leak(int a)
{
	int r = (a && trylock(&mu1)) ? 1 : 0;
	if (r)
		return 1;
	return 0;
}

/* Reassigned function parameter holding trylock result */
static void param_reassigned_trylock_ok(int r)
{
	r = trylock(&mu1);
	if (r) {
		data = 1;
		unlock(&mu1);
	}
}

static void param_reassigned_trylock_leak(int r)
{
	r = trylock(&mu1);
	if (r)
		data = 1;
}

/* Kernel restart_syscall() pattern: non-TS call + constant return */
extern void set_pending_flag(void);
static inline int restart_helper(void)
{
	set_pending_flag();
	return -513;
}

static int callee_restart_helper_ok(void)
	__attribute__((try_acquire_capability(0, mu1)))
{
	if (trylock(&mu1))
		return 0;
	return restart_helper();
}

/* &(*p), *arr_ptr, and *fn_ptr do not dereference the pointer */
struct outer_obj *callee_addrof_deref_null(struct outer_obj *p)
	__attribute__((try_acquire_capability(1, mu1)))
{
	struct outer_obj *q = &(*p);
	(void)q;
	lock(&mu1);
	return p;
}

int (*callee_array_ptr_decay_null(int (*p)[4]))[4]
	__attribute__((try_acquire_capability(1, mu1)))
{
	int *q = *p;
	(void)q;
	lock(&mu1);
	return p;
}

void (*callee_fn_ptr_decay_null(void (*fp)(void)))(void)
	__attribute__((try_acquire_capability(1, mu1)))
{
	void (*q)(void) = *fp;
	(void)q;
	lock(&mu1);
	return fp;
}

int (*callee_array_ptr_subscript_ok(int (*p)[4]))[4]
	__attribute__((try_acquire_capability(1, mu1)))
{
	int v = (*p)[0];
	(void)v;
	lock(&mu1);
	return p;
}

/* Overflowed pure-block chain pure1 -> pure2 -> pure3 preserves leaked lock */
struct Mutex pm[33];
void assert_m(struct Mutex *m) __attribute__((assert_capability(m)));

int callee_pure_overflow_chain(int a, int b, int m)
	__attribute__((try_acquire_capability(0, mu1)))
{
	int x = 0;
	if (a) {
		lock(&mu1);
		switch (m) {
		case 0: assert_m(&pm[0]); break;
		case 1: assert_m(&pm[1]); break;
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
		x = 1;
	}
	if (b)
		x = 2;
	return 1;
}

/* 36-case switch with compatible unmat_defs coalesces without overflowing */
int callee_switch_36_coalesce_ok(int k)
	__attribute__((try_acquire_capability(1, mu1)))
{
	int r = 0;
	switch (k) {
	case 0: r = trylock(&mu1); break;
	case 1: r = trylock(&mu1); break;
	case 2: r = trylock(&mu1); break;
	case 3: r = trylock(&mu1); break;
	case 4: r = trylock(&mu1); break;
	case 5: r = trylock(&mu1); break;
	case 6: r = trylock(&mu1); break;
	case 7: r = trylock(&mu1); break;
	case 8: r = trylock(&mu1); break;
	case 9: r = trylock(&mu1); break;
	case 10: r = trylock(&mu1); break;
	case 11: r = trylock(&mu1); break;
	case 12: r = trylock(&mu1); break;
	case 13: r = trylock(&mu1); break;
	case 14: r = trylock(&mu1); break;
	case 15: r = trylock(&mu1); break;
	case 16: r = trylock(&mu1); break;
	case 17: r = trylock(&mu1); break;
	case 18: r = trylock(&mu1); break;
	case 19: r = trylock(&mu1); break;
	case 20: r = trylock(&mu1); break;
	case 21: r = trylock(&mu1); break;
	case 22: r = trylock(&mu1); break;
	case 23: r = trylock(&mu1); break;
	case 24: r = trylock(&mu1); break;
	case 25: r = trylock(&mu1); break;
	case 26: r = trylock(&mu1); break;
	case 27: r = trylock(&mu1); break;
	case 28: r = trylock(&mu1); break;
	case 29: r = trylock(&mu1); break;
	case 30: r = trylock(&mu1); break;
	case 31: r = trylock(&mu1); break;
	case 32: r = trylock(&mu1); break;
	case 33: r = trylock(&mu1); break;
	case 34: r = trylock(&mu1); break;
	case 35: r = trylock(&mu1); break;
	default: break;
	}
	return r;
}

/* >64 forks in forker_merge_forks must not keep stale narrow dead binding */
extern int opaque_int(int x);
int callee_forker_merge_dead_binding(int c0, int c1, int c2, int c3, int c4, int c5, int c6)
	__attribute__((try_acquire_capability(0, mu1)))
{
	int r = trylock_zero(&mu1);
	if (r != 0)
		return 1;
	unlock(&mu1);
	int v = c0 ? 1 : (r ? 0 : opaque_int(0));
	return (opaque_int(v) ? 0 : 0) +
	       (opaque_int((c1 ? (r & 0) : 0) + (c2 ? (r & 0) : 0) +
			   (c3 ? (r & 0) : 0) + (c4 ? (r & 0) : 0) +
			   (c5 ? (r & 0) : 0)) ? 0 : 0) +
	       (c6 ? (r & 0) : 0) + v;
}

/* Compound-literal trylocks in verifier walkers */
struct tl_box { int v; };
int callee_compound_lit_trylock_leak(void)
	__attribute__((try_acquire_capability(0, mu1)))
{
	int x = ((struct tl_box){ .v = trylock_zero(&mu1) }).v;
	(void)x;
	return 1;
}

/* EXPR_CALL->fn trylock call in verifier walkers */
typedef int (*int_fn_t)(void);
extern int_fn_t get_fn(int r);
int callee_call_fn_trylock_leak(void)
	__attribute__((try_acquire_capability(0, mu1)))
{
	int x = get_fn(trylock_zero(&mu1))();
	(void)x;
	return 1;
}

/* Short-circuited wrapped logical LHS trylock in verifier walkers */
int callee_sc_lhs_trylock_leak(void)
	__attribute__((try_acquire_capability(0, mu1)))
{
	return !((opaque_int(trylock_zero(&mu1)) ? 0 : 0) && 1);
}

/* Irreducible loop must still track loop-body trylocks */
int callee_irreducible_loop_trylock_leak(int c, int d)
	__attribute__((try_acquire_capability(0, mu1)))
{
	int r;
	if (c)
		goto mid;
top:
	if (d-- <= 0)
		return 1;
mid:
	r = trylock_zero(&mu1);
	(void)r;
	goto top;
}

/* Inline helpers with VLA cast, cleanup handler, or no_thread_safety_analysis */
static inline int sneaky_vla_cast_helper(int c)
{
	if (c)
		(void)(int (*)[({ return 0; 1; })])0;
	return 1;
}

int callee_sneaky_vla_cast_inline(int c)
	__attribute__((try_acquire_capability(0, mu1)))
{
	return sneaky_vla_cast_helper(c);
}

static inline int sneaky_cleanup_helper(void)
	__attribute__((no_thread_safety_analysis))
{
	int x __attribute__((cleanup(unlock_cleanup))) = 0;
	(void)x;
	return 0;
}

int callee_sneaky_cleanup_inline(void)
	__attribute__((try_acquire_capability(0, mu1)))
{
	lock(&mu1);
	return sneaky_cleanup_helper();
}

void assert_cleanup(int *p) __attribute__((assert_capability(mu1)));
static inline int sneaky_cleanup_plain_helper(void)
{
	int x __attribute__((cleanup(assert_cleanup))) = 0;
	return 0;
}

int callee_sneaky_cleanup_plain_inline(void)
	__attribute__((try_acquire_capability(0, mu1)))
{
	if (sneaky_cleanup_plain_helper())
		return 0;
	return 1;
}

/* 40-bit bitfield switch promotes to underlying long long, not 40 bits */
struct bf40 {
	signed long long x : 40;
};

int callee_switch_bf40(struct bf40 *s)
	__attribute__((try_acquire_capability(0, mu1)))
{
	switch (s->x = 0) {
	case (1LL << 40):
		return 1;
	default:
		return 0;
	}
}

/* Non-success non-null non-ERR_PTR return path checks -Wthread-safety-pointer */
int *bad_ret_ptr_valid_addrs(void)
	__attribute__((try_acquire_capability_range(1, 100, mu1)))
{
	int *p = &data;
	if ((unsigned long)p <= 100UL) {
		lock(&mu1);
		return p;
	}
	return p;
}

/* Unrelated lock() join must not be suppressed by subsequent trylock test */
static void caller_unrelated_lock_before_trylock_test(int c)
{
	int r = trylock_zero(&mu1);
	if (c)
		lock(&mu1);
	if (r == 0)
		unlock(&mu1);
}

/* C14: Unrelated lock() merged with partial trylock acquisition before re-branch */
static void c14_caller_leak_suppressed(int a, int b)
{
	int r = trylock(&mu1);
	if (a) {
		if (r)
			data = 1;
	} else if (b) {
		lock(&mu1);
	}
	if (r)
		unlock(&mu1);
}

/* C15: Non-dereferencing &p->x, &p[0], p->arr may be NULL when p is NULL */
struct c15_s { int x; int arr[4]; };
static int *c15_ret_member(struct c15_s *p) __attribute__((try_acquire_capability(1, mu1)))
{
	lock(&mu1);
	return &p->x;
}
static int *c15_ret_sub(struct c15_s *p) __attribute__((try_acquire_capability(1, mu1)))
{
	lock(&mu1);
	return &p[0].x;
}
static int *c15_ret_arr(struct c15_s *p) __attribute__((try_acquire_capability(1, mu1)))
{
	lock(&mu1);
	return p->arr;
}

/* C16: volatile statement-expression and VLA typedef escape */
static int c16_volatile_se(void) __attribute__((try_acquire_capability(1, mu1)))
{
	if (({ volatile int _v = 0; _v; }))
		return 1;
	return 0;
}
static void c16_caller_vla_escape(void)
{
	int r = trylock(&mu1);
	int *p;
	typedef int T[(p = &r, 1)];
	*p = 1;
	if (r) {
		data = 1;
		unlock(&mu1);
	}
}

/* C17: consumed_attrs join soundness, multi-mode trylock, and fallback precision */
int c17_trylock_ex_or_sh(void)
	__attribute__((try_acquire_capability_range(1, 1, mu1)))
	__attribute__((try_acquire_shared_capability_range(2, 2, mu1)));
static int c17_non_pure_leak(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	if (c) {
		if (r)
			unlock(&mu1);
	}
	lock(&mu2);
	unlock(&mu2);
	return 0;
}
static int c17_bug_multi_mode(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = c17_trylock_ex_or_sh();
	if (r == 1)
		unlock(&mu1);
	lock(&mu2);
	unlock(&mu2);
	return 0;
}
static int c17_fallback_to_lock_ok(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	if (!r)
		lock(&mu1);
	lock(&mu2);
	unlock(&mu2);
	return 1;
}

/* C18: inline multi-attr trylock in loop and irreducible loop secondary entry */
int c18_multi_trylock(void)
	__attribute__((try_acquire_capability_range(1, 1, mu1)))
	__attribute__((try_acquire_capability_range(2, 2, mu2)));
static int c18_loop_inline_leak(void) __attribute__((try_acquire_capability(1, mu1)))
{
	while (cond()) {
		if (c18_multi_trylock() == 1)
			unlock(&mu1);
	}
	return 0;
}
static int c18_irred_range(int c, int d) __attribute__((try_acquire_capability(1, mu1)))
{
	int x = 0;
	if (c) {
		x = 1;
		goto mid;
	}
top:
	if (x == 1)
		return 1;
	if (d-- <= 0)
		return 0;
mid:
	goto top;
}

/* C19: SYM_FOULED signedness (~(__be16)0 < 0) and SYM_RESTRICT _Bool */
typedef unsigned short __attribute__((bitwise)) c19_be16;
typedef _Bool __attribute__((bitwise)) c19_bw_bool;
static int c19_fouled_fn(void) __attribute__((try_acquire_capability(1, mu1)))
{
	c19_be16 x = (__attribute__((force)) c19_be16)0;
	if ((~x) < 0)
		return 1;
	lock(&mu1);
	return 1;
}
static int c19_bw_bool_fn(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	c19_bw_bool ok = (__attribute__((force)) c19_bw_bool)(c ? 2 : 4);
	if (ok)
		return 1;
	lock(&mu1);
	return 1;
}

/* C20: Deep arrow chain and boolean DAG terminate quickly without false positives */
struct c20_node { struct c20_node *p; int v; };
static int c20_arrow_chain(struct c20_node *n) __attribute__((try_acquire_capability(1, mu1)))
{
	return ((n->p->p->p->p->p->p->p->p->p->p->p->p->p->p->p->p->p->p->p->p->v, 0) +
		trylock(&mu1));
}
static void c20_bool_dag(void)
{
	int b0 = trylock(&mu1);
	int b1 = b0 && b0, b2 = b1 && b1, b3 = b2 && b2, b4 = b3 && b3;
	int b5 = b4 && b4, b6 = b5 && b5, b7 = b6 && b6, b8 = b7 && b7;
	int b9 = b8 && b8, b10 = b9 && b9, b11 = b10 && b10, b12 = b11 && b11;
	int b13 = b12 && b12, b14 = b13 && b13, b15 = b14 && b14, b16 = b15 && b15;
	int b17 = b16 && b16, b18 = b17 && b17, b19 = b18 && b18, b20 = b19 && b19;
	if (b20)
		unlock(&mu1);
}

/* E12: ordered comparison on 0/1 inline helper (is_err(p) > 0) */
static inline int e12_is_err(const void *p)
{
	return (unsigned long)p >= (unsigned long)-MAX_ERRNO;
}
static int e12_gt_zero_bool(void *p) __attribute__((try_acquire_capability(0, mu1)))
{
	if (e12_is_err(p) > 0)
		return -14;
	lock(&mu1);
	return 0;
}

/* E13: pure block translates unlock(m) in pre-call vmap context */
void e13_take_ptr(struct Mutex **pp);
static int e13_pure_escaped_unlock(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	struct Mutex *m = &mu2;
	e13_take_ptr(&m);
	lock(&mu2);
	if (c) {
		lock(&mu1);
		m = &mu2;
		unlock(m);
		return 1;
	}
	unlock(&mu2);
	return 0;
}

/*
 * check-name: thread-safety trylock caller and callee verification
 * check-command: sparse -Wno-decl -Wno-non-pointer-null -Wno-vla -Wthread-safety -Wthread-safety-pointer -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-trylock.c:72:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:70:49: note: mutex acquired here
thread-safety-trylock.c:78:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:77:13: note: mutex acquired here
thread-safety-trylock.c:83:13: warning: releasing mutex 'mu1' that was not held
thread-safety-trylock.c:84:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:81:67: note: mutex acquired here
thread-safety-trylock.c:92:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:87:48: note: mutex acquired here
thread-safety-trylock.c:117:30: warning: acquiring mutex 'mu1' that is already held
thread-safety-trylock.c:117:30: note: mutex acquired here
thread-safety-trylock.c:119:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:117:30: note: mutex acquired here
thread-safety-trylock.c:125:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:124:24: note: mutex acquired here
thread-safety-trylock.c:130:46: warning: mutex 'mu1' is acquired exclusively and shared in the same scope
thread-safety-trylock.c:128:54: note: the other acquisition of mutex 'mu1' is here
thread-safety-trylock.c:228:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:223:53: note: mutex acquired here
thread-safety-trylock.c:248:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:245:29: note: mutex acquired here
thread-safety-trylock.c:288:17: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:283:36: note: mutex acquired here
thread-safety-trylock.c:305:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:303:24: note: mutex acquired here
thread-safety-trylock.c:312:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:310:24: note: mutex acquired here
thread-safety-trylock.c:319:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:317:24: note: mutex acquired here
thread-safety-trylock.c:326:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:324:24: note: mutex acquired here
thread-safety-trylock.c:333:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:331:24: note: mutex acquired here
thread-safety-trylock.c:340:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:338:24: note: mutex acquired here
thread-safety-trylock.c:353:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:349:51: note: mutex acquired here
thread-safety-trylock.c:369:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:366:59: note: mutex acquired here
thread-safety-trylock.c:412:38: warning: acquiring mutex 'mu1' that is already held
thread-safety-trylock.c:412:38: note: mutex acquired here
thread-safety-trylock.c:416:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:412:38: note: mutex acquired here
thread-safety-trylock.c:416:9: warning: mutex 'mu2' is still held at the end of function
thread-safety-trylock.c:412:38: note: mutex acquired here
thread-safety-trylock.c:476:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:475:13: note: mutex acquired here
thread-safety-trylock.c:485:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:484:13: note: mutex acquired here
thread-safety-trylock.c:544:1: warning: mutex 'mu1' is not held on every path through here
thread-safety-trylock.c:540:30: note: mutex acquired here
thread-safety-trylock.c:561:1: warning: mutex 'mu1' is not held on every path through here
thread-safety-trylock.c:558:20: note: mutex acquired here
thread-safety-trylock.c:586:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:585:13: note: mutex acquired here
thread-safety-trylock.c:595:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:594:13: note: mutex acquired here
thread-safety-trylock.c:604:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:603:13: note: mutex acquired here
thread-safety-trylock.c:666:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:625:21: note: mutex acquired here
thread-safety-trylock.c:726:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:719:24: note: mutex acquired here
thread-safety-trylock.c:740:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:738:52: note: mutex acquired here
thread-safety-trylock.c:751:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:749:36: note: mutex acquired here
thread-safety-trylock.c:758:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:758:42: note: mutex acquired here
thread-safety-trylock.c:770:17: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:772:25: note: mutex acquired here
thread-safety-trylock.c:788:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:786:24: note: mutex acquired here
thread-safety-trylock.c:803:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:802:13: note: mutex acquired here
thread-safety-trylock.c:817:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:814:24: note: mutex acquired here
thread-safety-trylock.c:833:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:827:24: note: mutex acquired here
thread-safety-trylock.c:841:19: warning: returning pointer to variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-trylock.c:855:13: warning: mutex 'mu1' is not held on every path through here
thread-safety-trylock.c:854:21: note: mutex acquired here
thread-safety-trylock.c:869:13: warning: mutex 'mu1' is not held on every path through here
thread-safety-trylock.c:867:21: note: mutex acquired here
thread-safety-trylock.c:869:13: warning: mutex 'mu1' is not held on every path through here
thread-safety-trylock.c:862:24: note: mutex acquired here
thread-safety-trylock.c:878:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:877:13: note: mutex acquired here
thread-safety-trylock.c:883:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:882:13: note: mutex acquired here
thread-safety-trylock.c:888:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:887:13: note: mutex acquired here
thread-safety-trylock.c:895:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:892:49: note: mutex acquired here
thread-safety-trylock.c:905:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-trylock.c:906:23: warning: releasing mutex 'mu1' that was not held
thread-safety-trylock.c:923:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:916:24: note: mutex acquired here
thread-safety-trylock.c:932:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:927:37: note: mutex acquired here
thread-safety-trylock.c:951:38: warning: acquiring mutex 'mu1' that is already held
thread-safety-trylock.c:951:38: note: mutex acquired here
thread-safety-trylock.c:954:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-trylock.c:951:38: note: mutex acquired here
thread-safety-trylock.c:954:9: warning: mutex 'mu2' is still held at the end of function
thread-safety-trylock.c:951:38: note: mutex acquired here
thread-safety-trylock.c:965:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:956:57: note: mutex acquired here
thread-safety-trylock.c:979:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:975:47: note: mutex acquired here
thread-safety-trylock.c:987:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-trylock.c:983:49: note: mutex acquired here
 * check-error-end
 */
