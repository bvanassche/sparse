/* Companion TU 2 for thread-safety-multi-tu-gen0-regress.c */
void (*g0r_tu2_fp)(struct g0r_t *) = g0r_rcu_helper;

void g0r_tu2_use_vla(void)
{
	g0r_vla_ptr_t p = (void *)0;
	(void)p;
}

/*
 * check-name: thread-safety-multi-tu-gen0-regress-b
 * check-command: sparse -Wno-decl -Wthread-safety -include ./thread-safety-multi-tu-gen0-regress.h $file
 *
 * check-error-start
thread-safety-multi-tu-gen0-regress-b.c: note: in included file (through builtin):
./thread-safety-multi-tu-gen0-regress.h:24:19: warning: incorrect type in argument 1 (different address spaces)
./thread-safety-multi-tu-gen0-regress.h:24:19:    expected struct g0r_s *p
./thread-safety-multi-tu-gen0-regress.h:24:19:    got struct g0r_s [noderef] __rcu *p
./thread-safety-multi-tu-gen0-regress.h:11:30: warning: reading variable 'g0r_guarded_n' requires holding mutex 'g0r_m1'
./thread-safety-multi-tu-gen0-regress.h:33:1: warning: mutex 'g0r_m2' is still held at the end of function
./thread-safety-multi-tu-gen0-regress.h:31:17: note: mutex acquired here
 * check-error-end
 */
