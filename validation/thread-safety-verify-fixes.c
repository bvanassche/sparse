#include <limits.h>

struct __attribute__((capability("mutex"))) Mutex { int x; };
struct __attribute__((capability("mutex"), reentrant_capability)) ReentrantMutex { int x; };

static struct Mutex mu1, mu2, mu3, aux[7];
static struct ReentrantMutex rmu;

static int g1 __attribute__((guarded_by(mu1)));
static int g2 __attribute__((guarded_by(mu2)));
static int g_plain;

void lock(struct Mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct Mutex *m) __attribute__((release_capability(m)));
int try_int(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));
int try_a(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));
int try_b(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));
int try_zero(struct Mutex *m) __attribute__((try_acquire_capability(0, m)));
void *try_ptr(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));
int try_reent(struct ReentrantMutex *m) __attribute__((try_acquire_capability(1, m)));
int try_always_excl(struct Mutex *m)
	__attribute__((try_acquire_capability_range(INT_MIN, INT_MAX, m)));
int try_always_sh(struct Mutex *m)
	__attribute__((try_acquire_shared_capability_range(INT_MIN, INT_MAX, m)));
int try_multi(struct Mutex *m)
	__attribute__((try_acquire_capability_range(1, 1, m)))
	__attribute__((try_acquire_capability_range(2, 2, m)));
int try_multi_overlap(void)
	__attribute__((try_acquire_capability_range(1, 1, mu1)))
	__attribute__((try_acquire_capability_range(2, 2, mu1, mu2)));
int opaque1(int x);
int cond_fn(void);

static void cleanup_unlock(struct Mutex **mp) __attribute__((release_capability(*mp)));

/* C18: >64-case switch bundle collapsing preserves acquired/consumed/expr_ranges */
#define C18_CASE_INV(n, fn) \
	case (n): { int r = fn(&mu1); s = r; if (!r) return 0; unlock(&mu1); break; }
#define C18_CASE_OK(n, fn) \
	case (n): { int r = fn(&mu1); s = r; if (!r) return 0; break; }
#define C18_TEN(base, macro, fn) \
	macro((base) + 0, fn) macro((base) + 1, fn) macro((base) + 2, fn) \
	macro((base) + 3, fn) macro((base) + 4, fn) macro((base) + 5, fn) \
	macro((base) + 6, fn) macro((base) + 7, fn) macro((base) + 8, fn) \
	macro((base) + 9, fn)
#define C18_SEVENTY(macro, fn1, fn2) \
	C18_TEN(0, macro, fn1)  C18_TEN(10, macro, fn2) C18_TEN(20, macro, fn1) \
	C18_TEN(30, macro, fn2) C18_TEN(40, macro, fn1) C18_TEN(50, macro, fn2) \
	C18_TEN(60, macro, fn1)

static int c18_switch_70_invalid(int k) __attribute__((try_acquire_capability(1, mu1)))
{
	int s = 0;
	switch (k) {
	C18_SEVENTY(C18_CASE_INV, try_a, try_a)
	default:
		return 0;
	}
	return s;
}

static int c18_switch_70_valid(int k) __attribute__((try_acquire_capability(1, mu1)))
{
	int s = 0;
	switch (k) {
	C18_SEVENTY(C18_CASE_OK, try_a, try_a)
	default:
		return 0;
	}
	return s;
}

static int c18_switch_70_diff_callees_valid(int k) __attribute__((try_acquire_capability(1, mu1)))
{
	int s = 0;
	switch (k) {
	C18_SEVENTY(C18_CASE_OK, try_a, try_b)
	default:
		return 0;
	}
	return s;
}

static int c18_switch_70_diff_callees_invalid(int k) __attribute__((try_acquire_capability(1, mu1)))
{
	int s = 0;
	switch (k) {
	C18_SEVENTY(C18_CASE_INV, try_a, try_b)
	default:
		return 0;
	}
	return s;
}

/* C19: sibling range attributes for the same capability */
static int c19_multi_attr_leak(void) __attribute__((try_acquire_capability_range(1, 1, mu1)))
{
	int r = try_multi(&mu1);
	if (r == 2)
		unlock(&mu1);
	lock(&mu2);
	unlock(&mu2);
	return 0;
}

static int c19_multi_attr_valid(void) __attribute__((try_acquire_capability_range(1, 1, mu1)))
{
	int r = try_multi(&mu1);
	if (r == 2)
		unlock(&mu1);
	lock(&mu2);
	unlock(&mu2);
	return r;
}

static int c19_multi_attr_unlock_after_join_valid(void)
	__attribute__((try_acquire_capability_range(1, 1, mu1)))
{
	int r = try_multi(&mu1);
	if (r == 2)
		unlock(&mu1);
	lock(&mu2);
	unlock(&mu2);
	if (r == 1)
		unlock(&mu1);
	return 0;
}

static int c19_multi_overlap_partial_leak(void)
	__attribute__((try_acquire_capability_range(1, 1, mu1)))
{
	int r = try_multi_overlap();
	if (r == 1)
		unlock(&mu1);
	lock(&mu3);
	unlock(&mu3);
	return 0;
}

/* C20: post-mutation state in forker_split_cond() and forker_fork() */
static int c20_ternary_bare_nolock(int x) __attribute__((try_acquire_capability(1, mu1)))
{
	return x ? ((x = 0), 1) : try_int(&mu1);
}

static int c20_ternary_valid(int x) __attribute__((try_acquire_capability(1, mu1)))
{
	return x ? ((x = 0), 0) : try_int(&mu1);
}

static int c20_stmt_expr_and_fn(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int x = 1;
	return ({ x ? 1 : try_int(&mu1); }) && (x = 0, 1);
}

static int c20_logical_and_rhs_mutates(int x) __attribute__((try_acquire_capability(1, mu1)))
{
	return x && ((x = 0), (x ? try_int(&mu1) : 1));
}

static int c20_logical_or_rhs_mutates(int x) __attribute__((try_acquire_capability(1, mu1)))
{
	return x || ((x = 0), try_int(&mu1));
}

static int c20_binop_sibling_mutates(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int x = 1;
	return ({ x ? 1 : try_int(&mu1); }) + (x = 0);
}

/* C21: forker_merge_forks() (>64 return outcomes) preserves double-locks & reentrant leaks */
static int c21_double_locks_and_reent_leak_over64(void)
	__attribute__((requires_capability(mu1), requires_capability(rmu),
		       try_acquire_capability(1, mu2)))
{
	return (opaque1(try_int(&mu1)) +
		opaque1(try_int(&mu1)) +
		opaque1(try_int(&mu1)) +
		opaque1(try_int(&mu1)) +
		opaque1(try_reent(&rmu)) +
		opaque1(try_reent(&rmu)) +
		opaque1(try_reent(&rmu))) ? 0 : 0;
}

static int c21_distinct_branches_no_false_double_lock_over64(void)
	__attribute__((acquire_capability(aux[0], aux[1], aux[2], aux[3], aux[4], aux[5], aux[6]),
		       try_acquire_capability(1, mu1)))
{
	lock(&mu1);
	return (opaque1(cond_fn() ? try_always_excl(&aux[0]) : try_always_excl(&aux[0])) +
		opaque1(cond_fn() ? try_always_excl(&aux[1]) : try_always_excl(&aux[1])) +
		opaque1(cond_fn() ? try_always_excl(&aux[2]) : try_always_excl(&aux[2])) +
		opaque1(cond_fn() ? try_always_excl(&aux[3]) : try_always_excl(&aux[3])) +
		opaque1(cond_fn() ? try_always_excl(&aux[4]) : try_always_excl(&aux[4])) +
		opaque1(cond_fn() ? try_always_excl(&aux[5]) : try_always_excl(&aux[5])) +
		opaque1(cond_fn() ? try_always_excl(&aux[6]) : try_always_excl(&aux[6]))) ? 1 : 1;
}

/* C22: unconditional cleanup release of returned trylock */
static int c22_cleanup_comma_fn(void) __attribute__((try_acquire_capability(1, mu1)))
{
	struct Mutex *p __attribute__((cleanup(cleanup_unlock))) = &mu2;
	(void)p;
	lock(&mu1);
	return (try_int(&mu2), 1);
}

static int c22_cleanup_ternary_fn(void) __attribute__((try_acquire_capability(1, mu1)))
{
	struct Mutex *p __attribute__((cleanup(cleanup_unlock))) = &mu2;
	(void)p;
	lock(&mu1);
	return try_int(&mu2) ? 1 : (unlock(&mu1), 0);
}

static int c22_cleanup_kind_mismatch(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	struct Mutex *p __attribute__((cleanup(cleanup_unlock))) = &mu2;
	(void)p;
	lock(&mu1);
	return (c ? try_always_excl(&mu2) : try_always_sh(&mu2)), 1;
}

static int c22_cleanup_always_held_valid(void) __attribute__((try_acquire_capability(1, mu1)))
{
	struct Mutex *p __attribute__((cleanup(cleanup_unlock))) = &mu2;
	(void)p;
	lock(&mu1);
	return (try_always_excl(&mu2), 1);
}

static int c22_cleanup_plain_unheld_no_dup(void) __attribute__((try_acquire_capability(1, mu1)))
{
	struct Mutex *p __attribute__((cleanup(cleanup_unlock))) = &mu2;
	(void)p;
	lock(&mu1);
	return 1;
}

/* E26: domain mismatch in materialize_narrowed_trylocks() for negated trylocks */
static int e26_bool_neg_int_valid(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	_Bool fail = 1;
	if (c)
		fail = !try_int(&mu1);
	if (!fail) {
		g1 = 1;
		return 1;
	}
	return 0;
}

static int e26_int_neg_ptr_valid(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int fail = 1;
	if (c)
		fail = !try_ptr(&mu1);
	if (!fail) {
		g1 = 1;
		return 1;
	}
	return 0;
}

static int e26_bool_neg_zero_valid(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	_Bool ok = 0;
	if (c)
		ok = !try_zero(&mu1);
	if (ok) {
		g1 = 1;
		return 1;
	}
	return 0;
}

static int e26_bool_neg_reinterpret_valid(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	_Bool fail = 1;
	if (c)
		fail = !(unsigned int)try_int(&mu1);
	if (!fail) {
		g1 = 1;
		return 1;
	}
	return 0;
}

static int e26_bool_neg_int_invalid(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	_Bool fail = 1;
	if (c)
		fail = !try_int(&mu1);
	if (fail) {
		g1 = 1;
		return 0;
	}
	return 1;
}

/* E27: materialize_narrowed_trylocks() infeasibility stops dead pure block */
static int e27_contradictory_alias_valid(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r1 = try_int(&mu1);
	int r2 = r1;
	if (r1 == 0) {
		if (r2 != 0) {
			g1 = 1;
			return 1;
		}
		return 0;
	}
	return 1;
}

/* E28: irreducible cycle entry preserves var_ranges and consumed_attrs */
static int e28_irred_cycle_valid(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = try_int(&mu1);
	if (r)
		return 1;
	if (c)
		goto L2;
L1:
	if (c)
		return 0;
L2:
	c = 1;
	goto L1;
}

static int e28_irred_cycle_unlocked_ret_r_invalid(int c)
	__attribute__((try_acquire_capability(1, mu1)))
{
	int r = try_int(&mu1);
	if (!r)
		return 0;
	unlock(&mu1);
	if (c)
		goto L2;
L1:
	if (c)
		return r;
L2:
	c = 1;
	goto L1;
}

static int e28_irred_cycle_unchecked_leak(int c) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = try_int(&mu1);
	(void)r;
	if (c)
		goto L2;
L1:
	if (c)
		return 0;
L2:
	c = 1;
	goto L1;
}

/* E29: no duplicate -Wthread-safety-pointer diagnostics on ternary/comma returns */
static int *e29_nested_ternary_ret(int a, int b) __attribute__((try_acquire_capability(1, mu1)))
{
	lock(&mu1);
	return a ? (b ? &g2 : &g_plain) : &g_plain;
}

static int *e29_nested_comma_ret(void) __attribute__((try_acquire_capability(1, mu1)))
{
	lock(&mu1);
	return (0, (0, &g2));
}

static int *e29_ternary_with_assign_ret(int a) __attribute__((try_acquire_capability(1, mu1)))
{
	int *p;
	lock(&mu1);
	return a ? (p = &g2) : &g_plain;
}

/* C13: 3-way &&/|| short-circuit returns including nested && */
static int c13_or3_nested_ok(int f1, int f2)
	__attribute__((try_acquire_capability(1, mu1)))
{
	return (f1 && try_a(&mu1)) || (f2 && try_b(&mu1)) || try_int(&mu1);
}

static int c13_and3_ok(int f1, int f2)
	__attribute__((try_acquire_capability(1, mu1)))
{
	return f1 && f2 && try_a(&mu1);
}

static int c13_and3_bad(int f1, int f2)
	__attribute__((try_acquire_capability(1, mu1)))
{
	return f1 && f2 && !try_a(&mu1);
}

/* C14: per-state mat_attr_cov isolation across branches */
static int try_pair(struct Mutex *a, struct Mutex *b)
	__attribute__((try_acquire_capability(1, a)))
	__attribute__((try_acquire_capability(1, b)));

static int c14_mat_attr_cov_branch_bug(int c)
	__attribute__((try_acquire_capability(1, mu1)))
	__attribute__((try_acquire_capability(1, mu2)))
{
	int r = try_pair(&mu1, &mu2);
	if (c) {
		if (r)
			return 1;
		return 0;
	} else {
		if (r) {
			unlock(&mu2);
			return 1;
		}
		return 0;
	}
}

/* E10: !/_Bool range trylock, EXPR_STATEMENT wrapper, return (x += 1) */
static int e10_bool_not_zero_ok(void)
	__attribute__((try_acquire_capability(1, mu1)))
{
	_Bool ok = !try_zero(&mu1);
	if (ok)
		return 1;
	return 0;
}

static int e10_stmt_expr_ok(void)
	__attribute__((try_acquire_capability(1, mu1)))
{
	int r = ({ int _tmp = !try_zero(&mu1); _tmp; });
	return r;
}

static int e10_add_assign_ok(void)
	__attribute__((try_acquire_capability(1, mu1)))
{
	int x = try_zero(&mu1);
	if (x == 0)
		return (x += 1);
	return 0;
}

/*
 * check-name: thread-safety callee trylock verifier bug fixes (C18-C22, E26-E29)
 * check-command: sparse -Wno-decl -Wthread-safety -Wthread-safety-pointer -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-verify-fixes.c:59:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-fixes.c:51:56: note: mutex acquired here
thread-safety-verify-fixes.c:92:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-fixes.c:84:69: note: mutex acquired here
thread-safety-verify-fixes.c:103:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-fixes.c:98:26: note: mutex acquired here
thread-safety-verify-fixes.c:137:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-fixes.c:132:34: note: mutex acquired here
thread-safety-verify-fixes.c:137:9: warning: mutex 'mu2' is still held at the end of function
thread-safety-verify-fixes.c:132:34: note: mutex acquired here
thread-safety-verify-fixes.c:143:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-fixes.c:141:58: note: mutex acquired here
thread-safety-verify-fixes.c:154:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-fixes.c:151:54: note: mutex acquired here
thread-safety-verify-fixes.c:159:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-fixes.c:157:62: note: mutex acquired here
thread-safety-verify-fixes.c:164:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-fixes.c:162:61: note: mutex acquired here
thread-safety-verify-fixes.c:170:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-fixes.c:167:59: note: mutex acquired here
thread-safety-verify-fixes.c:170:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-fixes.c:170:34: note: mutex acquired here
thread-safety-verify-fixes.c:178:9: warning: mutex 'rmu' is still held at the end of function
thread-safety-verify-fixes.c:176:24: note: mutex acquired here
thread-safety-verify-fixes.c:178:32: warning: acquiring mutex 'mu1' that is already held
thread-safety-verify-fixes.c:176:24: note: mutex acquired here
thread-safety-verify-fixes.c:179:32: warning: acquiring mutex 'mu1' that is already held
thread-safety-verify-fixes.c:176:24: note: mutex acquired here
thread-safety-verify-fixes.c:180:32: warning: acquiring mutex 'mu1' that is already held
thread-safety-verify-fixes.c:176:24: note: mutex acquired here
thread-safety-verify-fixes.c:181:32: warning: acquiring mutex 'mu1' that is already held
thread-safety-verify-fixes.c:176:24: note: mutex acquired here
thread-safety-verify-fixes.c:204:22: warning: releasing mutex 'mu2' that was not held
thread-safety-verify-fixes.c:212:22: warning: releasing mutex 'mu2' that was not held
thread-safety-verify-fixes.c:220:22: warning: releasing mutex 'mu2' using exclusive access, expected shared access
thread-safety-verify-fixes.c:223:58: note: mutex acquired here
thread-safety-verify-fixes.c:236:22: warning: releasing mutex 'mu2' that was not held
thread-safety-verify-fixes.c:297:17: warning: writing variable 'g1' requires holding mutex 'mu1' exclusively
thread-safety-verify-fixes.c:345:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-fixes.c:335:24: note: mutex acquired here
thread-safety-verify-fixes.c:359:17: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-fixes.c:353:24: note: mutex acquired here
thread-safety-verify-fixes.c:369:26: warning: returning pointer to variable 'g2' requires holding mutex 'mu2' exclusively
thread-safety-verify-fixes.c:375:25: warning: returning pointer to variable 'g2' requires holding mutex 'mu2' exclusively
thread-safety-verify-fixes.c:382:26: warning: returning pointer to variable 'g2' requires holding mutex 'mu2' exclusively
thread-safety-verify-fixes.c:401:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-fixes.c:401:34: note: mutex acquired here
thread-safety-verify-fixes.c:401:9: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-verify-fixes.c:399:24: note: mutex acquired here
thread-safety-verify-fixes.c:421:25: warning: expecting mutex 'mu2' to be held at the end of function
thread-safety-verify-fixes.c:411:24: note: mutex acquired here
 * check-error-end
 */
