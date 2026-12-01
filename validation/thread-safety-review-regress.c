struct __attribute__((capability("mutex"))) mutex { int dummy; };
void lock(struct mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct mutex *m) __attribute__((release_capability(m)));
int try_lock_zero(struct mutex *m) __attribute__((try_acquire_capability_range(0, 0, m)));
int trylock_r(struct mutex *m) __attribute__((try_acquire_capability_range(1, 2, m)));

/* 1. Self-referencing assignment in return must not drop return outcome */
static struct mutex m_self;
static int fn_self_assign_drop(struct mutex *m)
	__attribute__((try_acquire_capability_range(1, 1, m)))
{
	int x = 0;
	int r = try_lock_zero(&m_self);
	int b = (r == 0);
	return (x = (x + 1 + (b * 0)));
}

/* 2. Deep GNU Elvis operator ?: DAG must not blow up exponentially */
struct mutex *elvis_a, *elvis_b;
#define E1(x) ((x) ?: elvis_b)
#define E2(x) E1(E1(x))
#define E4(x) E2(E2(x))
#define E8(x) E4(E4(x))
#define E16(x) E8(E8(x))
#define E24(x) E16(E8(x))
static void test_elvis_dag(void)
{
	lock(E24(elvis_a));
	unlock(E24(elvis_a));
}

/* 3. Lock-order cycle warning must survive pass-1 trylock retry */
extern struct mutex cyc_m2;
struct mutex cyc_m1 __attribute__((acquired_before(cyc_m2)));
struct mutex cyc_m2 __attribute__((acquired_before(cyc_m1)));
struct mutex cyc_m3;

static void test_cycle_with_pass1_retry(int n)
{
	lock(&cyc_m1);
	unlock(&cyc_m1);
	int r = trylock_r(&cyc_m3);
	for (int i = 0; i < n; i++) {
		if (r == 1)
			unlock(&cyc_m3);
		else if (r == 2)
			unlock(&cyc_m3);
	}
}

/* 4. Unrecognized [[clang::...]] attributes must not warn under -Wunknown-attribute */
static void test_clang_fallthrough(int x)
{
	switch (x) {
	case 1:
		[[clang::fallthrough]];
	case 2:
		break;
	}
}

/* 5. >64-case switch with materialized trylock must not overflow bundles */
#define SW_CASE(i) \
	case i: \
		r = try_lock_zero(m); \
		if (r != 0) \
			r = -(i + 1); \
		break
#define SW_CASE8(base) \
	SW_CASE(base + 0); SW_CASE(base + 1); SW_CASE(base + 2); SW_CASE(base + 3); \
	SW_CASE(base + 4); SW_CASE(base + 5); SW_CASE(base + 6); SW_CASE(base + 7)
#define SW_CASE64(base) \
	SW_CASE8(base + 0); SW_CASE8(base + 8); SW_CASE8(base + 16); SW_CASE8(base + 24); \
	SW_CASE8(base + 32); SW_CASE8(base + 40); SW_CASE8(base + 48); SW_CASE8(base + 56)

static int test_large_switch_trylock(struct mutex *m, int k)
	__attribute__((try_acquire_capability_range(0, 0, m)))
{
	int r = -1;
	switch (k) {
	SW_CASE64(0);
	SW_CASE64(64);
	default:
		r = -999;
		break;
	}
	return r;
}

/* 6. Error in attribute expression must suppress cascading warnings on that decl */
static struct mutex attr_err_m;
static void test_attr_err_no_cascade(void)
	__attribute__((requires_capability(nonexistent_mutex)))
{
	lock(&attr_err_m);
}

/* 7. Overflowed pure exit block must still preserve pre_ret_lockset/state */
static struct mutex ov_held, ov_leak, ov_try;
#define OV_DECL(i) t_##i = 0
#define OV_DECL8(b) OV_DECL(b##0), OV_DECL(b##1), OV_DECL(b##2), OV_DECL(b##3), \
		    OV_DECL(b##4), OV_DECL(b##5), OV_DECL(b##6), OV_DECL(b##7)
#define OV_CASE(i) case 0x##i: t_##i = try_lock_zero(&ov_try); goto ov_out
#define OV_CASE8(b) \
	OV_CASE(b##0); OV_CASE(b##1); OV_CASE(b##2); OV_CASE(b##3); \
	OV_CASE(b##4); OV_CASE(b##5); OV_CASE(b##6); OV_CASE(b##7)

static int test_overflowed_pure_exit(int k)
	__attribute__((requires_capability(ov_held),
		       try_acquire_capability(1, ov_try)))
{
	int OV_DECL8(0), OV_DECL8(1), OV_DECL8(2), OV_DECL8(3),
	    OV_DECL8(4), OV_DECL8(5), OV_DECL8(6), OV_DECL8(7),
	    t_80 = 0;
	int r = 0;
	lock(&ov_leak);
	switch (k) {
	OV_CASE8(0); OV_CASE8(1); OV_CASE8(2); OV_CASE8(3);
	OV_CASE8(4); OV_CASE8(5); OV_CASE8(6); OV_CASE8(7);
	OV_CASE(80);
	default:
		goto ov_out;
	}
ov_out:
	return r;
}

/*
 * check-name: thread-safety review regressions (self-assign, elvis, cycle retry, switch, attr err)
 * check-command: sparse -std=c23 -Wno-decl -Wunknown-attribute -Wthread-safety -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-review-regress.c:93:44: error: undefined identifier 'nonexistent_mutex'
thread-safety-review-regress.c:15:9: warning: mutex 'm_self' is still held at the end of function
thread-safety-review-regress.c:13:30: note: mutex acquired here
thread-safety-review-regress.c:15:9: warning: expecting mutex 'm' to be held at the end of function
thread-safety-review-regress.c:10:24: note: mutex acquired here
thread-safety-review-regress.c:33:21: warning: cycle in acquired_before/after dependencies, starting with 'cyc_m2'
thread-safety-review-regress.c:45:31: warning: releasing mutex 'cyc_m3' that was not held
thread-safety-review-regress.c:47:31: warning: releasing mutex 'cyc_m3' that was not held
thread-safety-review-regress.c:125:9: warning: mutex 'ov_leak' is still held at the end of function
thread-safety-review-regress.c:116:13: note: mutex acquired here
thread-safety-review-regress.c:125:9: warning: mutex 'ov_try' is still held at the end of function
thread-safety-review-regress.c:118:9: note: mutex acquired here
 * check-error-end
 */
