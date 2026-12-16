/*
 * Mode-2 conservative inline expansion in bos_arg1_is_uneval() must not
 * examine an unexamined inline helper under suppress_errors and permanently
 * silence hard errors on its parameter types.
 */
struct bad_inner {
	int x : 99;
};

static inline int bad_helper(struct bad_inner b)
{
	(void)b;
	return 0;
}

unsigned long test_bos_bad_helper(char *buf, struct bad_inner *bp)
{
	return __builtin_object_size(buf, bad_helper(*bp));
}

int trigger_after(void)
{
	return (int)sizeof(struct bad_inner);
}

/*
 * check-name: bos-inline-arg1-unexamined-err
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
bos-inline-arg1-unexamined-err.c:7:15: error: bitfield 'x' is wider (99) than its type (int)
 * check-error-end
 */
