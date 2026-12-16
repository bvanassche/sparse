/*
 * Referencing live file-scope extern deferred-typeof variables, SYM_RESTRICT
 * pointer declarations, or file-scope struct members inside a dead if (0)
 * branch must not silence their diagnostics at end-of-TU.
 */
#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise bw_t;

struct B {
	int bf : 3;
};
extern struct B gb;

extern typeof((bw_t)1) g_var;
extern typeof(gb.bf) __bitwise *g_rptr;
struct S_fp {
	void (*fp)(typeof((bw_t)3) x);
};
extern struct S_fp g_sfp;
extern void (*g_fp)(typeof((bw_t)5) x);
struct S_r {
	typeof(gb.bf) __bitwise *r;
};
extern struct S_r g_sr;

static void dead_refs(void)
{
	if (0) {
		(void)g_var;
		(void)g_rptr;
		(void)g_sfp.fp;
		(void)g_fp;
		(void)g_sr.r;
	}
}

/*
 * check-name: typeof-live-file-decl-dead-ref
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
typeof-live-file-decl-dead-ref.c:14:16: warning: cast to restricted bw_t
typeof-live-file-decl-dead-ref.c:10:16: warning: typeof applied to bitfield type
typeof-live-file-decl-dead-ref.c:17:28: warning: cast to restricted bw_t
typeof-live-file-decl-dead-ref.c:20:29: warning: cast to restricted bw_t
typeof-live-file-decl-dead-ref.c:10:16: warning: typeof applied to bitfield type
 * check-error-end
 */
