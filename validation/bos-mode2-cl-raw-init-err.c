/*
 * Mode-2 readonly probing of __builtin_object_size() arg1 must not evaluate
 * compound literal raw_initializers on uncloned shared types inside
 * inline_function() under suppress_errors, nor swallow hard errors on
 * subsequent real uses.
 */
struct BadHuge;
struct Holder {
	struct BadHuge (*p)[2];
};

static inline int helper(void)
{
	__auto_type r = (struct Holder){ (int *)0 };
	enum { K = sizeof(r) };
	(void)r;
	return 0;
}

struct BadHuge {
	int a[1 << 29];
};

static unsigned long probe_fn(void *p)
{
	return __builtin_object_size(p, helper());
}

static int trigger_after(void)
{
	return (int)sizeof(struct BadHuge);
}

/*
 * check-name: bos-mode2-cl-raw-init-err
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
bos-mode2-cl-raw-init-err.c:14:43: warning: incorrect type in initializer (different base types)
bos-mode2-cl-raw-init-err.c:14:43:    expected struct BadHuge ( *p )[2]
bos-mode2-cl-raw-init-err.c:14:43:    got int *
bos-mode2-cl-raw-init-err.c:21:14: error: array is too large
bos-mode2-cl-raw-init-err.c:14:43: warning: incorrect type in initializer (different base types)
bos-mode2-cl-raw-init-err.c:14:43:    expected struct BadHuge ( *p )[2]
bos-mode2-cl-raw-init-err.c:14:43:    got int *
 * check-error-end
 */
