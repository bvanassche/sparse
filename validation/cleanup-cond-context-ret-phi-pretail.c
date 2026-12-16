#define __cleanup(fn) __attribute__((cleanup(fn)))
extern void touch(void);
static inline void cleanup_fn(int *p) { if (*p) touch(); }

int bad_pretail_phi_cbr(int x, int w, int c, int u, int flag, int z,
			volatile int *vp)
	__attribute__((context(0, -1)))
{
	int p0 __cleanup(cleanup_fn) = w;
	int p2 __cleanup(cleanup_fn) = c;
	int p1 __cleanup(cleanup_fn) = u;
	int r;

	if (!x)
		return 0;
	if (flag) {
		*vp = 1;
		r = c;
	} else if (z) {
		*vp = 2;
		r = 1;
	} else {
		*vp = 3;
		r = 2;
	}
	__context__(1);
	return r;
}

int good_pretail_phi_nonzero(int x, int w, int c, int u, int flag, int z,
			     volatile int *vp)
	__attribute__((context(0, -1)))
{
	int p0 __cleanup(cleanup_fn) = w;
	int p2 __cleanup(cleanup_fn) = c;
	int p1 __cleanup(cleanup_fn) = u;
	int r;

	if (!x)
		return 0;
	if (flag) {
		*vp = 1;
		r = c | 1;
	} else if (z) {
		*vp = 2;
		r = 1;
	} else {
		*vp = 3;
		r = 2;
	}
	__context__(1);
	return r;
}

/*
 * check-name: cleanup-cond-context-ret-phi-pretail
 * check-command: sparse -Wcontext -Wno-decl $file
 *
 * check-error-start
cleanup-cond-context-ret-phi-pretail.c:26:9: warning: context imbalance in 'bad_pretail_phi_cbr' - wrong count at exit
 * check-error-end
 */
