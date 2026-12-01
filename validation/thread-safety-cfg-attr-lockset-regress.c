typedef struct __attribute__((capability("mutex"))) mutex {
	int x;
} mutex_t;

extern mutex_t mu;
void lock(mutex_t *m) __attribute__((acquire_capability(m)));
void unlock(mutex_t *m) __attribute__((release_capability(m)));

/* 1. Function-pointer capability variable acquired_before back-propagation */
typedef void (* __attribute__((capability("fncap"))) fn_cap_t)(void);
extern fn_cap_t fc1, fc2;
extern fn_cap_t fc1 __attribute__((acquired_before(fc2)));
void acq_fc(fn_cap_t c) __attribute__((acquire_capability(c)));
void rel_fc(fn_cap_t c) __attribute__((release_capability(c)));

static void test_fncap_order(void)
{
	acq_fc(fc2);
	acq_fc(fc1);
	rel_fc(fc1);
	rel_fc(fc2);
}

/* 2. Folded VLA comparisons must visit RHS (expr_ts_orig_index) */
static constexpr typeof(nullptr) g_np __attribute__((guarded_by(mu))) = nullptr;
static constexpr int g_zero __attribute__((guarded_by(mu))) = 0;

static void test_vla_folded_cmp_rhs(void)
{
	int a[nullptr == g_np];
	int b[g_np == nullptr];
	int c[(void *)0 == (void *)g_zero];
	int d[(void *)g_zero == (void *)0];
	(void)a;
	(void)b;
	(void)c;
	(void)d;
}

/* 3. Deep member-deref chain under 0 * ... must not blow TS_MAX_SE_STEPS */
struct P {
	struct P *p;
	int v;
};

static void test_deep_ptr_member_zero(struct P *s)
{
	if (0 * s->p->p->p->p->p->p->p->p->p->p->p->p->v)
		lock(&mu);
}

/*
 * check-name: thread-safety-cfg-attr-lockset-regress
 * check-command: sparse -std=gnu23 -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-cfg-attr-lockset-regress.c:19:15: warning: fncap 'fc1' must be acquired before 'fc2'
thread-safety-cfg-attr-lockset-regress.c:30:26: warning: reading variable 'g_np' requires holding mutex 'mu'
thread-safety-cfg-attr-lockset-regress.c:31:15: warning: reading variable 'g_np' requires holding mutex 'mu'
thread-safety-cfg-attr-lockset-regress.c:32:36: warning: reading variable 'g_zero' requires holding mutex 'mu'
thread-safety-cfg-attr-lockset-regress.c:33:23: warning: reading variable 'g_zero' requires holding mutex 'mu'
 * check-error-end
 */
