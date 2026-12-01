#define __rcu __attribute__((noderef, address_space(__rcu)))
struct g0_spinlock { int x; };
struct g0_sighand { struct g0_spinlock siglock; };
struct g0_task { struct g0_sighand __rcu *sighand; };
void g0_spin_lock(struct g0_spinlock *lock);

struct __attribute__((capability("mutex"))) g0_mu { int x; };
extern struct g0_mu g0_global_mu;
void g0_mu_lock(struct g0_mu *m) __attribute__((acquire_capability(m)));

static inline void g0_helper_rcu(struct g0_task *t)
{
	g0_spin_lock(&t->sighand->siglock);
}

static inline void g0_helper_ts_leak(void)
{
	g0_mu_lock(&g0_global_mu);
}
