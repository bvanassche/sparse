#define CAPABILITY(x) __attribute__((capability(x)))
#define REENTRANT __attribute__((reentrant_capability))
#define GUARDED_BY(...) __attribute__((guarded_by(__VA_ARGS__)))
#define GUARDED_VAR __attribute__((guarded_var))
#define PT_GUARDED_BY(...) __attribute__((pt_guarded_by(__VA_ARGS__)))
#define PT_GUARDED_VAR __attribute__((pt_guarded_var))
#define ACQUIRED_BEFORE(...) __attribute__((acquired_before(__VA_ARGS__)))
#define ACQUIRED_AFTER(...) __attribute__((acquired_after(__VA_ARGS__)))
#define ACQUIRE(...) __attribute__((acquire_capability(__VA_ARGS__)))
#define ACQUIRE_SHARED(...) __attribute__((acquire_shared_capability(__VA_ARGS__)))
#define RELEASE(...) __attribute__((release_capability(__VA_ARGS__)))
#define RELEASE_SHARED(...) __attribute__((release_shared_capability(__VA_ARGS__)))
#define RELEASE_GENERIC(...) __attribute__((release_generic_capability(__VA_ARGS__)))
#define REQUIRES(...) __attribute__((requires_capability(__VA_ARGS__)))
#define REQUIRES_SHARED(...) __attribute__((requires_shared_capability(__VA_ARGS__)))
#define ASSERT_CAP(...) __attribute__((assert_capability(__VA_ARGS__)))
#define EXCLUDES(...) __attribute__((locks_excluded(__VA_ARGS__)))
#define LOCK_RETURNED(x) __attribute__((lock_returned(x)))
#define NO_TSA __attribute__((no_thread_safety_analysis))
#define __READ_ONCE(x) (*(const volatile __typeof__(x) *)&(x))
#define __WRITE_ONCE(x, val) do { *(volatile __typeof__(x) *)&(x) = (val); } while (0)

struct CAPABILITY("mutex") Mutex { int x; };
struct CAPABILITY("mutex") REENTRANT ReentrantMutex { int x; };

struct Mutex mu1;
struct Mutex mu2 ACQUIRED_AFTER(mu1);
extern struct Mutex cyc_b;
struct Mutex cyc_a ACQUIRED_BEFORE(cyc_b);
struct Mutex cyc_b ACQUIRED_BEFORE(cyc_a);
struct ReentrantMutex rmu;

void lock(struct Mutex *m) ACQUIRE(m);
void lock_shared(struct Mutex *m) ACQUIRE_SHARED(m);
void unlock(struct Mutex *m) RELEASE_GENERIC(m);
void unlock_excl(struct Mutex *m) RELEASE(m);
void unlock_shared(struct Mutex *m) RELEASE_SHARED(m);
void assert_held(struct Mutex *m) ASSERT_CAP(m);
void rlock(struct ReentrantMutex *m) ACQUIRE(m);
void runlock(struct ReentrantMutex *m) RELEASE(m);
void unlock_cleanup(struct Mutex *const *m) RELEASE(**m);
struct Mutex *get_mu1(void) LOCK_RETURNED(mu1);
void lock_idx(struct Mutex *m) ACQUIRE(1);
void unlock_idx(struct Mutex *m) RELEASE(1);

int g_a GUARDED_BY(mu1);
int *g_p PT_GUARDED_BY(mu1);
int g_any GUARDED_VAR;
int g_dual GUARDED_BY(mu1, mu2);
int g_r GUARDED_BY(rmu);

struct Named {
	struct Mutex nmu;
	int nx GUARDED_BY(nmu);
};

struct Outer {
	struct Mutex mu;
	struct Named narr[2];
	struct {
		int anon_val GUARDED_BY(mu);
	};
};

void req_mu1(void) REQUIRES(mu1);
void req_mu1_sh(void) REQUIRES_SHARED(mu1);
void excl_mu1(void) EXCLUDES(mu1);
void take_ptr(int *p);
void take_const_ptr(const int *p);
void req_wild(void) REQUIRES("*");

void test_basic(void)
{
	g_a = 1;
	(void)__READ_ONCE(g_a);
	__WRITE_ONCE(g_a, 2);
	*g_p = 1;
	g_any = 1;
	req_mu1();

	lock(&mu1);
	g_a = 1;
	(void)__READ_ONCE(g_a);
	__WRITE_ONCE(g_a, 2);
	*g_p = 1;
	g_any = 1;
	req_mu1();
	excl_mu1();
	lock(&mu1);
	unlock_shared(&mu1);
	unlock_excl(&mu1);
}

void test_lock_order_and_cycle(void)
{
	lock(&mu2);
	lock(&mu1);
	unlock(&mu1);
	unlock(&mu2);

	lock(&cyc_a);
	lock(&cyc_b);
	unlock(&cyc_b);
	unlock(&cyc_a);
}

void test_multi_guarded_by(void)
{
	(void)(g_dual == 0);
	g_dual = 1;
	lock(&mu1);
	(void)(g_dual == 0);
	g_dual = 2;
	lock(&mu2);
	g_dual = 3;
	unlock(&mu2);
	unlock(&mu1);
}

void test_reentrant_and_cleanup(int cond)
{
	rlock(&rmu);
	rlock(&rmu);
	g_r = 1;
	runlock(&rmu);
	g_r = 2;
	runlock(&rmu);
	g_r = 3;

	{
		struct Mutex *const __attribute__((cleanup(unlock_cleanup))) sc = &mu1;
		lock(sc);
		g_a = 42;
	}

	lock(get_mu1());
	g_a = 7;
	unlock(&mu1);

	lock_idx(&mu1);
	g_a = 8;
	unlock_idx(&mu1);

	if (cond)
		lock(&mu1);
	g_a = 9;
	if (cond)
		unlock(&mu1);
}

void test_nested_and_arrays(struct Outer *o)
{
	lock(&o->mu);
	o->anon_val = 1;
	unlock(&o->mu);

	lock(&o->narr->nmu);
	o->narr->nx = 1;
	o->narr[1].nx = 2;
	unlock(&o->narr->nmu);
}

int *test_pointer_warnings(int cond)
{
	take_ptr(&g_a);
	take_const_ptr(&g_a);
	take_ptr(g_p);
	if (cond)
		return &g_a;
	return g_p;
}

void test_wildcard_and_no_tsa(void) NO_TSA
{
	g_a = 1;
	req_wild();
}

void test_c23_attrs(void)
{
	struct [[clang::capability("mutex")]] M { int x; };
	extern struct M cm;
	extern int cv [[clang::guarded_by(cm)]];
	extern void cl(struct M *p) [[clang::acquire_capability(p)]];
	extern void cu(struct M *p) [[clang::release_capability(p)]];

	cv = 1;
	cl(&cm);
	cv = 2;
	cu(&cm);
}

/* Typedef guard struct + cleanup + redeclared constructor attrs (MOD_USERTYPE) */
typedef struct Mutex lock_mutex_t;
typedef struct { struct Mutex *lock; } class_mutex_t;

static inline class_mutex_t class_mutex_ctor(struct Mutex *l) NO_TSA
{
	class_mutex_t t = { .lock = l };
	return t;
}
static inline class_mutex_t class_mutex_ctor(lock_mutex_t *_T) ACQUIRE(_T);
static inline void class_mutex_cleanup(class_mutex_t **_T) NO_TSA RELEASE(*(struct Mutex **)_T) { }

static void test_typedef_guard(void)
{
	class_mutex_t g = class_mutex_ctor(&mu1),
		*u __attribute__((cleanup(class_mutex_cleanup))) = (void *)(unsigned long)&mu1;
	g_a = 1;
	(void)g;
	(void)u;
}

/* __builtin_unreachable() terminates CFG path */
static void test_unreachable_cfg(int c)
{
	lock(&mu1);
	switch (c) {
	case 0:
		break;
	default:
		unlock(&mu1);
		__builtin_unreachable();
	}
	g_a = 1;
	unlock(&mu1);
}

/* Function attributes do not back-propagate to earlier forward declarations */
static void fwd_req_mu1(void);
static void test_before_fwd_def(void)
{
	fwd_req_mu1();
}
static void fwd_req_mu1(void) REQUIRES(mu1)
{
	g_a = 1;
}
static void test_after_fwd_def(void)
{
	fwd_req_mu1();
}

/* Cyclic lock_returned (self & mutual) must not stack-overflow */
struct Mutex *lr_id(struct Mutex *m) LOCK_RETURNED(m);
extern struct Mutex *(*lr_self)(void);
struct Mutex *(*lr_self)(void) LOCK_RETURNED(lr_self());
extern struct Mutex *(*lr_mut_b)(void);
struct Mutex *(*lr_mut_a)(void) LOCK_RETURNED(lr_mut_b());
struct Mutex *(*lr_mut_b)(void) LOCK_RETURNED(lr_mut_a());
static void test_cyclic_lock_returned(void)
{
	lock(lr_id(lr_id(&mu1)));
	g_a = 1;
	unlock(&mu1);

	lock(lr_self());
	unlock(lr_self());
	lock(lr_mut_a());
	unlock(lr_mut_a());
}

/* Guarded reads yielded by GNU statement expressions */
static int test_stmt_expr_read(void)
{
	int v = ({ g_a; });
	int w = 0;
	(void)({ g_a; });
	lock(&mu1);
	w = ({ g_a; });
	unlock(&mu1);
	return v + w;
}

/* Loop-mutated aliases (loop exit, if+loop merge, nested loop, unmutated loop) */
static void test_loop_mutated_alias(struct Named *n1, struct Named *n2, int a, int b, int c)
{
	struct Named *p = n1;
	for (int i = 0; i < a; i++) {
		p = n2;
	}
	lock(&n1->nmu);
	p->nx = 1;
	unlock(&n1->nmu);

	struct Named *q = n1;
	if (a)
		goto join;
	while (b) {
		if (c)
			goto join;
		q = n2;
	}
join:
	lock(&n1->nmu);
	q->nx = 1;
	unlock(&n1->nmu);

	struct Named *r = n1;
	for (int i = 0; i < a; i++) {
		if (c) {
			for (int j = 0; j < b; j++)
				;
		}
		lock(&n1->nmu);
		r->nx = 1;
		unlock(&n1->nmu);
		r = n2;
	}

	struct Named *s = n1;
	if (a) {
		while (b) {
			lock(&n1->nmu);
			s->nx = 1;
			unlock(&n1->nmu);
		}
	}
	lock(&n1->nmu);
	s->nx = 2;
	unlock(&n1->nmu);
}

/* Duff's device and goto target inside if (0) after return */
static void test_duffs_and_if0_goto(int c, int n)
{
	switch (c) {
		do {
		case 0:
			g_a = 1;
		case 1:
			lock(&mu1);
			g_a = 2;
			unlock(&mu1);
		} while (--n > 0);
	}

	lock(&mu1);
	if (c)
		goto err;
	unlock(&mu1);
	return;
	if (0) {
	err:
		unlock(&mu1);
		g_a = 3;
		return;
	}
}

/* Named field and array of inline unnamed struct types */
struct InlineAnon {
	struct {
		struct Mutex mu;
		int val GUARDED_BY(mu);
	} sub;
	struct {
		struct Mutex mu;
		int val GUARDED_BY(mu);
	} arr[2];
};

static void test_inline_anon_struct(struct InlineAnon *s)
{
	lock(&s->sub.mu);
	s->sub.val = 1;
	unlock(&s->sub.mu);

	lock(&s->arr[1].mu);
	s->arr[1].val = 2;
	s->arr[0].val = 3;
	unlock(&s->arr[1].mu);
}

/* VLA typedef and for-init VLA guarded reads */
static void test_vla_guarded_reads(void)
{
	typedef int vla_t[g_a];
	lock(&mu1);
	vla_t a;
	typedef int vla_ok_t[g_a];
	unlock(&mu1);
	vla_ok_t b;
	(void)a;
	(void)b;

	for (int (*p)[g_a] = (void *)0; p; p = (void *)0)
		;
}

/* Redundant acquired_before + acquired_after must not emit duplicate warnings */
extern struct Mutex ord_b;
struct Mutex ord_a ACQUIRED_BEFORE(ord_b);
struct Mutex ord_b ACQUIRED_AFTER(ord_a);
static void test_redundant_before_after(void)
{
	lock(&ord_b);
	lock(&ord_a);
	unlock(&ord_a);
	unlock(&ord_b);
}

/* Escaped local pointer alias clobbered through indirect store */
static void test_escaped_ptr_alias(void)
{
	struct Mutex *p = &mu1;
	struct Mutex **pp = &p;
	*pp = &mu2;
	lock(p);
	g_a = 1;
	unlock(p);
}

/* asm goto leaving a cleanup scope does NOT run cleanup destructors (GCC semantics) */
static void asm_cleanup_unlock(struct Mutex **p) RELEASE(*p)
{
	unlock(*p);
}

static void test_asm_goto_cleanup_leak(void)
{
	{
		lock(&mu1);
		struct Mutex *g __attribute__((cleanup(asm_cleanup_unlock))) = &mu1;
		(void)g;
		g_a = 1;
		asm goto("" : : : : out);
		g_a = 2;
	}
out:
	return;
}

static void test_asm_goto_cleanup_unlocked(void)
{
	{
		lock(&mu1);
		struct Mutex *g __attribute__((cleanup(asm_cleanup_unlock))) = &mu1;
		(void)g;
		asm goto("" : : : : out);
		g_a = 1;
	}
out:
	g_a = 2;
}

/* Compound literals must traverse initializers for guarded reads and lock effects */
struct CLBox { int a; };
void take_clbox(struct CLBox *p);
static void test_compound_literals(void)
{
	struct CLBox s = (struct CLBox){ .a = g_a };
	(void)s;

	take_clbox(&(struct CLBox){ .a = (lock(&mu1), 1) });
	g_a = 1;
	unlock(&mu1);
}

/* &(*p), *arr_ptr, *fn_ptr: guarded_by reads vs non-deref pt_guarded_by */
int *ip_guarded GUARDED_BY(mu1);
int (*arr_ptr_guarded)[4] GUARDED_BY(mu1);
int (*arr_ptr_ptg)[4] PT_GUARDED_BY(mu1);
void (*fn_guarded)(void) GUARDED_BY(mu1);
void (*fn_ptg)(void) PT_GUARDED_BY(mu1);

static void test_addrof_decay_deref(void)
{
	int *p1 = &(*ip_guarded);
	int *p2 = *arr_ptr_guarded;
	int v1 = (*arr_ptr_guarded)[0];
	void (*f1)(void) = *fn_guarded;
	(&(*fn_guarded))();

	int *q1 = &(*g_p);
	int *q2 = *arr_ptr_ptg;
	void (*f2)(void) = *fn_ptg;
	int v2 = (*arr_ptr_ptg)[0];

	(void)p1; (void)p2; (void)v1; (void)f1;
	(void)q1; (void)q2; (void)f2; (void)v2;
}

/* sizeof(vla_t) / sizeof(vla_arr) do not re-evaluate; anonymous sizeof(int[e]) does */
int get_n_req(void) REQUIRES(mu1);
int get_n_lock(void) ACQUIRE(mu1);

static void test_vla_sizeof_and_proto(void)
{
	lock(&mu1);
	typedef int vla_sz_t[get_n_req()];
	int vla_arr[get_n_req()];
	unlock(&mu1);
	(void)sizeof(vla_sz_t);
	(void)sizeof(vla_arr);

	typedef int vla_lk_t[get_n_lock()];
	(void)sizeof(vla_lk_t);
	unlock(&mu1);

	/* Prototype parameter VLAs are not evaluated */
	void (*proto_fp)(int a[get_n_req()]) = (void *)0;
	(void)proto_fp;

	/* Anonymous VLA sizeof still evaluates its size expression */
	(void)sizeof(int[get_n_req()]);
}

/* Forward __label__ goto inside VLA size expression in a cleanup scope */
static void test_vla_label_cleanup(void)
{
	lock(&mu1);
	struct Mutex *g __attribute__((cleanup(asm_cleanup_unlock))) = &mu1;
	(void)g;
	int arr[({ __label__ l; goto l; l: 1; })];
	(void)arr;
	g_a = 1;
	(void)(int (*)[({ __label__ l2; goto l2; l2: 1; })])0;
	g_a = 2;
}

/* Escaped local pointer clobbered by TS_ELEM_CLEANUP */
static void rebind_cleanup(struct Named ***pp) { (void)pp; }
static void test_cleanup_clobber(struct Named *n1)
{
	lock(&n1->nmu);
	struct Named *p = n1;
	{
		struct Named **g __attribute__((cleanup(rebind_cleanup))) = &p;
		(void)g;
	}
	p->nx = 1;
	unlock(&n1->nmu);
}

/* Late &p escape must not clobber by-value ACQUIRE call args evaluated before call */
void escape_named_pp(struct Named **pp);
static void test_late_escape_acquire(struct Named *n1)
{
	struct Named *p = n1;
	lock(&p->nmu);
	n1->nx = 1;
	unlock(&n1->nmu);
	escape_named_pp(&p);
}

/* Compound SExpr with #undefined or lock_returned("") must be invalid, not leak #undefined */
struct Named *lr_empty_named(void) LOCK_RETURNED("");
static void test_undefined_compound_sexpr(struct Named *p, struct Mutex *arr, int i)
{
	lock(&(p++)->nmu);
	unlock(&(p++)->nmu);
	lock(&arr[i++]);
	unlock(&arr[i++]);
	lock(&lr_empty_named()->nmu);
	unlock(&lr_empty_named()->nmu);
}

/* Multi-case switch join must deduplicate identical warnings */
static void test_switch_join_dedup(int c)
{
	lock(&mu1);
	switch (c) {
	case 0:
		unlock(&mu1);
		break;
	case 1:
		break;
	case 2:
		break;
	case 3:
		break;
	default:
		break;
	}
	return;
}

/* GNU Elvis operator with comma condition static boolean pruning */
static int test_elvis_comma_pruning(void)
{
	int x = (lock(&mu1), 1) ?: (unlock(&mu1), 0);
	g_a = x;
	unlock(&mu1);
	int y = (lock(&mu1), 0) ?: (unlock(&mu1), 2);
	return y;
}

/* Unary '+' performs lvalue-to-rvalue read even when discarded */
short g_short GUARDED_BY(mu1);
static void test_unary_plus_read(void)
{
	+g_a;
	(void)+g_a;
	+g_short;
	(void)+g_short;
}

/* Inline-asm memory operands "=m" / "+m" / "m" check guarded access */
static void test_asm_memop(void)
{
	asm("" : "=m"(g_a));
	asm("" : "+m"(g_a));
	asm("" : : "m"(g_a));
}

/* __builtin_object_size is unevaluated */
static void test_builtin_object_size(void)
{
	(void)__builtin_object_size(ip_guarded, 0);
	(void)__builtin_object_size(g_p, 0);
	(void)__builtin_object_size(&g_a, 0);
}

/* Named inline unnamed-struct vs true anonymous struct member in translate_field_owner */
struct NamedInlineOwner {
	struct Mutex mu;
	struct {
		struct Mutex mu;
		int val GUARDED_BY(mu);
		struct NamedInlineInner {
			int ival GUARDED_BY(mu);
		} in;
	} sub;
	struct NamedInlineInner direct_in;
	struct {
		struct Mutex anon_mu;
		int anon_val GUARDED_BY(anon_mu);
	};
};
static void test_named_inline_unnamed_struct(struct NamedInlineOwner *o)
{
	lock(&o->mu);
	o->sub.val = 1;
	unlock(&o->mu);

	lock(&o->sub.mu);
	o->sub.val = 2;
	o->sub.in.ival = 2;
	o->direct_in.ival = 3;
	unlock(&o->sub.mu);

	lock(&o->anon_mu);
	o->anon_val = 4;
	unlock(&o->anon_mu);
}

/* asm goto with multiple labels skips cleanup destructors on the jump edges */
static void test_asm_goto_multi_label_no_cleanup(void)
{
	{
		struct Mutex *g __attribute__((cleanup(asm_cleanup_unlock))) = &mu1;
		(void)g;
		asm goto("" : : : : out1, out2);
		lock(&mu1);
	}
out1:
out2:
	return;
}

/* BeforeSet acquired_after check must not depend on TU function order */
struct Mutex ord_after_a;
struct Mutex ord_after_b ACQUIRED_AFTER(ord_after_a);
static void test_before_after_order_indep(void) REQUIRES(ord_after_b)
{
	lock(&ord_after_a);
	unlock(&ord_after_a);
}

/* 1-block self-loop must treat self-predecessor as a back-edge */
static void test_self_loop_block(int c)
{
	lock(&mu1);
again:
	if (c)
		goto again;
	g_a = 1;
	unlock(&mu1);
}

/* capability("") formats cleanly without falling back to "mutex" */
struct CAPABILITY("") EmptyCap { int x; };
struct EmptyCap ecap;
int g_ecap GUARDED_BY(ecap);
static void test_empty_capability_kind(void)
{
	g_ecap = 1;
}

/* Redeclaration inheritance: subscripts, mixed exclusive/shared, fp no-backprop, lock_returned */
static struct Mutex redecl_arr_a[2], redecl_arr_b[2];
void redecl_sub_req(void) __attribute__((requires_capability(redecl_arr_a[0])));
void redecl_sub_req(void) __attribute__((requires_capability(redecl_arr_b[1])));
static void test_redecl_sub_req(void)
{
	lock(&redecl_arr_b[1]);
	redecl_sub_req();
	unlock(&redecl_arr_b[1]);
}

static struct Mutex redecl_mix_mu;
void redecl_mix_req(void) __attribute__((requires_capability(redecl_mix_mu)));
void redecl_mix_req(void) __attribute__((requires_shared_capability(redecl_mix_mu)));
void redecl_mix_rel(void) __attribute__((release_capability(redecl_mix_mu)));
void redecl_mix_rel(void) __attribute__((release_shared_capability(redecl_mix_mu)));
static void test_redecl_mix_excl_sh(void)
{
	lock_shared(&redecl_mix_mu);
	redecl_mix_req();
	redecl_mix_rel();
}

extern void (*redecl_fp_noback)(void);
static void test_redecl_fp_noback_before(void)
{
	redecl_fp_noback();
}
void (*redecl_fp_noback)(void) __attribute__((requires_capability(redecl_mix_mu)));
static void test_redecl_fp_noback_after(void)
{
	redecl_fp_noback();
}

static struct Mutex redecl_lr_mu1, redecl_lr_mu2;
struct Mutex *redecl_lr_get(void);
void redecl_lr_use_fwd(void) __attribute__((requires_capability(redecl_lr_get())));
struct Mutex *redecl_lr_get(void) __attribute__((lock_returned(redecl_lr_mu1)));
struct Mutex *redecl_lr_get(void) __attribute__((lock_returned(redecl_lr_mu2)));
static void test_redecl_lr_prec_ok(void)
{
	lock(&redecl_lr_mu1);
	redecl_lr_use_fwd();
	unlock(&redecl_lr_mu1);
	lock(redecl_lr_get());
	unlock(&redecl_lr_mu1);
}
static void test_redecl_lr_prec_wrong(void)
{
	lock(&redecl_lr_mu2);
	redecl_lr_use_fwd();
	unlock(&redecl_lr_mu2);
}

/* Non-NO_TSA universal lock "*" test */
static void test_universal_lock_active(void)
{
	req_wild();
	lock(&mu1);
	req_wild();
	unlock(&mu1);
}

/* Stale provenance cleared on *(&gs) and constexpr guarded ternary */
struct C2Struct { int x GUARDED_BY(mu1); };
struct C2Struct c2_gs;
constexpr int c2_flag = 1;
static int test_c2_provenance(void)
{
	int a = (*(&c2_gs)).x;
	int b = (c2_flag ? c2_gs.x : 0);
	return a + b;
}

/* const T ** is a mutable pointer-to-pointer (escape & return checks) */
struct C4Named { struct Mutex nmu; int nx GUARDED_BY(nmu); };
extern const int *c4_gcp GUARDED_BY(mu1);
void c4_overwrite_const_ptr(const struct C4Named **pp);
static int test_c4_escape_const_pp(const struct C4Named *n1)
{
	const struct C4Named *p = n1;
	lock((struct Mutex *)&n1->nmu);
	c4_overwrite_const_ptr(&p);
	int v = p->nx;
	unlock((struct Mutex *)&n1->nmu);
	return v;
}
static const int **test_c4_ret_const_pp(void) REQUIRES_SHARED(mu1)
{
	return &c4_gcp;
}

/* Backward goto past cleanup variables runs destructors in LIFO order */
static struct Mutex c6_mu3;
static void test_c6_backward_goto_cleanup(int c)
{
	lock(&mu1);
	struct Mutex *g1 __attribute__((cleanup(asm_cleanup_unlock))) = &mu1;
	(void)g1;
retry:
	{}
	lock(&mu2);
	struct Mutex *g2 __attribute__((cleanup(asm_cleanup_unlock))) = &mu2;
	(void)g2;
	if (c) {
		lock(&c6_mu3);
		struct Mutex *g3 __attribute__((cleanup(asm_cleanup_unlock))) = &c6_mu3;
		(void)g3;
		goto retry;
	}
}

/* __builtin_expect does not clobber escaped pointer aliases */
void c8_escape_pp(struct C4Named **pp);
static void test_c8_expect_escaped(struct C4Named *s, int c)
{
	lock(&s->nmu);
	struct C4Named *p = s;
	if (__builtin_expect(!!c, 1))
		p->nx = 1;
	unlock(&s->nmu);
	c8_escape_pp(&p);
}

/* VLA cast context stays synchronized (both pure and side-effecting) */
int c9_clobber(void);
static void test_c9_vla_cast_sync(void)
{
	struct Mutex *p = &mu1;
	(void)(int (*)[p != (void *)0])0;
	lock(p);
	unlock(p);
}
static void test_c9_vla_cast_clobber(struct C4Named *s)
{
	struct C4Named *p = s;
	struct C4Named **pp = &p;
	(void)pp;
	lock(&p->nmu);
	(void)(int (*)[c9_clobber()])0;
	p->nx = 1;
	unlock(&s->nmu);
}

/* Distinct p = p->next SSA versions must not collapse to the same capability */
struct C10Node { struct C10Node *next; struct Mutex mu; int val GUARDED_BY(mu); };
static void test_c10_ssa_next(struct C10Node *head)
{
	struct C10Node *p = head;
	p = p->next;
	lock(&p->mu);
	p = p->next;
	p->val = 2;
	unlock(&p->mu);
}

/* Reentrant requires + release + acquire must verify re-acquire at exit */
static void test_c11_reentrant_exit(void) REQUIRES(rmu) RELEASE(rmu) ACQUIRE(rmu)
{
	runlock(&rmu);
}

/* Inline function with local VLA typedef clones typedefs cleanly */
static inline void c13_inline_vla(struct C4Named *s)
{
	struct C4Named *q = s;
	lock(&q->nmu);
	typedef int vla_t[q->nx];
	(void)sizeof(vla_t);
	unlock(&q->nmu);
}
static void test_c13_inline_vla(struct C4Named *s)
{
	c13_inline_vla(s);
}

/* __builtin_add_overflow_p 3rd argument is unevaluated */
static int test_e8_overflow_p_uneval(void)
{
	return __builtin_add_overflow_p(1, 2, g_a);
}

/* Diamond lock-order DAG emits one warning, unsigned/signed index match, bypassed decl */
static struct Mutex e9_a;
static struct Mutex e9_b ACQUIRED_AFTER(e9_a);
static struct Mutex e9_c ACQUIRED_AFTER(e9_a);
static struct Mutex e9_d ACQUIRED_AFTER(e9_b) ACQUIRED_AFTER(e9_c);
extern struct C4Named e9_arr[4];
extern int e9_trylock(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));
static void test_e9_misc(int c)
{
	lock(&e9_d);
	lock(&e9_a);
	unlock(&e9_a);
	unlock(&e9_d);

	lock(&e9_arr[0u].nmu);
	e9_arr[0].nx = 1;
	unlock(&e9_arr[0u].nmu);

	switch (c) {
		int err;
	case 1:
		err = e9_trylock(&mu1);
		if (err)
			unlock(&mu1);
		break;
	}
}

/* C23 _BitInt(8) switch does not integer-promote (case -1 matches 255) */
static int test_e10_bitint_switch(void) __attribute__((try_acquire_capability(1, mu1)))
{
	unsigned _BitInt(8) x = 255;
	switch (x) {
	case -1:
		return 1;
	default:
		lock(&mu1);
		return 1;
	}
}

/*
 * check-name: thread-safety core analysis
 * check-command: sparse -std=c23 -Wno-decl -Wno-vla -Wthread-safety -Wthread-safety-pointer -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-core.c:74:9: warning: writing variable 'g_a' requires holding mutex 'mu1' exclusively
thread-safety-core.c:75:15: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-core.c:76:9: warning: writing variable 'g_a' requires holding mutex 'mu1' exclusively
thread-safety-core.c:77:10: warning: writing the value pointed to by 'g_p' requires holding mutex 'mu1' exclusively
thread-safety-core.c:78:9: warning: writing variable 'g_any' requires holding any mutex exclusively
thread-safety-core.c:79:16: warning: calling function 'req_mu1' requires holding mutex 'mu1' exclusively
thread-safety-core.c:88:17: warning: cannot call function 'excl_mu1' while mutex 'mu1' is held
thread-safety-core.c:89:13: warning: acquiring mutex 'mu1' that is already held
thread-safety-core.c:81:13: note: mutex acquired here
thread-safety-core.c:90:22: warning: releasing mutex 'mu1' using shared access, expected exclusive access
thread-safety-core.c:81:13: note: mutex acquired here
thread-safety-core.c:91:20: warning: releasing mutex 'mu1' that was not held
thread-safety-core.c:90:22: note: mutex released here
thread-safety-core.c:28:21: warning: cycle in acquired_before/after dependencies, starting with 'cyc_b'
thread-safety-core.c:29:14: warning: cycle in acquired_before/after dependencies, starting with 'cyc_a'
thread-safety-core.c:97:13: warning: mutex 'mu1' must be acquired before 'mu2'
thread-safety-core.c:102:13: warning: mutex 'cyc_b' must be acquired before 'cyc_a'
thread-safety-core.c:109:16: warning: reading variable 'g_dual' requires holding at least one of 'mu1', 'mu2'
thread-safety-core.c:110:9: warning: writing variable 'g_dual' requires holding mutex 'mu1' exclusively
thread-safety-core.c:110:9: warning: writing variable 'g_dual' requires holding mutex 'mu2' exclusively
thread-safety-core.c:113:9: warning: writing variable 'g_dual' requires holding mutex 'mu2' exclusively
thread-safety-core.c:128:9: warning: writing variable 'g_r' requires holding mutex 'rmu' exclusively
thread-safety-core.c:146:9: warning: writing variable 'g_a' requires holding mutex 'mu1' exclusively
thread-safety-core.c:146:15: warning: mutex 'mu1' is not held on every path through here
thread-safety-core.c:145:21: note: mutex acquired here
thread-safety-core.c:148:23: warning: releasing mutex 'mu1' that was not held
thread-safety-core.c:159:19: warning: writing variable 'nx' requires holding mutex 'o->narr[1].nmu' exclusively
thread-safety-core.c:159:19: note: found near match 'o->narr->nmu'
thread-safety-core.c:165:19: warning: passing pointer to variable 'g_a' requires holding mutex 'mu1'
thread-safety-core.c:166:25: warning: passing pointer to variable 'g_a' requires holding mutex 'mu1'
thread-safety-core.c:167:18: warning: passing pointer 'g_p' requires holding mutex 'mu1'
thread-safety-core.c:169:25: warning: returning pointer to variable 'g_a' requires holding mutex 'mu1' exclusively
thread-safety-core.c:170:16: warning: returning pointer 'g_p' requires holding mutex 'mu1' exclusively
thread-safety-core.c:187:9: warning: writing variable 'cv' requires holding mutex 'cm' exclusively
thread-safety-core.c:241:20: warning: calling function 'fwd_req_mu1' requires holding mutex 'mu1' exclusively
thread-safety-core.c:257:13: warning: cannot resolve lock expression
thread-safety-core.c:258:15: warning: cannot resolve lock expression
thread-safety-core.c:259:13: warning: cannot resolve lock expression
thread-safety-core.c:260:15: warning: cannot resolve lock expression
thread-safety-core.c:266:20: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-core.c:268:18: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-core.c:283:10: warning: writing variable 'nx' requires holding mutex 'p->nmu' exclusively
thread-safety-core.c:283:10: note: found near match 'n1->nmu'
thread-safety-core.c:296:10: warning: writing variable 'nx' requires holding mutex 'q->nmu' exclusively
thread-safety-core.c:296:10: note: found near match 'n1->nmu'
thread-safety-core.c:306:18: warning: writing variable 'nx' requires holding mutex 'r->nmu' exclusively
thread-safety-core.c:306:18: note: found near match 'n1->nmu'
thread-safety-core.c:330:25: warning: writing variable 'g_a' requires holding mutex 'mu1' exclusively
thread-safety-core.c:346:17: warning: writing variable 'g_a' requires holding mutex 'mu1' exclusively
thread-safety-core.c:371:18: warning: writing variable 'val' requires holding mutex 's->arr[0].mu' exclusively
thread-safety-core.c:371:18: note: found near match 's->arr[1].mu'
thread-safety-core.c:378:27: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-core.c:387:23: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-core.c:398:13: warning: mutex 'ord_a' must be acquired before 'ord_b'
thread-safety-core.c:410:9: warning: writing variable 'g_a' requires holding mutex 'mu1' exclusively
thread-safety-core.c:431:9: warning: mutex 'mu1' is not held on every path through here
thread-safety-core.c:423:21: note: mutex acquired here
thread-safety-core.c:444:9: warning: writing variable 'g_a' requires holding mutex 'mu1' exclusively
thread-safety-core.c:444:15: warning: mutex 'mu1' is not held on every path through here
thread-safety-core.c:437:21: note: mutex acquired here
thread-safety-core.c:452:47: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-core.c:469:22: warning: reading variable 'ip_guarded' requires holding mutex 'mu1'
thread-safety-core.c:470:20: warning: reading variable 'arr_ptr_guarded' requires holding mutex 'mu1'
thread-safety-core.c:471:20: warning: reading variable 'arr_ptr_guarded' requires holding mutex 'mu1'
thread-safety-core.c:472:29: warning: reading variable 'fn_guarded' requires holding mutex 'mu1'
thread-safety-core.c:473:13: warning: reading variable 'fn_guarded' requires holding mutex 'mu1'
thread-safety-core.c:478:20: warning: reading the value pointed to by 'arr_ptr_ptg' requires holding mutex 'mu1'
thread-safety-core.c:506:35: warning: calling function 'get_n_req' requires holding mutex 'mu1' exclusively
thread-safety-core.c:532:10: warning: writing variable 'nx' requires holding mutex 'p->nmu' exclusively
thread-safety-core.c:532:10: note: found near match 'n1->nmu'
thread-safety-core.c:551:13: warning: cannot resolve lock expression
thread-safety-core.c:552:15: warning: cannot resolve lock expression
thread-safety-core.c:553:13: warning: cannot resolve lock expression
thread-safety-core.c:554:15: warning: cannot resolve lock expression
thread-safety-core.c:555:13: warning: cannot resolve lock expression
thread-safety-core.c:556:15: warning: cannot resolve lock expression
thread-safety-core.c:576:9: warning: mutex 'mu1' is not held on every path through here
thread-safety-core.c:562:13: note: mutex acquired here
thread-safety-core.c:593:10: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-core.c:594:16: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-core.c:595:10: warning: reading variable 'g_short' requires holding mutex 'mu1'
thread-safety-core.c:596:16: warning: reading variable 'g_short' requires holding mutex 'mu1'
thread-safety-core.c:602:23: warning: writing variable 'g_a' requires holding mutex 'mu1' exclusively
thread-safety-core.c:603:23: warning: writing variable 'g_a' requires holding mutex 'mu1' exclusively
thread-safety-core.c:604:24: warning: reading variable 'g_a' requires holding mutex 'mu1'
thread-safety-core.c:634:15: warning: writing variable 'val' requires holding mutex 'o->sub.mu' exclusively
thread-safety-core.c:640:21: warning: writing variable 'ival' requires holding mutex 'o->direct_in.NamedInlineOwner::mu' exclusively
thread-safety-core.c:640:21: note: found near match 'o->sub.mu'
thread-safety-core.c:667:13: warning: mutex 'ord_after_a' must be acquired before 'ord_after_b'
thread-safety-core.c:688:9: warning: writing variable 'g_ecap' requires holding 'ecap' exclusively
thread-safety-core.c:698:23: warning: calling function 'redecl_sub_req' requires holding mutex 'redecl_arr_a[0]' exclusively
thread-safety-core.c:710:23: warning: calling function 'redecl_mix_req' requires holding mutex 'redecl_mix_mu' exclusively
thread-safety-core.c:711:23: warning: releasing mutex 'redecl_mix_mu' using exclusive access, expected shared access
thread-safety-core.c:709:20: note: mutex acquired here
thread-safety-core.c:711:23: warning: releasing mutex 'redecl_mix_mu' that was not held
thread-safety-core.c:711:23: note: mutex released here
thread-safety-core.c:722:25: warning: calling function 'redecl_fp_noback' requires holding mutex 'redecl_mix_mu' exclusively
thread-safety-core.c:741:26: warning: calling function 'redecl_lr_use_fwd' requires holding mutex 'redecl_lr_mu1' exclusively
thread-safety-core.c:748:17: warning: calling function 'req_wild' requires holding wildcard '*' exclusively
thread-safety-core.c:750:17: warning: calling function 'req_wild' requires holding wildcard '*' exclusively
thread-safety-core.c:760:28: warning: reading variable 'x' requires holding mutex 'mu1'
thread-safety-core.c:761:33: warning: reading variable 'x' requires holding mutex 'mu1'
thread-safety-core.c:774:18: warning: reading variable 'nx' requires holding mutex 'p->nmu'
thread-safety-core.c:774:18: note: found near match 'n1->nmu'
thread-safety-core.c:780:17: warning: returning pointer to variable 'c4_gcp' requires holding mutex 'mu1' exclusively
thread-safety-core.c:831:10: warning: writing variable 'nx' requires holding mutex 'p->nmu' exclusively
thread-safety-core.c:831:10: note: found near match 's->nmu'
thread-safety-core.c:843:10: warning: writing variable 'val' requires holding mutex 'head->next->next->mu' exclusively
thread-safety-core.c:843:10: note: found near match 'head->next->mu'
thread-safety-core.c:844:15: warning: releasing mutex 'head->next->next->mu' that was not held
thread-safety-core.c:845:1: warning: mutex 'head->next->mu' is still held at the end of function
thread-safety-core.c:841:13: note: mutex acquired here
thread-safety-core.c:851:1: warning: expecting mutex 'rmu' to be held at the end of function
thread-safety-core.c:848:13: note: mutex acquired here
thread-safety-core.c:883:13: warning: mutex 'e9_a' must be acquired before 'e9_d'
thread-safety-core.c:907:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-core.c:902:56: note: mutex acquired here
 * check-error-end
 */
