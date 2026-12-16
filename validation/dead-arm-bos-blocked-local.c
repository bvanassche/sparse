/*
 * In mode-1 conservative dead-branch probing, __builtin_object_size(buf + off)
 * with a blocked local variable must stay unfolded so live if/switch arms are
 * not misclassified as dead, while genuinely non-constant parameters still
 * fold to ~0ULL and silence the dead arm.
 */
#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise bw_t;

extern void sink(int);

void f_if_local(void)
{
	char buf[8];
	int off = 0;

	if (__builtin_object_size(buf + off, 0) == 8) {
		bw_t live_if = 1;
		sink(1);
		(void)live_if;
	} else {
		bw_t dead_if = 2;
		sink(2);
		(void)dead_if;
	}
}

void f_switch_local(void)
{
	char buf[8];
	int off = 0;

	switch (__builtin_object_size(buf + off, 0)) {
	case 8: {
		bw_t live_sw = 1;
		sink(3);
		(void)live_sw;
		break;
	}
	default: {
		bw_t dead_sw = 2;
		sink(4);
		(void)dead_sw;
		break;
	}
	}
}

void f_if_param(int off)
{
	char buf[8];

	if (__builtin_object_size(buf + off, 0) == 8) {
		bw_t dead_param = 1;
		sink(5);
		(void)dead_param;
	} else {
		bw_t live_param = 2;
		sink(6);
		(void)live_param;
	}
}

/*
 * check-name: dead-arm-bos-blocked-local
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
dead-arm-bos-blocked-local.c:18:32: warning: incorrect type in initializer (different base types)
dead-arm-bos-blocked-local.c:18:32:    expected restricted bw_t [usertype] live_if
dead-arm-bos-blocked-local.c:18:32:    got int
dead-arm-bos-blocked-local.c:22:32: warning: incorrect type in initializer (different base types)
dead-arm-bos-blocked-local.c:22:32:    expected restricted bw_t [usertype] dead_if
dead-arm-bos-blocked-local.c:22:32:    got int
dead-arm-bos-blocked-local.c:35:32: warning: incorrect type in initializer (different base types)
dead-arm-bos-blocked-local.c:35:32:    expected restricted bw_t [usertype] live_sw
dead-arm-bos-blocked-local.c:35:32:    got int
dead-arm-bos-blocked-local.c:41:32: warning: incorrect type in initializer (different base types)
dead-arm-bos-blocked-local.c:41:32:    expected restricted bw_t [usertype] dead_sw
dead-arm-bos-blocked-local.c:41:32:    got int
dead-arm-bos-blocked-local.c:58:35: warning: incorrect type in initializer (different base types)
dead-arm-bos-blocked-local.c:58:35:    expected restricted bw_t [usertype] live_param
dead-arm-bos-blocked-local.c:58:35:    got int
 * check-error-end
 */
