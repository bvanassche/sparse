#include "thread-safety-multi-tu.h"

static void ts_mtu_use(struct ts_mtu_obj *o)
{
	ts_mtu_lock(o);
	o->val = 1;
	ts_mtu_req(o);
	ts_mtu_unlock(o);

	if (ts_mtu_trylock(o)) {
		o->val = 2;
		ts_mtu_req(o);
		ts_mtu_unlock(o);
	}
}

/*
 * check-name: thread-safety multi-TU extern struct-member capability isolation
 * check-command: sparse -Wno-decl -Wthread-safety $file $file
 */
