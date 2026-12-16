/*
 * Verify referencing a live file-scope function declaration inside a dead
 * if (0) branch (&fn or sizeof(fn)) does not silence its deferred typeof
 * return-type or parameter diagnostics at end-of-TU, while a live call
 * does not duplicate them and dead-only typedefs stay silent.
 */
#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise bw_t;

struct S {
	unsigned b : 3;
};
extern struct S gs;

typedef struct { typeof(gs.b) x; } ret_st1_t;
ret_st1_t live_fn_addr(typeof((bw_t)1) p);

typedef struct { typeof(gs.b) x; } ret_st2_t;
ret_st2_t live_fn_sizeof(typeof((bw_t)2) p);

typedef struct { typeof(gs.b) x; } ret_st3_t;
ret_st3_t live_fn_called(typeof((bw_t)3) p);

typedef void F_dead_only(typeof((bw_t)4));

void dead_mentions(void)
{
	if (0) {
		(void)&live_fn_addr;
		(void)sizeof(live_fn_sizeof);
		(void)&live_fn_called;
		(void)sizeof(F_dead_only *);
	}
	(void)live_fn_called(0);
}

/*
 * check-name: typeof-fn-dead-addr-live-decl
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
typeof-fn-dead-addr-live-decl.c:22:34: warning: cast to restricted bw_t
typeof-fn-dead-addr-live-decl.c:11:20: warning: typeof applied to bitfield type
typeof-fn-dead-addr-live-decl.c:16:32: warning: cast to restricted bw_t
typeof-fn-dead-addr-live-decl.c:11:20: warning: typeof applied to bitfield type
typeof-fn-dead-addr-live-decl.c:19:34: warning: cast to restricted bw_t
typeof-fn-dead-addr-live-decl.c:11:20: warning: typeof applied to bitfield type
 * check-error-end
 */
