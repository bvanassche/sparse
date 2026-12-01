#ifndef THREAD_SAFETY_MULTI_TU_H
#define THREAD_SAFETY_MULTI_TU_H

struct __attribute__((capability("mutex"))) ts_mtu_mutex {
	int x;
};

struct ts_mtu_obj {
	struct ts_mtu_mutex mu;
	int val __attribute__((guarded_by(mu)));
};

extern void ts_mtu_lock(struct ts_mtu_obj *o)
	__attribute__((acquire_capability(o->mu)));
extern void ts_mtu_unlock(struct ts_mtu_obj *o)
	__attribute__((release_capability(o->mu)));
extern int ts_mtu_trylock(struct ts_mtu_obj *o)
	__attribute__((try_acquire_capability(1, o->mu)));
extern void ts_mtu_req(struct ts_mtu_obj *o)
	__attribute__((requires_capability(o->mu)));

#endif
