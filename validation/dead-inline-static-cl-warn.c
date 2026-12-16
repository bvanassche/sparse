/*
 * A static compound literal inside an inline helper first expanded in a dead
 * branch must still replay its suppressed initializer warning on a live call.
 */
typedef unsigned int __attribute__((bitwise)) bw_t;

static inline bw_t inl(void)
{
	return (static bw_t){ 1 };
}

bw_t use(void)
{
	if (0)
		(void)inl();
	return inl();
}

/*
 * check-name: dead-inline-static-cl-warn
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
dead-inline-static-cl-warn.c:9:31: warning: incorrect type in initializer (different base types)
dead-inline-static-cl-warn.c:9:31:    expected restricted bw_t static [usertype]
dead-inline-static-cl-warn.c:9:31:    got int
 * check-error-end
 */
