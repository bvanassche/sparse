/*
 * Under dead-branch probing (conservative_const_only == 1), a blocked local
 * or runtime parameter arg1 in __builtin_object_size() must not default to
 * type 0 and invert live/dead branch warning suppression.
 */
typedef int __attribute__((bitwise)) bw_t;
void sink(int);

void f_local_t2(char *p)
{
	int t = 2;

	if (__builtin_object_size(p, t) == 0) {
		bw_t live_branch = 1;
		(void)live_branch;
		sink(100);
	} else {
		bw_t dead_branch = 2;
		(void)dead_branch;
		sink(200);
	}
}

void f_local_t1(void)
{
	char buf[4];
	int t = 1;

	if (__builtin_object_size(buf, t) == 4) {
		bw_t a = 1;
		(void)a;
		sink(101);
	} else {
		bw_t b = 2;
		(void)b;
		sink(202);
	}
}

void f_param_t(char *p, int t)
{
	if (__builtin_object_size(p, t) == 0) {
		bw_t a = 1;
		(void)a;
		sink(103);
	} else {
		bw_t b = 2;
		(void)b;
		sink(204);
	}
}

/*
 * check-name: bos-nonconst-arg1-dead-branch
 * check-command: test-linearize -Wbitwise -Wno-decl $file
 *
 * check-output-ignore
 * check-error-start
bos-nonconst-arg1-dead-branch.c:14:36: warning: incorrect type in initializer (different base types)
bos-nonconst-arg1-dead-branch.c:14:36:    expected restricted bw_t [usertype] live_branch
bos-nonconst-arg1-dead-branch.c:14:36:    got int
bos-nonconst-arg1-dead-branch.c:18:36: warning: incorrect type in initializer (different base types)
bos-nonconst-arg1-dead-branch.c:18:36:    expected restricted bw_t [usertype] dead_branch
bos-nonconst-arg1-dead-branch.c:18:36:    got int
bos-nonconst-arg1-dead-branch.c:30:26: warning: incorrect type in initializer (different base types)
bos-nonconst-arg1-dead-branch.c:30:26:    expected restricted bw_t [usertype] a
bos-nonconst-arg1-dead-branch.c:30:26:    got int
bos-nonconst-arg1-dead-branch.c:34:26: warning: incorrect type in initializer (different base types)
bos-nonconst-arg1-dead-branch.c:34:26:    expected restricted bw_t [usertype] b
bos-nonconst-arg1-dead-branch.c:34:26:    got int
bos-nonconst-arg1-dead-branch.c:43:26: warning: incorrect type in initializer (different base types)
bos-nonconst-arg1-dead-branch.c:43:26:    expected restricted bw_t [usertype] a
bos-nonconst-arg1-dead-branch.c:43:26:    got int
bos-nonconst-arg1-dead-branch.c:47:26: warning: incorrect type in initializer (different base types)
bos-nonconst-arg1-dead-branch.c:47:26:    expected restricted bw_t [usertype] b
bos-nonconst-arg1-dead-branch.c:47:26:    got int
 * check-error-end
 */
