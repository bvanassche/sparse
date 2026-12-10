/*
 * Block-scope inline gnu_inline declarations and nested gnu_inline functions
 * lack MOD_TOPLEVEL and must not promote a file-scope extern inline gnu_inline
 * definition into an external definition (which would trigger false -Wdecl).
 */
extern inline __attribute__((gnu_inline)) int gi(void)
{
	return 1;
}

static int caller(void)
{
	inline __attribute__((gnu_inline)) int gi(void);
	return gi();
}

static int outer_nested(void)
{
	inline __attribute__((gnu_inline)) int nest(void)
	{
		return 1;
	}
	return nest() + caller();
}

/*
 * check-name: gnu-inline-block-scope-wdecl
 * check-command: sparse -Wdecl $file
 */
