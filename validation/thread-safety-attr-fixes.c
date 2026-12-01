/*
 * Regression tests for thread-safety attribute fixes:
 * C7, C9, E6, E7, E8, E9, E10, E11, E13.
 */
struct __attribute__((capability("mutex"))) Mutex { int x; };
static struct Mutex m;
static int g_data __attribute__((guarded_by(m)));

static void lock(struct Mutex *mu) __attribute__((acquire_capability(mu)));
static void unlock(struct Mutex *mu) __attribute__((release_capability(mu)));

/* C7: typedef and typeof callables must not leak foreign parameter names */
typedef void (*cb_int_t)(int m);
typedef void (*cb_mu_t)(struct Mutex *m);
typedef void fn_int_t(int m);

static cb_int_t c7_cb1 __attribute__((requires_capability(m)));
extern fn_int_t c7_fn1 __attribute__((requires_capability(m)));
static fn_int_t *c7_fp1 __attribute__((requires_capability(m)));

extern void c7_proto(int m);
extern typeof(c7_proto) c7_tfn __attribute__((requires_capability(m)));
static typeof(&c7_proto) c7_tfp __attribute__((requires_capability(m)));
static typeof(c7_proto) *c7_tfp2 __attribute__((requires_capability(m)));

extern void c7_with_param(struct Mutex *m,
			  cb_int_t cb __attribute__((requires_capability(m))));
static void (*c7_direct_cb)(struct Mutex *local_mu)
	__attribute__((requires_capability(local_mu)));
extern cb_int_t c7_factory(struct Mutex *m)
	__attribute__((requires_capability(m)));

struct C7Struct {
	struct Mutex m;
	cb_mu_t op __attribute__((requires_capability(m)));
};

static void test_c7(struct C7Struct *s, struct Mutex *other)
{
	lock(&s->m);
	s->op(other);
	unlock(&s->m);

	lock(other);
	s->op(other);	/* requires holding s->m, not other */
	unlock(other);
	(void)c7_cb1;
	(void)c7_fp1;
	(void)c7_tfp;
	(void)c7_tfp2;
	(void)c7_direct_cb;
}

/* C9: 0-capability-arg attributes on fnptr members of capability/scoped_lockable records */
struct __attribute__((capability("mutex"))) CapOps {
	void (*lock)(void) __attribute__((acquire_capability()));
	void (*rlock)(void) __attribute__((acquire_shared_capability()));
	void (*unlock)(void) __attribute__((release_capability()));
	void (*runlock)(void) __attribute__((release_shared_capability()));
	void (*gunlock)(void) __attribute__((release_generic_capability()));
	int (*trylock)(void) __attribute__((try_acquire_capability(1)));
	int (*try_range)(void) __attribute__((try_acquire_capability_range(1, 2)));
	void (*assert_held)(void) __attribute__((assert_capability()));
	void (*assert_shared)(void) __attribute__((assert_shared_capability()));
	int (*bad_try1)(void)
		__attribute__((try_acquire_capability(1),
			       try_acquire_capability(0)));
	int (*bad_try2)(void)
		__attribute__((try_acquire_capability(1),
			       try_acquire_shared_capability(1)));
};

struct __attribute__((scoped_lockable)) ScopedOps {
	void (*unlock)(void) __attribute__((release_capability()));
};

struct PlainOps {
	void (*lock)(void) __attribute__((acquire_capability()));
};

static void test_c9(struct CapOps *op)
{
	struct CapOps local_op;

	op->lock();
	op->assert_held();
	op->unlock();

	op->rlock();
	op->assert_shared();
	op->runlock();

	op->lock();
	op->gunlock();

	if (op->trylock()) {
		op->assert_held();
		op->unlock();
	}

	int r = op->try_range();
	if (r == 1 || r == 2)
		op->unlock();

	local_op.lock();
	local_op.unlock();
}

static void test_c9_unheld(struct CapOps *op)
{
	op->unlock();
}

/* E6: C23 [[clang::...]] after type specifiers must use parse_c23_type_attributes */
static int [[clang::guarded_by(m)]] e6_g1;
[[clang::guarded_by(m)]] static int e6_g0;

static int [[clang::no_thread_safety_analysis]] e6_f1(void)
{
	e6_g1 = 1;
	return g_data;
}

static void test_e6_g0(void)
{
	e6_g0 = 1;
}

/* E7: Invalid numeric/bool/enum/fnptr args must not resolve as 1-based param indices */
enum E7Enum { E7_ONE = 1 };
static void e7_req1(struct Mutex *mu) __attribute__((requires_capability(1)));
static void e7_bool(struct Mutex *mu) __attribute__((acquire_capability(true)));
static void e7_enum(struct Mutex *mu) __attribute__((acquire_capability(E7_ONE)));
static void (*e7_fp)(struct Mutex *mu) __attribute__((acquire_capability(1)));
static int e7_try(struct Mutex *mu) __attribute__((try_acquire_capability(1, mu)));
static int e7_try(struct Mutex *mu) __attribute__((try_acquire_capability(1, 1)));
static void e7_ok_acq(struct Mutex *mu) __attribute__((acquire_capability(1)));
static void e7_ok_rel(struct Mutex *mu) __attribute__((release_capability(1)));

static void test_e7(void)
{
	e7_req1(&m);
	e7_bool(&m);
	e7_enum(&m);
	e7_fp(&m);
	e7_ok_acq(&m);
	g_data = 2;
	e7_ok_rel(&m);
	(void)e7_try;
}

/* E8: is_capability_expr_rec must check both branches of ternary */
typedef int __attribute__((capability("role"))) Role;
static Role r1, r2;
static int plain_i, cond_c;

static void e8_bad1(void) __attribute__((requires_capability(cond_c ? r1 : plain_i)));
static void e8_bad2(void) __attribute__((requires_capability(cond_c ? plain_i : r1)));
static void e8_bad3(void) __attribute__((requires_capability(r1 ?: plain_i)));
static void e8_bad4(void) __attribute__((requires_capability((cond_c ? r1 : plain_i))));
static void e8_bad5(void) __attribute__((requires_capability(!(cond_c ? r1 : plain_i))));
static void e8_ok1(void) __attribute__((requires_capability(cond_c ? r1 : r2)));
static void e8_ok2(void) __attribute__((requires_capability(cond_c ? &m : (void *)0)));

/* E9: explicit casts in same_cap_arg must compare target types */
struct __attribute__((capability("mutex"))) MutexA { int x; };
struct __attribute__((capability("mutex"))) MutexB { int x; };
typedef struct MutexA MutexA_td;

static int e9_f1(void *p) __attribute__((try_acquire_capability(1, (struct MutexA *)p)));
static int e9_f1(void *p) __attribute__((try_acquire_capability(1, (struct MutexB *)p)));

static int e9_f2(void *p) __attribute__((try_acquire_capability(1, (struct MutexA *)p)));
static int e9_f2(void *p) __attribute__((try_acquire_capability(1, (MutexA_td *)p)));

static int e9_f3(void *p) __attribute__((try_acquire_capability(1, (struct MutexA *)p)));
static int e9_f3(void *p) __attribute__((try_acquire_capability(1, (const struct MutexA *)p)));

static int e9_f4(struct MutexA *ma) __attribute__((try_acquire_capability(1, (struct MutexA *)ma)));
static int e9_f4(struct MutexA *ma) __attribute__((try_acquire_capability(1, ma)));

/* E10: record being defined remains incomplete until closing '}' */
struct TrailCap {
	struct TrailCap *self;
	int x __attribute__((guarded_by(self)));
} __attribute__((capability("mutex")));

/* E11: raw->pos uses attribute identifier token position for _Pragma suppression */
#define SUPPRESSED_REENT \
	_Pragma("clang diagnostic push") \
	_Pragma("clang diagnostic ignored \"-Wthread-safety-attributes\"") \
	reentrant_capability \
	_Pragma("clang diagnostic pop")

struct __attribute__((SUPPRESSED_REENT)) E11SuppressedGnu { int x; };
struct [[clang::SUPPRESSED_REENT]] E11SuppressedC23 { int x; };

/* E13: reentrant_capability per declaration specifier & no bad_ctype cascade */
struct __attribute__((capability("mutex"))) E13Fwd1;
struct __attribute__((reentrant_capability)) E13Fwd1 { int x; };

struct __attribute__((capability("mutex"))) E13Fwd2;
struct E13Fwd2 { int x; } __attribute__((reentrant_capability));

struct __attribute__((capability("mutex"))) E13Same {
	int x;
} __attribute__((reentrant_capability));

/* C7 / E2 / E5: trailing GNU capability/reentrant attrs, nested struct, C23 trailing attr */
struct TrailCapField {
	int x;
	void (*lock_fn)(void) __attribute__((acquire_capability));
} __attribute__((capability("mutex")));

struct TrailCapNested {
	struct TrailInner { int y; } in;
	void (*lock_fn)(void) __attribute__((acquire_capability));
} __attribute__((capability("mutex"), reentrant_capability));

struct TrailC23Ignored {
	int x;
} [[clang::capability("mutex")]];

/* Placed after analyzed function definitions because undefined idents set ts_tu_had_error */
static int e13_bad_lo(void)
	__attribute__((try_acquire_capability_range(e13_undef_lo, 1, m)));
static int e13_bad_hi(void)
	__attribute__((try_acquire_capability_range(0, e13_undef_hi, m)));

/*
 * check-name: thread-safety-attr-fixes
 * check-command: sparse -std=c23 -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-attr-fixes.c:67:32: warning: 'try_acquire_capability' attribute conflicts with previous attribute; ignoring the attribute
thread-safety-attr-fixes.c:66:32: note: previous attribute is here
thread-safety-attr-fixes.c:70:32: warning: 'try_acquire_shared_capability' attribute conflicts with previous attribute; ignoring the attribute
thread-safety-attr-fixes.c:69:32: note: previous attribute is here
thread-safety-attr-fixes.c:78:43: warning: 'acquire_capability' attribute without capability arguments can only be applied to non-static methods of a class
thread-safety-attr-fixes.c:115:21: warning: 'guarded_by' attribute ignored
thread-safety-attr-fixes.c:118:21: warning: 'no_thread_safety_analysis' attribute ignored
thread-safety-attr-fixes.c:131:54: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-attr-fixes.c:132:54: warning: 'acquire_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'bool'
thread-safety-attr-fixes.c:133:54: warning: 'acquire_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-attr-fixes.c:134:55: warning: 'acquire_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-attr-fixes.c:136:52: warning: 'try_acquire_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-attr-fixes.c:136:52: warning: 'try_acquire_capability' attribute on redeclaration conflicts with previous declaration; ignoring the attribute
thread-safety-attr-fixes.c:135:52: note: previous attribute is here
thread-safety-attr-fixes.c:157:42: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-attr-fixes.c:158:42: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-attr-fixes.c:159:42: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-attr-fixes.c:160:42: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-attr-fixes.c:161:42: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'int'
thread-safety-attr-fixes.c:171:42: warning: 'try_acquire_capability' attribute on redeclaration conflicts with previous declaration; ignoring the attribute
thread-safety-attr-fixes.c:170:42: note: previous attribute is here
thread-safety-attr-fixes.c:177:42: warning: 'try_acquire_capability' attribute on redeclaration conflicts with previous declaration; ignoring the attribute
thread-safety-attr-fixes.c:176:42: note: previous attribute is here
thread-safety-attr-fixes.c:180:52: warning: 'try_acquire_capability' attribute on redeclaration conflicts with previous declaration; ignoring the attribute
thread-safety-attr-fixes.c:179:52: note: previous attribute is here
thread-safety-attr-fixes.c:200:23: warning: 'reentrant_capability' attribute on 'E13Fwd1' must be preceded by 'capability' attribute
thread-safety-attr-fixes.c:222:12: warning: attribute 'capability' is ignored, place it after "struct" to apply attribute to type declaration
thread-safety-attr-fixes.c:226:53: error: undefined identifier 'e13_undef_lo'
thread-safety-attr-fixes.c:228:56: error: undefined identifier 'e13_undef_hi'
thread-safety-attr-fixes.c:45:14: warning: calling function 'op' requires holding mutex 's->m' exclusively
thread-safety-attr-fixes.c:111:19: warning: releasing mutex 'op' that was not held
thread-safety-attr-fixes.c:121:16: warning: reading variable 'g_data' requires holding mutex 'm'
thread-safety-attr-fixes.c:126:9: warning: writing variable 'e6_g0' requires holding mutex 'm' exclusively
 * check-error-end
 */
