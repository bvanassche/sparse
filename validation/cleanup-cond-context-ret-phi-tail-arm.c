#define __cleanup(fn) __attribute__((cleanup(fn)))
extern void touch(void);
static inline void cleanup_fn(int *p) { if (*p) touch(); }

int bad_phi_arm_first_unknown(int x, int y, int flag, int z, int c, int d,
			      volatile int *vp)
	__attribute__((context(0, -1)))
{
	int p __cleanup(cleanup_fn) = c;
	int r;

	if (!x)
		return 0;
	if (y)
		__context__(1);
	else
		__context__(1);
	if (flag) {
		*vp = 1;
		r = d | 1;
	} else if (z) {
		*vp = 2;
		r = c;
	} else {
		*vp = 3;
		r = 1;
	}
	return r;
}

int good_phi_arms_nonzero(int x, int y, int flag, int z, int c, int d,
			  volatile int *vp)
	__attribute__((context(0, -1)))
{
	int p __cleanup(cleanup_fn) = c;
	int r;

	if (!x)
		return 0;
	if (y)
		__context__(1);
	else
		__context__(1);
	if (flag) {
		*vp = 1;
		r = d | 1;
	} else if (z) {
		*vp = 2;
		r = c | 1;
	} else {
		*vp = 3;
		r = 1;
	}
	return r;
}

/*
 * check-name: cleanup-cond-context-ret-phi-tail-arm
 * check-command: sparse -Wcontext -Wno-decl $file
 *
 * check-error-start
cleanup-cond-context-ret-phi-tail-arm.c:15:17: warning: context imbalance in 'bad_phi_arm_first_unknown' - wrong count at exit
 * check-error-end
 */
