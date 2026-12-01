/* Companion TU 2 for thread-safety-multi-tu-regress.c: must NOT see TU 1's attrs */
struct mtu_reg_lock { int v; };
static struct mtu_reg_lock tu2_not_cap;
static int tu2_bad_guarded __attribute__((guarded_by(tu2_not_cap)));

static void test_tu2_no_order_leak(void)
{
	mtu_ord_lock(&mtu_ord_b);
	mtu_ord_lock(&mtu_ord_a);
	mtu_ord_unlock(&mtu_ord_a);
	mtu_ord_unlock(&mtu_ord_b);
	(void)tu2_bad_guarded;
}

/*
 * check-name: thread-safety-multi-tu-regress-b
 * check-command: sparse -Wno-decl -Wthread-safety -include ./thread-safety-multi-tu-regress.h $file
 *
 * check-error-start
thread-safety-multi-tu-regress-b.c:4:43: warning: 'guarded_by' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'struct mtu_reg_lock'
thread-safety-multi-tu-regress-b.c:12:15: warning: reading variable 'tu2_bad_guarded' requires holding mutex 'tu2_not_cap'
 * check-error-end
 */
