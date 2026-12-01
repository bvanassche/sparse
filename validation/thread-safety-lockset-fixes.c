struct __attribute__((capability("mutex"))) mutex {
	int dummy;
};

static struct mutex m1, m2, m3, m4;
static int x1 __attribute__((guarded_by(m1)));
static int x2 __attribute__((guarded_by(m2)));
static int x3 __attribute__((guarded_by(m3)));
static int x4 __attribute__((guarded_by(m4)));
static int g_arr[4] __attribute__((guarded_by(m1)));
static int *g_pt __attribute__((pt_guarded_by(m1)));
struct guarded_pair {
	int f;
};
static struct guarded_pair g_s __attribute__((guarded_by(m1)));

struct obj {
	struct mutex mu;
	int val __attribute__((guarded_by(mu)));
};
static struct obj s1, s2;

struct wq {
	struct mutex lock;
	int data __attribute__((guarded_by(lock)));
};
struct ring {
	struct wq *head;
};
#define load_acquire(ptr) ({				\
	typeof(*(ptr)) __val;				\
	__asm__("" : "=r"(__val) : "m"(*(ptr)));	\
	__val;						\
})

static void lock(struct mutex *m) __attribute__((acquire_capability(m)));
static void lock_sh(struct mutex *m) __attribute__((acquire_shared_capability(m)));
static void unlock(struct mutex *m) __attribute__((release_capability(m)));
static void unlock_sh(struct mutex *m) __attribute__((release_shared_capability(m)));
static int trylock(struct mutex *m) __attribute__((try_acquire_capability(1, m)));
static void req(struct mutex *m) __attribute__((requires_capability(m)));
static void excl(struct mutex *m) __attribute__((locks_excluded(m)));
static void lock_idx1(struct mutex *m) __attribute__((exclusive_lock_function(1)));
static struct mutex *lr_param(struct mutex *m) __attribute__((lock_returned(m)));
static void lock_g(void) __attribute__((acquire_capability(m1)));
static void unlock_g(void) __attribute__((release_capability(m1)));
static void lock_out(struct mutex **out) __attribute__((acquire_capability(*out)));
static void assert_out(struct mutex **out) __attribute__((assert_capability(*out)));
static void read_out(struct mutex *const *out) __attribute__((requires_capability(*out)));
static void assert_sh_all(void) __attribute__((assert_shared_capability("*")));
static void assert_ex_all(void) __attribute__((assert_capability("*")));
static struct mutex *get_mu(struct mutex **pp);
static void side(void);
static void cleanup_unlock(struct mutex **mp) __attribute__((release_capability(*mp)));

/* ===== C11: Pointer-to-pointer alias expansion context ===== */

static void test_c11_capture_fn(void)
{
	struct mutex *p = &m1;
	struct mutex **pp = &p;
	struct mutex *q = *pp;
	p = &m2;
	lock(q);
	x2 = 1;		/* warn: m2 not held */
	unlock(q);
}

static void test_c11_capture_ok(void)
{
	struct mutex *p = &m1;
	struct mutex **pp = &p;
	struct mutex *q = *pp;
	p = &m2;
	lock(q);
	x1 = 1;
	unlock(&m1);
}

static void test_c11_deref_after_reassign(void)
{
	struct mutex *p = &m1;
	struct mutex **pp = &p;
	p = &m2;
	lock(*pp);
	x2 = 1;
	unlock(&m2);
}

static void test_c11_2hop_deref_after_reassign(void)
{
	struct mutex *p = &m1;
	struct mutex **pp = &p;
	struct mutex **qq = pp;
	p = &m2;
	lock(*qq);
	x2 = 1;
	x1 = 1;		/* warn: m1 not held */
	unlock(&m2);
}

static void test_c11_2hop_capture(void)
{
	struct mutex *p = &m1;
	struct mutex **pp = &p;
	p = &m2;
	struct mutex **qq = pp;
	p = &m3;
	struct mutex *r = *qq;
	p = &m4;
	lock(r);
	x3 = 1;
	x2 = 1;		/* warn: m2 not held */
	x4 = 1;		/* warn: m4 not held */
	unlock(&m3);
}

static void test_c11_triple_indirection(void)
{
	struct mutex *p = &m1;
	struct mutex *p2 = &m2;
	struct mutex **pp = &p;
	struct mutex ***ppp = &pp;
	struct mutex **q1 = *ppp;
	pp = &p2;
	p = &m3;
	lock(*q1);
	x3 = 1;
	unlock(&m3);
}

static void test_c11_cond_call_member_subscript(int c)
{
	struct mutex *p1 = &m1;
	struct mutex *p2 = &m2;
	struct mutex **pp1 = &p1;
	struct mutex **pp2 = &p2;
	struct mutex *q = *(c ? pp1 : pp2);
	p1 = &m3;
	p2 = &m4;
	lock(q);
	unlock(q);

	struct mutex *pa = &m1;
	struct mutex *qa = get_mu(&pa);
	pa = &m2;
	lock(qa);
	unlock(qa);

	struct obj *op = &s1;
	struct obj **opp = &op;
	struct obj *oq = *opp;
	op = &s2;
	lock(&oq->mu);
	oq->val = 1;
	s2.val = 1;	/* warn: s2.mu not held */
	unlock(&s1.mu);

	struct mutex *ps = &m1;
	struct mutex **pps = &ps;
	struct mutex *qs = pps[0];
	ps = &m2;
	lock(qs);
	unlock(qs);
}

static void test_c11_star_addrof_and_cleanup(void)
{
	struct mutex *p = &m1;
	struct mutex **pp = &p;
	struct mutex *q = *pp;
	p = &m2;
	lock(*&q);
	x1 = 1;
	unlock(&m1);

	{
		struct mutex *p2 = &m1;
		struct mutex **pp2 = &p2;
		struct mutex *g __attribute__((cleanup(cleanup_unlock))) = *pp2;
		(void)g;
		p2 = &m2;
		lock(&m1);
	}
}

/* ===== C12: Transitive and compound out-parameter invalidation ===== */

static void test_c12_2hop_and_3hop(void)
{
	struct mutex *p = &m1;
	struct mutex **pp = &p;
	struct mutex **qq = pp;
	lock_out(qq);
	x1 = 1;		/* warn: m1 not guaranteed held */
	unlock(p);

	struct mutex *r = &m2;
	struct mutex **rp = &r;
	struct mutex **rq = rp;
	struct mutex **rr = rq;
	assert_out(rr);
	x2 = 1;		/* warn: m2 not guaranteed held */
	unlock(r);
}

static void test_c12_phi_alias(int c)
{
	struct mutex *p1 = &m1;
	struct mutex *p2 = &m2;
	struct mutex **pp = &p1;
	if (c)
		pp = &p2;
	struct mutex **qq = pp;
	lock_out(qq);
	x1 = 1;		/* warn: m1 not guaranteed held */
	x2 = 1;		/* warn: m2 not guaranteed held */
	unlock(*qq);
}

static void test_c12_ternary_elvis_comma_cast_arith(int c)
{
	struct mutex *p = &m1;
	struct mutex *q = &m2;
	struct mutex **pp = &p;
	struct mutex **qp = &q;
	lock_out(c ? pp : qp);
	x1 = 1;		/* warn: m1 not held */
	x2 = 1;		/* warn: m2 not held */
	unlock(c ? p : q);

	struct mutex *p_e1 = &m1;
	struct mutex *p_e2 = &m2;
	struct mutex **pe1 = &p_e1;
	struct mutex **pe2 = &p_e2;
	lock_out(pe1 ?: pe2);
	x1 = 1;		/* warn: m1 not held */
	x2 = 1;		/* warn: m2 not held */
	unlock(*(pe1 ?: pe2));

	struct mutex *pc = &m1;
	struct mutex **ppc = &pc;
	lock_out((side(), ppc));
	x1 = 1;		/* warn: m1 not held */
	unlock(pc);

	struct mutex *pk = &m1;
	struct mutex **ppk = &pk;
	lock_out((struct mutex **)(void *)ppk);
	x1 = 1;		/* warn: m1 not held */
	unlock(pk);

	struct mutex *pa = &m1;
	struct mutex **ppa = &pa;
	lock_out(ppa + 0);
	x1 = 1;		/* warn: m1 not held */
	unlock(*(ppa + 0));

	struct mutex *pb = &m1;
	lock_out(0 + &pb);
	x1 = 1;		/* warn: m1 not held */
	unlock(*(0 + &pb));
}

static void test_c12_stmt_expr_assign_triple_const_cycle(int c)
{
	struct mutex *p1 = &m1;
	struct mutex **pp1 = &p1;
	struct mutex **tmp = (void *)0;
	lock_out(tmp = pp1);	/* warn: cannot resolve lock expression */
	(void)tmp;
	x1 = 1;		/* warn: m1 not held */

	struct mutex *p2 = &m1;
	struct mutex **pp2 = &p2;
	lock_out(({ pp2; }));
	x1 = 1;		/* warn: m1 not held */
	unlock(p2);

	struct mutex *p3 = &m1;
	struct mutex **pp3 = &p3;
	struct mutex ***ppp3 = &pp3;
	lock_out(*ppp3);
	x1 = 1;		/* warn: m1 not held */
	unlock(p3);

	/* const pointee must NOT invalidate alias */
	struct mutex *pc = &m1;
	lock(&m1);
	read_out(&pc);
	unlock(pc);

	/* cyclic alias chain must terminate */
	struct mutex *ca = &m1;
	struct mutex *cb = &m2;
	struct mutex **pa = &ca;
	struct mutex **pb = &cb;
	while (c--) {
		struct mutex **sw = pa;
		pa = pb;
		pb = sw;
	}
	lock_out(pa);
	x1 = 1;		/* warn: m1 not held */
	unlock(*pa);
}

/* ===== C13: Zero-argument calls must not leak callee parameter symbols ===== */

static void test_c13_zero_arg_calls(void)
{
	((void (*)(void))lock)();
	((void (*)(void))req)();
	((void (*)(void))unlock)();
	((void (*)(void))excl)();
	((void (*)(void))lock_idx1)();
	lock(((struct mutex *(*)(void))lr_param)());

	/* Valid 0-arg calls referencing global mutex still work */
	lock_g();
	x1 = 1;
	unlock_g();
}

static void test_c13_recursive_zero_arg(struct mutex *m)
	__attribute__((requires_capability(m)))
{
	((void (*)(void))test_c13_recursive_zero_arg)();
}

/* ===== E21: Canonical SSA def_id for unexpanded local aliases ===== */

static void test_e21_load_acquire_alias(struct ring *r1, struct ring *r2)
{
	struct wq *p = load_acquire(&r1->head);
	struct wq *q = p;
	lock(&q->lock);
	p = load_acquire(&r2->head);
	p->data = 1;	/* warn: p was reassigned */
	q->data = 2;	/* ok: q still holds original p */
	unlock(&q->lock);
}

static void test_e21_lock_before_copy_and_both_locked(struct ring *r1, struct ring *r2)
{
	struct wq *p = load_acquire(&r1->head);
	lock(&p->lock);
	struct wq *q = p;
	p = load_acquire(&r2->head);
	p->data = 1;	/* warn: p was reassigned */
	q->data = 2;	/* ok */
	lock(&p->lock);	/* ok: distinct SSA version, not double-lock */
	p->data = 3;	/* ok */
	unlock(&p->lock);
	unlock(&q->lock);
}

static void test_e21_loop_and_phi(struct ring *r1, struct ring *r2, int c, int n)
{
	struct wq *p;
	if (c)
		p = load_acquire(&r1->head);
	else
		p = load_acquire(&r2->head);
	lock(&p->lock);
	while (n--)
		p->data = 1;
	unlock(&p->lock);

	struct wq *p2 = load_acquire(&r1->head);
	struct wq *q2 = p2;
	lock(&p2->lock);
	if (c)
		p2 = load_acquire(&r2->head);
	p2->data = 1;	/* warn: p2 may have been reassigned */
	q2->data = 2;	/* ok: q2 unmodified */
	unlock(&q2->lock);

	struct wq *q3 = ({
		struct wq *inner = load_acquire(&r1->head);
		inner;
	});
	lock(&q3->lock);
	q3->data = 1;
	unlock(&q3->lock);
}

static void test_e21_param_reassign(struct wq *p, struct ring *r2)
	__attribute__((requires_capability(p->lock)))
{
	struct wq *q = p;
	p = load_acquire(&r2->head);
	p->data = 1;	/* warn: p was reassigned */
	q->data = 2;	/* ok: q still refers to entry p */
}

/* ===== E22: Read-only VLA cast expressions preserve local aliases ===== */

static void test_e22_readonly_vla_cast(void)
{
	struct mutex *p = &m1;
	lock(p);
	void *q = (int (*)[p != (void *)0 ? 4 : 8])0;
	void *q2 = (__attribute__((force)) int (*)[p != (void *)0 ? 2 : 6])0;
	(void)q;
	(void)q2;
	x1 = 1;
	unlock(p);
}

static void test_e22_mutating_vla_cast(void)
{
	struct mutex *p = &m1;
	lock(p);
	void *q = (int (*)[(p = &m2, 4)])0;
	(void)q;
	unlock(p);	/* warn: releasing 'p' not held + 'm1' still held */
}

static int test_e22_vla_cast_mod_in_loop(int c)
	__attribute__((try_acquire_capability(1, m1)))
{
	int r = trylock(&m1);
	if (!r)
		return 0;
	while (c--) {
		void *q = (int (*)[(r = 0, 4)])0;
		(void)q;
	}
	return r;	/* warn: m1 still held when returning 0 */
}

/* ===== E23: Universal shared lock "*" must not shadow concrete exclusive lock ===== */

static void test_e23_univ_shared_then_concrete_excl(void)
{
	assert_sh_all();
	lock(&m1);
	x1 = 1;		/* ok: m1 held exclusively */
	x2 = 1;		/* warn: m2 only shared via "*" */
	int v = x2;	/* ok: shared read */
	(void)v;
	unlock(&m1);
}

static void test_e23_concrete_excl_then_univ_shared(void)
{
	lock(&m1);
	assert_sh_all();
	x1 = 1;		/* ok */
	unlock(&m1);
}

static void test_e23_univ_excl_and_concrete_shared(void)
{
	assert_ex_all();
	lock_sh(&m1);
	x1 = 1;		/* ok: "*" held exclusively */
	unlock_sh(&m1);
}

static void test_e23_concrete_shared_then_univ_excl(void)
{
	lock_sh(&m1);
	assert_ex_all();
	x1 = 1;		/* ok: "*" held exclusively */
	unlock_sh(&m1);
}

/* ===== E24: Discarded non-volatile lvalue reads check guarded_by ===== */

static void test_e24_discarded_reads(int c)
{
	(void)x1;		/* warn */
	x1;			/* warn */
	(void)({ x1; });	/* warn */
	(void)(x1, 0);		/* warn */
	(void)(c ? x1 : 0);	/* warn */
	(void)*g_pt;		/* warn */
	(void)g_s;		/* warn */
	(void)g_s.f;		/* warn */

	/* Non-reads must NOT warn */
	(void)g_arr;
	(void)&x1;
	(void)sizeof(x1);

	/* Discarded reads with lock held must NOT warn */
	lock(&m1);
	(void)x1;
	x1;
	(void)({ x1; });
	(void)*g_pt;
	unlock(&m1);
}

static int test_e24_deref_nonnull_preserved(int *p)
	__attribute__((try_acquire_capability(1, m1)))
{
	(void)*p;
	if (!p)
		return 1;	/* warn: !p must not be pruned as dead */
	lock(&m1);
	return 1;
}

/* ===== C8: Nested loops with PHI local pointer ===== */
static void test_c8_nested_loop_phi(struct mutex *a, struct mutex *b, int n1, int n2, int c)
{
	struct mutex *p = c ? a : b;
	for (int i = 0; i < n1; i++) {
		for (int j = 0; j < n2; j++) {
			lock(p);
			unlock(p);
		}
		p = a;
	}
}

/* ===== C9: Distinct opaque def IDs across out-param, *pp, param inc, cond+loop ===== */
extern void init_mp(struct mutex **pp);
extern int take_mpp(struct mutex **pp);
extern void clobber_fn(void);

static void test_c9_double_outparam(void)
{
	struct mutex *p;
	init_mp(&p);
	lock(p);
	init_mp(&p);
	unlock(p);
}

static void test_c9_double_indirect(void)
{
	struct mutex *p = &m1;
	struct mutex **pp = &p;
	*pp = &m2;
	lock(p);
	*pp = &m1;
	unlock(p);
}

static void test_c9_param_inc(struct mutex *p)
{
	lock(p);
	p++;
	unlock(p);
}

static void test_c9_cond_loop_param(struct mutex *p, struct mutex *q, int c, int n)
{
	if (c)
		p = q;
	for (int i = 0; i < n; i++) {
		lock(p);
		p = q;
		unlock(p);
	}
}

/* ===== C10: VLA declaration & cast pointer escape ===== */
static void test_c10_vla_decl_escape(void)
{
	struct mutex *p = &m1;
	lock(&m1);
	int a[take_mpp(&p) + 1];
	(void)a;
	clobber_fn();
	unlock(p);
}

static void test_c10_vla_cast_escape(void *vp)
{
	struct mutex *p = &m1;
	lock(&m1);
	(void)(int (*)[take_mpp(&p) + 1])vp;
	clobber_fn();
	unlock(p);
}

/* ===== E6: &(*pp) and ppp[0] invalidation ===== */
static void test_e6_addrof_deref_and_sub(void)
{
	struct mutex *p = &m1;
	struct mutex **pp = &p;
	lock(&m1);
	init_mp(&(*pp));
	unlock(p);
}

static void test_e6_subscript_inv(void)
{
	struct mutex *p = &m1;
	struct mutex **pp = &p;
	struct mutex ***ppp = &pp;
	lock(&m1);
	init_mp(ppp[0]);
	unlock(p);
}

/* ===== E7: Re-entrant lock acquired after assert_capability leaks at exit ===== */
struct __attribute__((capability("mutex"), reentrant_capability)) rmutex {
	int dummy;
};
extern void rlock(struct rmutex *m) __attribute__((acquire_capability(m)));
extern void rassert(struct rmutex *m) __attribute__((assert_capability(m)));

static void test_e7_reentrant_assert_acquire(struct rmutex *rm)
{
	rassert(rm);
	rlock(rm);
}

/*
 * check-name: thread-safety lockset fixes (C11, C12, C13, E21, E22, E23, E24)
 * check-command: sparse -Wno-decl -Wno-vla -Wthread-safety -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-lockset-fixes.c:65:9: warning: writing variable 'x2' requires holding mutex 'm2' exclusively
thread-safety-lockset-fixes.c:98:9: warning: writing variable 'x1' requires holding mutex 'm1' exclusively
thread-safety-lockset-fixes.c:113:9: warning: writing variable 'x2' requires holding mutex 'm2' exclusively
thread-safety-lockset-fixes.c:114:9: warning: writing variable 'x4' requires holding mutex 'm4' exclusively
thread-safety-lockset-fixes.c:156:11: warning: writing variable 'val' requires holding mutex 's2.mu' exclusively
thread-safety-lockset-fixes.c:156:11: note: found near match 's1.mu'
thread-safety-lockset-fixes.c:195:9: warning: writing variable 'x1' requires holding mutex 'm1' exclusively
thread-safety-lockset-fixes.c:203:9: warning: writing variable 'x2' requires holding mutex 'm2' exclusively
thread-safety-lockset-fixes.c:216:9: warning: writing variable 'x1' requires holding mutex 'm1' exclusively
thread-safety-lockset-fixes.c:217:9: warning: writing variable 'x2' requires holding mutex 'm2' exclusively
thread-safety-lockset-fixes.c:228:9: warning: writing variable 'x1' requires holding mutex 'm1' exclusively
thread-safety-lockset-fixes.c:229:9: warning: writing variable 'x2' requires holding mutex 'm2' exclusively
thread-safety-lockset-fixes.c:237:9: warning: writing variable 'x1' requires holding mutex 'm1' exclusively
thread-safety-lockset-fixes.c:238:9: warning: writing variable 'x2' requires holding mutex 'm2' exclusively
thread-safety-lockset-fixes.c:244:9: warning: writing variable 'x1' requires holding mutex 'm1' exclusively
thread-safety-lockset-fixes.c:250:9: warning: writing variable 'x1' requires holding mutex 'm1' exclusively
thread-safety-lockset-fixes.c:256:9: warning: writing variable 'x1' requires holding mutex 'm1' exclusively
thread-safety-lockset-fixes.c:261:9: warning: writing variable 'x1' requires holding mutex 'm1' exclusively
thread-safety-lockset-fixes.c:270:17: warning: cannot resolve lock expression
thread-safety-lockset-fixes.c:272:9: warning: writing variable 'x1' requires holding mutex 'm1' exclusively
thread-safety-lockset-fixes.c:277:9: warning: writing variable 'x1' requires holding mutex 'm1' exclusively
thread-safety-lockset-fixes.c:284:9: warning: writing variable 'x1' requires holding mutex 'm1' exclusively
thread-safety-lockset-fixes.c:304:9: warning: writing variable 'x1' requires holding mutex 'm1' exclusively
thread-safety-lockset-fixes.c:312:31: warning: cannot resolve lock expression
thread-safety-lockset-fixes.c:313:30: warning: cannot resolve lock expression
thread-safety-lockset-fixes.c:314:33: warning: cannot resolve lock expression
thread-safety-lockset-fixes.c:315:31: warning: cannot resolve lock expression
thread-safety-lockset-fixes.c:316:36: warning: cannot resolve lock expression
thread-safety-lockset-fixes.c:317:13: warning: cannot resolve lock expression
thread-safety-lockset-fixes.c:328:54: warning: cannot resolve lock expression
thread-safety-lockset-fixes.c:339:10: warning: writing variable 'data' requires holding mutex 'p->lock' exclusively
thread-safety-lockset-fixes.c:339:10: note: found near match 'p->lock'
thread-safety-lockset-fixes.c:350:10: warning: writing variable 'data' requires holding mutex 'p->lock' exclusively
thread-safety-lockset-fixes.c:350:10: note: found near match 'p->lock'
thread-safety-lockset-fixes.c:375:11: warning: writing variable 'data' requires holding mutex 'p2->lock' exclusively
thread-safety-lockset-fixes.c:375:11: note: found near match 'p2->lock'
thread-safety-lockset-fixes.c:393:10: warning: writing variable 'data' requires holding mutex 'p->lock' exclusively
thread-safety-lockset-fixes.c:393:10: note: found near match 'p->lock'
thread-safety-lockset-fixes.c:417:15: warning: releasing mutex 'p' that was not held
thread-safety-lockset-fixes.c:418:1: warning: mutex 'm1' is still held at the end of function
thread-safety-lockset-fixes.c:414:13: note: mutex acquired here
thread-safety-lockset-fixes.c:430:9: warning: mutex 'm1' is still held at the end of function
thread-safety-lockset-fixes.c:423:24: note: mutex acquired here
thread-safety-lockset-fixes.c:440:9: warning: writing variable 'x2' requires holding mutex 'm2' exclusively
thread-safety-lockset-fixes.c:474:15: warning: reading variable 'x1' requires holding mutex 'm1'
thread-safety-lockset-fixes.c:475:9: warning: reading variable 'x1' requires holding mutex 'm1'
thread-safety-lockset-fixes.c:476:18: warning: reading variable 'x1' requires holding mutex 'm1'
thread-safety-lockset-fixes.c:477:16: warning: reading variable 'x1' requires holding mutex 'm1'
thread-safety-lockset-fixes.c:478:20: warning: reading variable 'x1' requires holding mutex 'm1'
thread-safety-lockset-fixes.c:479:16: warning: reading the value pointed to by 'g_pt' requires holding mutex 'm1'
thread-safety-lockset-fixes.c:480:15: warning: reading variable 'g_s' requires holding mutex 'm1'
thread-safety-lockset-fixes.c:481:15: warning: reading variable 'g_s' requires holding mutex 'm1'
thread-safety-lockset-fixes.c:502:17: warning: expecting mutex 'm1' to be held at the end of function
thread-safety-lockset-fixes.c:498:24: note: mutex acquired here
thread-safety-lockset-fixes.c:531:15: warning: releasing mutex 'p' that was not held
thread-safety-lockset-fixes.c:532:1: warning: mutex 'p' is still held at the end of function
thread-safety-lockset-fixes.c:529:13: note: mutex acquired here
thread-safety-lockset-fixes.c:541:15: warning: releasing mutex 'p' that was not held
thread-safety-lockset-fixes.c:542:1: warning: mutex 'p' is still held at the end of function
thread-safety-lockset-fixes.c:539:13: note: mutex acquired here
thread-safety-lockset-fixes.c:548:15: warning: releasing mutex 'p' that was not held
thread-safety-lockset-fixes.c:549:1: warning: mutex 'p' is still held at the end of function
thread-safety-lockset-fixes.c:546:13: note: mutex acquired here
thread-safety-lockset-fixes.c:555:27: warning: expecting mutex 'p' to be held at start of each loop
thread-safety-lockset-fixes.c:556:21: note: mutex acquired here
thread-safety-lockset-fixes.c:558:23: warning: releasing mutex 'p' that was not held
thread-safety-lockset-fixes.c:570:15: warning: releasing mutex 'p' that was not held
thread-safety-lockset-fixes.c:571:1: warning: mutex 'm1' is still held at the end of function
thread-safety-lockset-fixes.c:566:13: note: mutex acquired here
thread-safety-lockset-fixes.c:579:15: warning: releasing mutex 'p' that was not held
thread-safety-lockset-fixes.c:580:1: warning: mutex 'm1' is still held at the end of function
thread-safety-lockset-fixes.c:576:13: note: mutex acquired here
thread-safety-lockset-fixes.c:589:15: warning: releasing mutex 'p' that was not held
thread-safety-lockset-fixes.c:590:1: warning: mutex 'm1' is still held at the end of function
thread-safety-lockset-fixes.c:587:13: note: mutex acquired here
thread-safety-lockset-fixes.c:599:15: warning: releasing mutex 'p' that was not held
thread-safety-lockset-fixes.c:600:1: warning: mutex 'm1' is still held at the end of function
thread-safety-lockset-fixes.c:597:13: note: mutex acquired here
thread-safety-lockset-fixes.c:613:1: warning: mutex 'rm' is still held at the end of function
thread-safety-lockset-fixes.c:612:14: note: mutex acquired here
 * check-error-end
 */
