#define __rcu __attribute__((noderef, address_space(__rcu)))

struct __attribute__((capability("mutex"))) g0r_mu { int x; };
extern struct g0r_mu g0r_m1, g0r_m2;
extern int g0r_trylock(struct g0r_mu *p) __attribute__((try_acquire_capability(1, p)));
extern void g0r_lock(struct g0r_mu *p) __attribute__((acquire_capability(p)));
extern void g0r_unlock(struct g0r_mu *p) __attribute__((release_capability(p)));

/* F3: gen-0 array_size provenance must survive TU1 expand_symbol_call() */
static const int g0r_guarded_n __attribute__((guarded_by(g0r_m1))) = 4;
typedef int (*g0r_vla_ptr_t)[g0r_guarded_n];
extern g0r_vla_ptr_t g0r_gp;
static inline unsigned long g0r_sizeof_helper(void)
{
	return sizeof(*g0r_gp);
}

/* F5: gen-0 inline address-taken in uncalled TU1 inline must keep TU2 diagnostics */
struct g0r_s { int x; };
struct g0r_t { struct g0r_s __rcu *p; };
extern void g0r_sink(struct g0r_s *p);
static inline void g0r_rcu_helper(struct g0r_t *t)
{
	g0r_sink(t->p);
}

/* F6: trivial-inline inspection must mute non-TS diagnostics and still run TS analysis */
static inline int g0r_wrap(int r, struct g0r_t *t)
{
	g0r_sink(t->p);
	g0r_lock(&g0r_m2);
	return r;
}
