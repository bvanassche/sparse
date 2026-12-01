struct __attribute__((capability("mutex"))) Mutex { int x; };
struct Mutex mu;
void lock(struct Mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct Mutex *m) __attribute__((release_capability(m)));
int cond(void);
void work(void);

/* 1. A non-capability argument is kept after the attribute warning. */
void lock_void(void *p) __attribute__((acquire_capability(p)));
void noncap_leak(void *p)
{
	lock_void(p);
}

/* 2. noreturn through a typedef'd function type and a nested pointer. */
typedef void nr_fn_t(void) __attribute__((noreturn));
struct nr_ops { nr_fn_t *die; };
void noreturn_typedef_ptr(nr_fn_t *fp)
{
	lock(&mu);
	if (cond())
		fp();
	else
		unlock(&mu);
}
void noreturn_member(struct nr_ops *ops)
{
	lock(&mu);
	if (cond())
		ops->die();
	else
		unlock(&mu);
}
void noreturn_ptr_ptr(void (**fpp)(void) __attribute__((noreturn)))
{
	lock(&mu);
	if (cond())
		(*fpp)();
	else
		unlock(&mu);
}

/* 3. A join at a label is reported at the first statement after the label. */
void label_join(void)
{
	if (cond())
		goto out;
	lock(&mu);
out:
	work();
}
void label_on_compound(void)
{
	if (cond())
		goto out;
	lock(&mu);
out:
	{
		work();
	}
}

/* 4. A do-while loop mismatch is reported at the first body statement. */
void do_loop(void)
{
	do {
		work();
		lock(&mu);
	} while (cond());
	unlock(&mu);
}

/* 5. Paths that join at the end of a loop body without increment. */
void while_two_paths(int n)
{
	while (n--) {
		if (cond())
			lock(&mu);
		else
			work();
	}
}
void for_ever_two_paths(void)
{
	for (;;) {
		if (cond())
			lock(&mu);
		else
			work();
	}
}
void while_single_path(int n)
{
	while (n--) {
		work();
		lock(&mu);
	}
}

/* 6. A 'continue' predecessor is a loop iteration mismatch. */
void do_continue_first(int c)
{
	do {
		if (c) {
			lock(&mu);
			continue;
		}
	} while (c);
}
void do_continue_second(int c)
{
	do {
		if (c) {
			lock(&mu);
			continue;
		}
		work();
	} while (c);
}
void do_continue_unlocked(void)
{
	do {
		work();
		if (cond())
			continue;
		lock(&mu);
	} while (cond());
	work();
}
void while_break(int n)
{
	while (n--) {
		if (cond()) {
			lock(&mu);
			break;
		}
		work();
	}
	work();
}

/*
 * check-name: thread-safety Clang parity for attribute args, noreturn and join diagnostics
 * check-command: sparse -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-clang-parity.c:9:40: warning: 'acquire_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'void *'
thread-safety-clang-parity.c:13:1: warning: mutex 'p' is still held at the end of function
thread-safety-clang-parity.c:12:18: note: mutex acquired here
thread-safety-clang-parity.c:50:9: warning: mutex 'mu' is not held on every path through here
thread-safety-clang-parity.c:48:13: note: mutex acquired here
thread-safety-clang-parity.c:59:17: warning: mutex 'mu' is not held on every path through here
thread-safety-clang-parity.c:56:13: note: mutex acquired here
thread-safety-clang-parity.c:67:17: warning: expecting mutex 'mu' to be held at start of each loop
thread-safety-clang-parity.c:68:21: note: mutex acquired here
thread-safety-clang-parity.c:76:17: warning: mutex 'mu' is not held on every path through here
thread-safety-clang-parity.c:78:29: note: mutex acquired here
thread-safety-clang-parity.c:85:9: warning: mutex 'mu' is not held on every path through here
thread-safety-clang-parity.c:87:29: note: mutex acquired here
thread-safety-clang-parity.c:94:17: warning: expecting mutex 'mu' to be held at start of each loop
thread-safety-clang-parity.c:96:21: note: mutex acquired here
thread-safety-clang-parity.c:108:18: warning: mutex 'mu' is not held on every path through here
thread-safety-clang-parity.c:105:29: note: mutex acquired here
thread-safety-clang-parity.c:118:18: warning: expecting mutex 'mu' to be held at start of each loop
thread-safety-clang-parity.c:114:29: note: mutex acquired here
thread-safety-clang-parity.c:123:17: warning: expecting mutex 'mu' to be held at start of each loop
thread-safety-clang-parity.c:126:21: note: mutex acquired here
thread-safety-clang-parity.c:127:22: warning: expecting mutex 'mu' to be held at start of each loop
thread-safety-clang-parity.c:126:21: note: mutex acquired here
thread-safety-clang-parity.c:129:1: warning: mutex 'mu' is still held at the end of function
thread-safety-clang-parity.c:126:21: note: mutex acquired here
thread-safety-clang-parity.c:139:9: warning: mutex 'mu' is not held on every path through here
thread-safety-clang-parity.c:134:29: note: mutex acquired here
 * check-error-end
 */
