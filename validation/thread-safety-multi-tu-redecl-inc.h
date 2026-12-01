struct __attribute__((capability("mutex"))) C12IncMu { int x; };
extern struct C12IncMu c12_inc_mu;
extern int c12_shared_x;
extern int c12_inc_guarded __attribute__((guarded_by(c12_inc_mu)));

/* Provenance in -include must survive ts_prov_clear() between TU 1 and TU 2 */
struct C12Holder { struct C12IncMu m; };
struct C12Obj {
	struct C12Holder *h;
	int val __attribute__((guarded_by(h->m)));
};
extern void c12_inc_lock(struct C12IncMu *m) __attribute__((acquire_capability(m)));
extern void c12_inc_unlock(struct C12IncMu *m) __attribute__((release_capability(m)));
extern void c12_inc_locked_fn(struct C12Obj *o) __attribute__((requires_capability(o->h->m)));

/* Forward-declared record and function in -include must be isolated across TUs */
struct C12FwdMu;
extern struct C12IncMu *c12_get_mu(void);
