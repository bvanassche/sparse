#define __rcu __attribute__((noderef, address_space(__rcu)))
struct spinlock { int x; };
struct sighand { struct spinlock siglock; };
struct task { struct sighand __rcu *sighand; };
void spin_lock(struct spinlock *lock);

/*
 * Enabling thread-safety analysis must not report other diagnostics for an
 * inline function that is not called.
 */
static inline void uncalled_inline(struct task *t)
{
	spin_lock(&t->sighand->siglock);
}

static void called_fn(struct task *t)
{
	spin_lock(&t->sighand->siglock);
}
void (*fp)(struct task *) = called_fn;

/*
 * check-name: thread-safety does not add diagnostics for uncalled inline functions
 * check-command: sparse -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-uncalled-inline.c:18:21: warning: incorrect type in argument 1 (different address spaces)
thread-safety-uncalled-inline.c:18:21:    expected struct spinlock *lock
thread-safety-uncalled-inline.c:18:21:    got struct spinlock [noderef] __rcu *
 * check-error-end
 */
