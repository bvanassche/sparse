/*
 * Dead-then-live sizeof(F *) on preamble function typedefs with deferred
 * typeof parameters must replay suppressed parameter warnings even though
 * F_fn->examined remained 0 after the dead sizeof(F *).
 */
void test(void)
{
	if (0) {
		(void)sizeof(F_bw *);
		(void)sizeof(F_bf *);
		(void)sizeof(F_bf_td *);
		(void)sizeof(F_bf **);
		(void)sizeof(F_ret *);
	}
	(void)sizeof(F_bw *);
	(void)sizeof(F_bf *);
	(void)sizeof(F_bf_td *);
	(void)sizeof(F_bf **);
	(void)sizeof(F_ret *);
}

/*
 * check-name: typeof-fn-param-dead-ptr-include
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include typeof-fn-param-dead-ptr-include.inc $file
 *
 * check-error-start
typeof-fn-param-dead-ptr-include.c: note: in included file (through builtin):
typeof-fn-param-dead-ptr-include.inc:10:27: warning: cast to restricted bw_t
typeof-fn-param-dead-ptr-include.inc:5:20: warning: typeof applied to bitfield type
typeof-fn-param-dead-ptr-include.inc:5:20: warning: typeof applied to bitfield type
typeof-fn-param-dead-ptr-include.inc:14:37: warning: cast to restricted bw_t
 * check-error-end
 */
