#define __diag_str1(s) #s
#define __diag_str(s) __diag_str1(s)
#define __diag(s) _Pragma(__diag_str(GCC diagnostic s))
#define __diag_push() __diag(push)
#define __diag_pop() __diag(pop)
#define __diag_ignore_all(opt, msg) __diag(ignored opt)

#define disable_context_analysis()				\
	__diag_push();						\
	__diag_ignore_all("-Wunknown-warning-option", "")	\
	__diag_ignore_all("-Wthread-safety", "")		\
	__diag_ignore_all("-Wthread-safety-pointer", "")

#define enable_context_analysis() __diag_pop()

#define context_unsafe(...)		\
({					\
	disable_context_analysis();	\
	__VA_ARGS__;			\
	enable_context_analysis()	\
})

#define READ_ONCE(x) (*(volatile __typeof__(x) *)&(x))
#define data_race(expr)			\
({					\
	disable_context_analysis();	\
	__auto_type __v = (expr);	\
	enable_context_analysis();	\
	__v;				\
})

struct __attribute__((capability("mutex"))) mutex { int dummy; };
void lock(struct mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct mutex *m) __attribute__((release_capability(m)));

struct state {
	struct mutex mu;
	int counter __attribute__((guarded_by(&mu)));
	int *ptr __attribute__((pt_guarded_by(&mu)));
};

static int test_context_unsafe(struct state *s)
{
	int a = context_unsafe(s->counter);		/* ok: suppressed */
	int b = data_race(READ_ONCE(s->counter));	/* ok: suppressed inside nested macro */
	int c = context_unsafe((void)1; s->counter);	/* ok: multi-statement */
	int d = s->counter;				/* warn: outside context_unsafe */

	context_unsafe(do { s->counter++; } while (0));	/* ok: suppressed */

	disable_context_analysis();
	s->counter = 1;					/* ok: suppressed */
	*s->ptr = 2;					/* ok: suppressed */
	enable_context_analysis();

	s->counter = 3;					/* warn: re-enabled */
	return a + b + c + d;
}

static void take_ptr(int *p) { (void)p; }

static void test_pointer_pragma(struct state *s)
{
	take_ptr(&s->counter);				/* warn: -Wthread-safety-pointer */
	take_ptr(context_unsafe(&s->counter));		/* ok: suppressed */

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wthread-safety-pointer"
	take_ptr(&s->counter);				/* ok: suppressed by clang pragma */
	s->counter++;					/* warn: analysis still enabled */
#pragma clang diagnostic pop
	take_ptr(&s->counter);				/* warn: re-enabled */
}

static void test_nested_push_pop(struct state *s)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wthread-safety"
	s->counter++;					/* ok */
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wthread-safety-analysis"
	s->counter++;					/* warn: re-enabled in inner push */
#pragma GCC diagnostic pop
	s->counter++;					/* ok: restored outer ignored */
#pragma GCC diagnostic pop
	s->counter++;					/* warn: restored default */
}

static int outer_var;

static int test_general_warnings(void)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
	int outer_var = 1;				/* ok: -Wshadow ignored */
#pragma GCC diagnostic pop
	{
		int outer_var = 2;			/* warn: -Wshadow active */
		return outer_var;
	}
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdecl"
void undeclared_suppressed(void) { }
#pragma GCC diagnostic pop

void undeclared_warned(void) { }

#include "pragma-once-op.h"
#include "pragma-once-op.h"
static enum pragma_once_op_enum once_op_val = PRAGMA_ONCE_OP_A;

#if __has_c_attribute(gnu::capability)
#error "__has_c_attribute(gnu::capability) must be 0"
#endif
#if !__has_c_attribute(clang::capability)
#error "__has_c_attribute(clang::capability) must be 1"
#endif

static void test_empty_pop(struct state *s)
{
#pragma GCC diagnostic ignored "-Wthread-safety"
	s->counter++;					/* ok: ignored */
#pragma GCC diagnostic pop
	s->counter++;					/* warn: empty pop resets to baseline */
}

static void test_u_pragma(struct state *s)
{
	_Pragma(u"GCC diagnostic push")
	_Pragma(U"GCC diagnostic ignored \"-Wthread-safety\"")
	s->counter++;					/* ok: suppressed by u""/U"" _Pragma */
	_Pragma(u"GCC diagnostic pop")
	s->counter++;					/* warn: restored */
}

#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wunknown-attribute"
static int __attribute__((bogus_warned_attr)) unk_warn;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunknown-attribute"
static int __attribute__((bogus_ignored_attr)) unk_ok;
#pragma GCC diagnostic pop
#pragma GCC diagnostic pop

extern void ctx_lock(void) __attribute__((context(0, 1)));
extern void ctx_unlock(void) __attribute__((context(1, 0)));

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
static void test_context_ignored(void)
{
	ctx_lock();					/* ok: -Wcontext ignored */
}
#pragma GCC diagnostic pop

static void test_context_body_return_ignored(void)
{
	ctx_lock();
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	return;						/* ok: body-level -Wcontext ignored */
#pragma GCC diagnostic pop
}

static void test_context_body_fallthrough_ignored(void)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	ctx_lock();					/* ok: body-level -Wcontext ignored */
}
#pragma GCC diagnostic pop

static void test_context_body_unlock_ignored(void)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	ctx_unlock();					/* ok: unexpected unlock ignored */
#pragma GCC diagnostic pop
}

static void test_context_warned(void)
{
	ctx_lock();					/* warn: -Wcontext active */
}

extern void ctx_noop(void);

static void test_context_fallthrough_suppressed_stmt(void)
{
	ctx_lock();
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	ctx_noop();
#pragma GCC diagnostic pop
}

static int test_context_multi_ret_warn(int c)
{
	ctx_lock();
	if (c)
		return 1;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	return 2;
#pragma GCC diagnostic pop
}

static int test_context_multi_ret_suppressed_early(int c)
{
	ctx_lock();
	if (c) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
		return 1;
#pragma GCC diagnostic pop
	}
	ctx_unlock();
	return 0;
}

static int test_context_multi_ret_suppressed_late(int c)
{
	ctx_lock();
	if (c) {
		ctx_unlock();
		return 0;
	}
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	return 1;
#pragma GCC diagnostic pop
}

static void test_context_ignored_sibling(int c)
{
	if (c) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
		ctx_unlock();
#pragma GCC diagnostic pop
	} else {
		ctx_unlock();
	}
}

static void test_pragma_comments_and_concat(struct state *s)
{
	_Pragma("GCC diagnostic /* c */ push")
	_Pragma("GCC diagnostic /* c */ ignored \"-Wthread-safety\" /* ok */")
	s->counter++;
	_Pragma("GCC diagnostic /* c */ pop")

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wthread-" "safety"
	s->counter++;
#pragma GCC diagnostic pop

	_Pragma("GCC diagnostic push")
	_Pragma("GCC diagnostic ignored \"-Wthread-safety\" trailing")
	s->counter++;
	_Pragma("GCC diagnostic ignored \"-Wthread-safety\"\n")
	s->counter++;
	_Pragma("GCC diagnostic pop")

	_Static_assert((1 +_Pragma("GCC diagnostic push")+ 2 _Pragma("GCC diagnostic pop")) == 3, "op sep");
}

/* C5: forward-goto label block must inherit label's pragma state, not goto's */
static void test_c5_forward_goto_pragma(struct state *s, int c)
{
	if (c)
		goto out;
	lock(&s->mu);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wthread-safety-analysis"
out:
	return;
#pragma GCC diagnostic pop
}

/* C21: -Wcontext exit-edge resolution on merged single-return and forwarded return BBs */
static int test_c21_false_suppress(int c)
{
	ctx_lock();
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	if (c)
		ctx_noop();
#pragma GCC diagnostic pop
	return 0;
}

static int test_c21_suppress_ret_after_if(int c)
{
	ctx_lock();
	if (c)
		ctx_noop();
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	return 0;
#pragma GCC diagnostic pop
}

static int test_c21_fwd_pragma(int c)
{
	ctx_lock();
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	if (c)
		return 1;
#pragma GCC diagnostic pop
	return 0;
}

/* E14: macro expanding to u"..." works; unrecognized backslash escape in _Pragma option is preserved */
#define PRAG_U_PUSH u"GCC diagnostic push"
_Pragma(PRAG_U_PUSH)
_Pragma("GCC diagnostic ignored \"-Wde\\cl\"")
void test_e14_unescaped_decl_warn(void) {}
_Pragma("GCC diagnostic pop")

/*
 * check-name: pragma-diagnostic
 * check-command: sparse -Wthread-safety -Wthread-safety-pointer -Wshadow -fexperimental-late-parse-attributes $file
 *
 * check-error-start
pragma-diagnostic.c:98:21: warning: symbol 'outer_var' shadows an earlier one
pragma-diagnostic.c:95:13: originally declared here
pragma-diagnostic.c:140:27: warning: unknown attribute 'bogus_warned_attr'
pragma-diagnostic.c:108:6: warning: symbol 'undeclared_warned' was not declared. Should it be static?
pragma-diagnostic.c:321:6: warning: symbol 'test_e14_unescaped_decl_warn' was not declared. Should it be static?
pragma-diagnostic.c:47:18: warning: reading variable 'counter' requires holding mutex '&state::mu'
pragma-diagnostic.c:56:10: warning: writing variable 'counter' requires holding mutex '&state::mu' exclusively
pragma-diagnostic.c:64:20: warning: passing pointer to variable 'counter' requires holding mutex '&state::mu'
pragma-diagnostic.c:70:10: warning: writing variable 'counter' requires holding mutex '&state::mu' exclusively
pragma-diagnostic.c:72:20: warning: passing pointer to variable 'counter' requires holding mutex '&state::mu'
pragma-diagnostic.c:82:10: warning: writing variable 'counter' requires holding mutex '&state::mu' exclusively
pragma-diagnostic.c:86:10: warning: writing variable 'counter' requires holding mutex '&state::mu' exclusively
pragma-diagnostic.c:126:10: warning: writing variable 'counter' requires holding mutex '&state::mu' exclusively
pragma-diagnostic.c:135:10: warning: writing variable 'counter' requires holding mutex '&state::mu' exclusively
pragma-diagnostic.c:262:10: warning: writing variable 'counter' requires holding mutex '&state::mu' exclusively
pragma-diagnostic.c:264:10: warning: writing variable 'counter' requires holding mutex '&state::mu' exclusively
pragma-diagnostic.c:183:13: warning: context imbalance in 'test_context_warned' - wrong count at exit
pragma-diagnostic.c:190:13: warning: context imbalance in 'test_context_fallthrough_suppressed_stmt' - wrong count at exit
pragma-diagnostic.c:199:12: warning: context imbalance in 'test_context_multi_ret_warn' - wrong count at exit
pragma-diagnostic.c:244:17: warning: context imbalance in 'test_context_ignored_sibling' - unexpected unlock
pragma-diagnostic.c:292:9: warning: context imbalance in 'test_c21_false_suppress' - wrong count at exit
pragma-diagnostic.c:306:12: warning: context imbalance in 'test_c21_fwd_pragma' - wrong count at exit
 * check-error-end
 */
