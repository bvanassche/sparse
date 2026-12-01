/* C12: Cross-TU redeclaration must not bleed attributes into or out of -include headers */
struct __attribute__((capability("mutex"))) C12Tu1Mu { int x; };
extern struct C12Tu1Mu c12_tu1_mu;
extern int c12_shared_x __attribute__((guarded_by(c12_tu1_mu)));
extern int c12_inc_guarded;
extern void c12_cross_fn(void);

struct __attribute__((capability("mutex"))) C12FwdMu { int tu1_only; };
extern struct C12FwdMu c12_fwd_mu;
extern void c12_fwd_lock(struct C12FwdMu *m) __attribute__((acquire_capability(m)));
extern void c12_fwd_unlock(struct C12FwdMu *m) __attribute__((release_capability(m)));

extern struct C12IncMu *c12_get_mu(void) __attribute__((lock_returned(c12_inc_mu)));

static void c12_use_in_tu1(struct C12Obj *o)
{
	c12_cross_fn();
	c12_shared_x = 1;
	o->val = 1;
	c12_inc_locked_fn(o);
	c12_fwd_lock(&c12_fwd_mu);
	c12_fwd_unlock(&c12_fwd_mu);
	c12_inc_lock(c12_get_mu());
	c12_inc_guarded = 1;
	c12_inc_unlock(&c12_inc_mu);
}

/*
 * check-name: thread-safety multi-TU -include redeclaration isolation
 * check-command: sparse -Wno-decl -Wthread-safety -include ./thread-safety-multi-tu-redecl-inc.h $file thread-safety-multi-tu-redecl.h
 *
 * check-error-start
thread-safety-multi-tu-redecl.c:18:9: warning: writing variable 'c12_shared_x' requires holding mutex 'c12_tu1_mu' exclusively
thread-safety-multi-tu-redecl.c:19:10: warning: writing variable 'val' requires holding mutex 'o->h->m' exclusively
thread-safety-multi-tu-redecl.c:20:26: warning: calling function 'c12_inc_locked_fn' requires holding mutex 'o->h->m' exclusively
thread-safety-multi-tu-redecl.h:16:9: warning: writing variable 'c12_inc_guarded' requires holding mutex 'c12_inc_mu' exclusively
thread-safety-multi-tu-redecl.h:17:10: warning: writing variable 'val' requires holding mutex 'o->h->m' exclusively
thread-safety-multi-tu-redecl.h:18:26: warning: calling function 'c12_inc_locked_fn' requires holding mutex 'o->h->m' exclusively
thread-safety-multi-tu-redecl.h:20:9: warning: writing variable 'c12_inc_guarded' requires holding mutex 'c12_inc_mu' exclusively
thread-safety-multi-tu-redecl.h:21:23: warning: releasing mutex 'c12_inc_mu' that was not held
thread-safety-multi-tu-redecl.h:22:1: warning: mutex 'c12_get_mu()' is still held at the end of function
thread-safety-multi-tu-redecl.h:19:21: note: mutex acquired here
 * check-error-end
 */
