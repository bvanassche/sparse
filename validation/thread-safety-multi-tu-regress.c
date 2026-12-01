/*
 * Multi-TU isolation for -include records annotated with capability() and
 * TU-local acquired_before redeclarations on -include mutexes.
 */
extern struct mtu_ord_mu mtu_ord_a __attribute__((acquired_before(mtu_ord_b)));
struct __attribute__((capability("mutex"))) mtu_reg_lock;
static void tu1_lock(struct mtu_reg_lock *m) __attribute__((acquire_capability(m)));
static void tu1_unlock(struct mtu_reg_lock *m) __attribute__((release_capability(m)));

static void test_tu_local_order(struct mtu_reg_lock *lk)
{
	mtu_ord_lock(&mtu_ord_b);
	mtu_ord_lock(&mtu_ord_a);
	mtu_ord_unlock(&mtu_ord_a);
	mtu_ord_unlock(&mtu_ord_b);
	tu1_lock(lk);
	tu1_unlock(lk);
}

/*
 * check-name: thread-safety-multi-tu-regress
 * check-command: sparse -Wno-decl -Wthread-safety -include ./thread-safety-multi-tu-regress.h $file ./thread-safety-multi-tu-regress-b.c
 *
 * check-error-start
thread-safety-multi-tu-regress.c:13:21: warning: mutex 'mtu_ord_a' must be acquired before 'mtu_ord_b'
./thread-safety-multi-tu-regress-b.c:4:43: warning: 'guarded_by' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'struct mtu_reg_lock'
./thread-safety-multi-tu-regress-b.c:12:15: warning: reading variable 'tu2_bad_guarded' requires holding mutex 'tu2_not_cap'
 * check-error-end
 */
