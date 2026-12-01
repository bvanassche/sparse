struct __attribute__((capability("mutex"))) C12Mutex { int x; };
extern struct C12Mutex c12_mu;
extern void c12_cross_fn(void) __attribute__((requires_capability(c12_mu)));

/* Redeclaring -include symbol in TU 2 must still inherit -include attrs, not TU 1's */
extern int c12_inc_guarded;

/* Completing -include forward struct in TU 2 must not trigger redefinition from TU 1 */
struct C12FwdMu { int tu2_a; int tu2_b; };
static int c12_fwd_check[sizeof(struct C12FwdMu) == 2 * sizeof(int) ? 1 : -1];

static void c12_use_in_tu2(struct C12Obj *o)
{
	(void)c12_fwd_check;
	c12_shared_x = 2; /* must NOT see TU 1's guarded_by(c12_tu1_mu) */
	c12_inc_guarded = 2; /* must still see -include's guarded_by(c12_inc_mu) */
	o->val = 2; /* must still preserve -include o->h->m provenance */
	c12_inc_locked_fn(o);
	c12_inc_lock(c12_get_mu()); /* must NOT inherit TU 1's lock_returned(c12_inc_mu) */
	c12_inc_guarded = 3;
	c12_inc_unlock(&c12_inc_mu);
}
