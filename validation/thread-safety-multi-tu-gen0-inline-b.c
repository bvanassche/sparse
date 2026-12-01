/*
 * Calling a -include (gen-0) static inline function must preserve its normal
 * sparse diagnostics instead of muting them during sparse_initialize().
 */
void (*g0_fp)(struct g0_task *) = g0_helper_rcu;

/*
 * check-name: thread-safety-multi-tu-gen0-inline
 * check-command: sparse -Wno-decl -Wthread-safety -include ./thread-safety-multi-tu-gen0-inline.h $file
 *
 * check-error-start
thread-safety-multi-tu-gen0-inline-b.c: note: in included file (through builtin):
./thread-safety-multi-tu-gen0-inline.h:13:24: warning: incorrect type in argument 1 (different address spaces)
./thread-safety-multi-tu-gen0-inline.h:13:24:    expected struct g0_spinlock *lock
./thread-safety-multi-tu-gen0-inline.h:13:24:    got struct g0_spinlock [noderef] __rcu *
./thread-safety-multi-tu-gen0-inline.h:19:1: warning: mutex 'g0_global_mu' is still held at the end of function
./thread-safety-multi-tu-gen0-inline.h:18:19: note: mutex acquired here
 * check-error-end
 */
