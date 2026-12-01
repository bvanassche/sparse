struct __attribute__((capability("mutex"))) mutex { int x; };
struct __attribute__((capability("rw_semaphore"))) rwsem { int x; };

static inline void mutex_lock(struct mutex *m)
	__attribute__((acquire_capability(m)))
	__attribute__((no_thread_safety_analysis)) {}
static inline void mutex_unlock(struct mutex *m)
	__attribute__((release_capability(m)))
	__attribute__((no_thread_safety_analysis)) {}
static inline int mutex_lock_interruptible(struct mutex *m)
	__attribute__((try_acquire_capability_range(0, 2147483647, m)))
	__attribute__((no_thread_safety_analysis)) { return 0; }
static inline int mutex_trylock(struct mutex *m)
	__attribute__((try_acquire_capability(1, m)))
	__attribute__((no_thread_safety_analysis)) { return 1; }
static inline int mutex_lock_zero(struct mutex *m)
	__attribute__((try_acquire_capability(0, m)))
	__attribute__((no_thread_safety_analysis)) { return 0; }
static inline int down_read_trylock(struct rwsem *s)
	__attribute__((try_acquire_shared_capability(1, s)))
	__attribute__((no_thread_safety_analysis)) { return 1; }

static inline struct mutex *guard_init(struct mutex *m)
	__attribute__((acquire_capability(m)))
	__attribute__((lock_returned(m)))
	__attribute__((no_thread_safety_analysis))
{
	return m;
}
static inline void guard_cleanup(struct mutex **g)
	__attribute__((release_capability(**g)))
	__attribute__((no_thread_safety_analysis)) {}

int ext_cond(void);
long ext_prep(void);
void ext_sched(void);
void ext_fin(void);
void ext_abort(void) __attribute__((noreturn));

/* 1. __builtin_constant_p() folding in dead early-exit branch (wait_event) */
static void test_builtin_constant_p_wait_event(struct rwsem *s)
	__attribute__((acquire_shared_capability(s)))
{
	do {
		if (down_read_trylock(s))
			break;
		(void)({
			__label__ __out;
			long __ret = 0;
			for (;;) {
				long __int = ext_prep();
				if (down_read_trylock(s))
					break;
				if ((!__builtin_constant_p(2) || (2 & (1 | 256))) && __int) {
					__ret = __int;
					goto __out;
				}
				ext_sched();
				if (down_read_trylock(s))
					break;
			}
			ext_fin();
		__out:	__ret;
		});
	} while (0);
}

/* 2. const local RHS in trylock comparison (KUNIT_ASSERT_EQ pattern) */
static void test_const_local_trylock_cmp(struct mutex *m)
{
	int err = mutex_lock_zero(m);
	do {
		const typeof(err) __left = (err);
		const typeof(0) __right = (0);
		if (__builtin_expect(!!(__left == __right), 1))
			break;
		ext_abort();
	} while (0);
	mutex_unlock(m);
}

/* 3. Local __label__ inside statement expression must not fire outer cleanup */
static void test_stmt_expr_label_cleanup(struct mutex *m)
{
	struct mutex *_g __attribute__((cleanup(guard_cleanup))) = guard_init(m);
	(void)_g;
	(void)({
		__label__ __out;
		long __ret = 0;
		for (;;) {
			if (ext_cond())
				break;
			if (ext_prep()) {
				__ret = -1;
				goto __out;
			}
			ext_sched();
		}
		ext_fin();
	__out:	__ret;
	});
}

/* 4. Local pointer assigned from expr with ++/-- (#undefined) still matches */
struct node {
	struct mutex lock;
};
static struct node *get_node(int idx);

static void test_undef_rhs_local_var(struct node *arr[], unsigned int n)
{
	while (n) {
		struct node *p = arr[--n];
		mutex_lock(&p->lock);
		mutex_unlock(&p->lock);
	}
	for (int i = 0; i < 4; ) {
		struct node *q = get_node(i++);
		mutex_lock(&q->lock);
		mutex_unlock(&q->lock);
	}
}

/* 5. Loop back-edge with conditional re-acquisition */
static int test_back_edge_relock(struct mutex *m)
{
	int ret = mutex_lock_interruptible(m);
	if (ret)
		return ret;
	for (;;) {
		if (ext_cond())
			break;
		mutex_unlock(m);
		if (ext_cond())
			return -1;
		ret = mutex_lock_interruptible(m);
		if (ret)
			return ret;
	}
	mutex_unlock(m);
	return 0;
}

static int test_back_edge_trylock_bad(struct mutex *m)
{
	if (!mutex_trylock(m))
		return 0;
	for (;;) {
		if (ext_cond())
			break;
		mutex_unlock(m);
		if (ext_cond())
			continue;
		if (!mutex_trylock(m))
			break;
	}
	return 0;
}

/* 6. Bitwise (SYM_RESTRICT) enum return value in try_acquire_capability */
typedef unsigned int __attribute__((bitwise)) fault_t;
enum {
	FAULT_RETRY = (__attribute__((force)) fault_t)0x400,
	FAULT_ERR   = (__attribute__((force)) fault_t)0x100,
};

static fault_t test_bitwise_enum_trylock_ok(struct mutex *m)
	__attribute__((try_acquire_capability(0, m)))
{
	if (!mutex_trylock(m))
		return FAULT_RETRY;
	if (ext_cond()) {
		mutex_unlock(m);
		return FAULT_ERR;
	}
	return 0;
}

static fault_t test_bitwise_enum_trylock_bad(struct mutex *m)
	__attribute__((try_acquire_capability(0, m)))
{
	if (!mutex_trylock(m))
		return 0;
	return 0;
}

/* 7. goto to sibling or deeper scope must fire cleanup destructors */
static void test_sibling_and_deeper_goto_cleanup(struct mutex *m, int c)
{
	if (c) {
		struct mutex *_g __attribute__((cleanup(guard_cleanup))) = guard_init(m);
		(void)_g;
		goto sibling;
	}
	{
	sibling:
		;
	}
	{
		struct mutex *_g2 __attribute__((cleanup(guard_cleanup))) = guard_init(m);
		(void)_g2;
		goto deeper;
	}
	{
		{
		deeper:
			;
		}
	}
}

/* 8. Diamond phi-DAG in ts_vmap_collect_defs must not overflow worklist */
struct guarded_box {
	struct mutex lock;
	int arr[32] __attribute__((guarded_by(lock)));
};

static int *test_phi_dag_collect_defs(struct guarded_box *b)
	__attribute__((try_acquire_capability(1, b->lock)))
{
	int *p = b->arr;
	if (!mutex_trylock(&b->lock))
		return (void *)0;
	if (ext_cond()) p += 1; else p += 2;
	if (ext_cond()) p += 1; else p += 2;
	if (ext_cond()) p += 1; else p += 2;
	if (ext_cond()) p += 1; else p += 2;
	if (ext_cond()) p += 1; else p += 2;
	if (ext_cond()) p += 1; else p += 2;
	if (ext_cond()) p += 1; else p += 2;
	if (ext_cond()) p += 1; else p += 2;
	if (!p) {
		mutex_unlock(&b->lock);
		return (void *)0;
	}
	return p;
}

/*
 * check-name: thread-safety kernel patterns (wait_event, kunit, back-edge, bitwise enum, undef rhs)
 * check-command: sparse -Wno-decl -Wbitwise -Wthread-safety -Wthread-safety-pointer -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-kernel-patterns.c:148:18: warning: expecting mutex 'm' to be held at start of each loop
thread-safety-kernel-patterns.c:146:27: note: mutex acquired here
thread-safety-kernel-patterns.c:157:16: warning: mutex 'm' is not held on every path through here
thread-safety-kernel-patterns.c:146:27: note: mutex acquired here
thread-safety-kernel-patterns.c:183:17: warning: expecting mutex 'm' to be held at the end of function
thread-safety-kernel-patterns.c:180:24: note: mutex acquired here
 * check-error-end
 */
