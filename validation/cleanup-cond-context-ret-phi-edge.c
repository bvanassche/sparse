#define __cleanup(f) __attribute__((cleanup(f)))

static void free_ptr(void **p) { (void)p; }

static int good_locked_direct(int cond, int other)
	__attribute__((context(0, -1)))
{
	int ret = cond;

	__context__(1);
	if (cond)
		goto out;
	if (other)
		return 1;
	ret = 1;
out:
	return ret;
}

static int good_unlocked_direct(int cond, int other)
	__attribute__((context(0, -1)))
{
	int ret = cond;

	if (!cond)
		goto out;
	if (other) {
		__context__(1);
		return 1;
	}
	return 0;
out:
	return ret;
}

static int bad_unlocked_nonzero_direct(int cond, int other)
	__attribute__((context(0, -1)))
{
	int ret = cond;

	if (cond)
		goto out;
	if (other) {
		__context__(1);
		return 1;
	}
	ret = 0;
out:
	return ret;
}

static int bad_locked_zero_direct(int cond, int other)
	__attribute__((context(0, -1)))
{
	int ret = cond;

	__context__(1);
	if (!cond)
		goto out;
	if (other)
		return 1;
	ret = 1;
out:
	return ret;
}

static int good_locked_with_cleanup(int cond, int other, void *q)
	__attribute__((context(0, -1)))
{
	int ret = cond;

	__context__(1);
	if (cond) {
		void *p __cleanup(free_ptr) = q;
		(void)p;
		goto out;
	}
	if (other)
		return 1;
	ret = 1;
out:
	return ret;
}

static int bad_unlocked_with_cleanup(int cond, int other, void *q)
	__attribute__((context(0, -1)))
{
	int ret = cond;

	if (cond) {
		void *p __cleanup(free_ptr) = q;
		(void)p;
		goto out;
	}
	if (other) {
		__context__(1);
		return 1;
	}
	ret = 0;
out:
	return ret;
}

static int loop_self_phi(int n, int cond) __attribute__((context(0, -1)))
{
	int ret = 1;
	int i;

	for (i = 0; i < n; i++) {
		if (!ret)
			goto out;
		ret = cond;
	}
	if (ret)
		__context__(1);
out:
	return ret;
}

void touch(void);
int next_val(void);

static int bad_tail_cbr_phi_src(int a, int b)
	__attribute__((context(0, -1)))
{
	int ret = 0;

	if (a) {
		ret = b;
		goto out;
	}
	if (b) {
		__context__(1);
		ret = 1;
	}
out:
	if (!b) {
		touch();
		return 0;
	}
	return ret;
}

static int good_loop_redef_phi_src(int n, int init)
	__attribute__((context(0, -1)))
{
	int x = init;
	int ret = 1;
	int i;

	for (i = 0; i < n; i++) {
		if (!x && i == 0) {
			ret = x;
			x = next_val();
			break;
		}
		x = next_val();
	}
	if (ret) {
		__context__(1);
		return 1;
	}
	if (x) {
		touch();
		return ret;
	}
	return 0;
}

/*
 * check-name: cleanup-cond-context-ret-phi-edge
 * check-command: sparse -Wcontext -Wno-decl $file
 *
 * check-error-start
cleanup-cond-context-ret-phi-edge.c:36:12: warning: context imbalance in 'bad_unlocked_nonzero_direct' - wrong count at exit
cleanup-cond-context-ret-phi-edge.c:52:12: warning: context imbalance in 'bad_locked_zero_direct' - wrong count at exit
cleanup-cond-context-ret-phi-edge.c:85:12: warning: context imbalance in 'bad_unlocked_with_cleanup' - wrong count at exit
cleanup-cond-context-ret-phi-edge.c:137:9: warning: context imbalance in 'bad_tail_cbr_phi_src' - wrong count at exit
 * check-error-end
 */
