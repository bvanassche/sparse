struct __attribute__((capability("mutex"))) mutex {
	int dummy;
};

static struct mutex mu;
static int guarded __attribute__((guarded_by(mu)));

int trylock(struct mutex *m) __attribute__((try_acquire_capability(1, m)));
void unlock(struct mutex *m) __attribute__((release_capability(m)));

/*
 * 8-level 8-way const DAG: 8^8 = 16,777,216 paths without memoization.
 * With memoization and balanced binary trees (depth <= 64), this evaluates
 * in linear time and folds c8 == 1.
 */
void test_const_dag_folds(void)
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

	if (trylock(&mu) == (int)c8) {
		guarded = 1;
		unlock(&mu);
	}
}

/*
 * Deep 12-level 8-way const DAG (8^12 > 6.8e10 paths): exceeds depth limit
 * and bails out immediately without hanging.
 */
void test_const_dag_bailout(void)
{
	const unsigned int d0 = 1;
	const unsigned int d1 = ((d0 + d0) + (d0 + d0)) + ((d0 + d0) + (d0 + d0));
	const unsigned int d2 = ((d1 + d1) + (d1 + d1)) + ((d1 + d1) + (d1 + d1));
	const unsigned int d3 = ((d2 + d2) + (d2 + d2)) + ((d2 + d2) + (d2 + d2));
	const unsigned int d4 = ((d3 + d3) + (d3 + d3)) + ((d3 + d3) + (d3 + d3));
	const unsigned int d5 = ((d4 + d4) + (d4 + d4)) + ((d4 + d4) + (d4 + d4));
	const unsigned int d6 = ((d5 + d5) + (d5 + d5)) + ((d5 + d5) + (d5 + d5));
	const unsigned int d7 = ((d6 + d6) + (d6 + d6)) + ((d6 + d6) + (d6 + d6));
	const unsigned int d8 = ((d7 + d7) + (d7 + d7)) + ((d7 + d7) + (d7 + d7));
	const unsigned int d9 = ((d8 + d8) + (d8 + d8)) + ((d8 + d8) + (d8 + d8));
	const unsigned int d10 = ((d9 + d9) + (d9 + d9)) + ((d9 + d9) + (d9 + d9));
	const unsigned int d11 = ((d10 + d10) + (d10 + d10)) + ((d10 + d10) + (d10 + d10));
	const unsigned int d12 = ((d11 + d11) + (d11 + d11)) + ((d11 + d11) + (d11 + d11));

	if (trylock(&mu) == (int)d12)
		guarded = 2;
}

/*
 * Self-referential const initializer must terminate immediately without
 * treating 'self' as a compile-time constant.
 */
void test_self_ref_const(void)
{
	const int self = ((self + self) + (self + self)) +
			 ((self + self) + (self + self));

	if (trylock(&mu) == self)
		guarded = 3;
}

/*
 * C23 constexpr DAG inside an unevaluated ICE branch (0 && e8) must also
 * terminate in linear time via is_valid_ice_syntax() memoization.
 */
constexpr unsigned int e0 = 1;
constexpr unsigned int e1 = ((e0 ^ e0) + (e0 ^ e0)) + ((e0 ^ e0) + (e0 & e0));
constexpr unsigned int e2 = ((e1 ^ e1) + (e1 ^ e1)) + ((e1 ^ e1) + (e1 & e1));
constexpr unsigned int e3 = ((e2 ^ e2) + (e2 ^ e2)) + ((e2 ^ e2) + (e2 & e2));
constexpr unsigned int e4 = ((e3 ^ e3) + (e3 ^ e3)) + ((e3 ^ e3) + (e3 & e3));
constexpr unsigned int e5 = ((e4 ^ e4) + (e4 ^ e4)) + ((e4 ^ e4) + (e4 & e4));
constexpr unsigned int e6 = ((e5 ^ e5) + (e5 ^ e5)) + ((e5 ^ e5) + (e5 & e5));
constexpr unsigned int e7 = ((e6 ^ e6) + (e6 ^ e6)) + ((e6 ^ e6) + (e6 & e6));
constexpr unsigned int e8 = ((e7 ^ e7) + (e7 ^ e7)) + ((e7 ^ e7) + (e7 & e7));

int try_ice_dag(struct mutex *m)
	__attribute__((try_acquire_capability((0 && e8) ? 0 : 1, m)));

void test_ice_dag(void)
{
	if (try_ice_dag(&mu)) {
		guarded = 4;
		unlock(&mu);
	}
}

/*
 * Redeclaration capability matching with folded EXPR_VALUE expressions
 * (C1 regression: sizeof, __alignof__, offsetof, pointer equality).
 */
struct pair {
	int a;
	int b;
};

static struct mutex m_arr[16];
static int k;

void redecl_folded(void)
	__attribute__((requires_capability(m_arr[sizeof(k)])))
	__attribute__((requires_capability(m_arr[__alignof__(k)])))
	__attribute__((requires_capability(m_arr[__builtin_offsetof(struct pair, b)])))
	__attribute__((requires_capability(m_arr[((void *)0 == (void *)0)])));

void redecl_folded(void)
	__attribute__((requires_capability(m_arr[sizeof(int)])))
	__attribute__((requires_capability(m_arr[__alignof__(int)])))
	__attribute__((requires_capability(m_arr[sizeof(int)])))
	__attribute__((requires_capability(m_arr[1])));

/*
 * check-name: thread-safety constant DAG memoization and folded redecl args
 * check-command: sparse -std=c23 -Wthread-safety -Wno-decl $file
 *
 * check-error-start
thread-safety-const-dag.c:55:17: warning: writing variable 'guarded' requires holding mutex 'mu' exclusively
thread-safety-const-dag.c:68:17: warning: writing variable 'guarded' requires holding mutex 'mu' exclusively
 * check-error-end
 */
