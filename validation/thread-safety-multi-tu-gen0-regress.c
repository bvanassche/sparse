void g0r_tu1_call_sizeof(void)
{
	(void)g0r_sizeof_helper();
}

static inline void g0r_tu1_unused_fp(void)
{
	void (*fp)(struct g0r_t *) = g0r_rcu_helper;
	(void)fp;
}

static inline void g0r_tu1_unused_wrap(struct g0r_t *t)
{
	int r = g0r_trylock(&g0r_m1);
	if (g0r_wrap(r, t))
		g0r_unlock(&g0r_m1);
}

/*
 * check-name: thread-safety-multi-tu-gen0-regress
 * check-command: sparse -Wno-decl -Wthread-safety -include ./thread-safety-multi-tu-gen0-regress.h $file ./thread-safety-multi-tu-gen0-regress-b.c
 *
 * check-error-start
thread-safety-multi-tu-gen0-regress.c:16:27: warning: releasing mutex 'g0r_m1' that was not held
./thread-safety-multi-tu-gen0-regress-b.c: note: in included file (through builtin):
./thread-safety-multi-tu-gen0-regress.h:24:19: warning: incorrect type in argument 1 (different address spaces)
./thread-safety-multi-tu-gen0-regress.h:24:19:    expected struct g0r_s *p
./thread-safety-multi-tu-gen0-regress.h:24:19:    got struct g0r_s [noderef] __rcu *p
./thread-safety-multi-tu-gen0-regress.h:11:30: warning: reading variable 'g0r_guarded_n' requires holding mutex 'g0r_m1'
./thread-safety-multi-tu-gen0-regress.h:33:1: warning: mutex 'g0r_m2' is still held at the end of function
./thread-safety-multi-tu-gen0-regress.h:31:17: note: mutex acquired here
 * check-error-end
 */
