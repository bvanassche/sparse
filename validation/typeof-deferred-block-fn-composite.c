/*
 * link_deferred_block_fn() must set visible_same so inherit_composite_prototype()
 * applies the visible file-scope prototype onto a deferred block-scope function
 * declaration under -std=gnu11.
 */
int foo(int, double);

static inline int (*get_unproto(void))()
{
	return 0;
}

int ok_call(int x)
{
	typeof(*get_unproto()) foo;
	int (*fp)(int, double) = foo;

	return fp(1, x) + foo(2, x);
}

/*
 * check-name: typeof-deferred-block-fn-composite
 * check-command: test-linearize -std=gnu11 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): scvtf\\.64
 * check-output-contains: call\\.32.*foo
 */
