static inline int test_self_inline_static_local(void)
{
	static const int s = ({
		int r = test_self_inline_static_local();
		r + (1 / 0);
	});
	return s;
}

static int (*self_inline_fp)(void) = test_self_inline_static_local;

/*
 * check-name: expand-self-inline-static
 * check-command: sparse $file
 *
 * check-error-start
expand-self-inline-static.c:5:24: warning: division by zero
 * check-error-end
 */
